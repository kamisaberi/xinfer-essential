#include "xinfer/plugin.hpp"

#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <string>
#include <sys/mman.h>
#include <unistd.h>

namespace {

bool extract_json_string(const std::string& json, const std::string& key, std::string& out) {
    const std::string needle = "\"" + key + "\"";
    const size_t kpos = json.find(needle);
    if (kpos == std::string::npos) return false;
    const size_t colon = json.find(':', kpos + needle.size());
    if (colon == std::string::npos) return false;
    const size_t q1 = json.find('"', colon + 1);
    if (q1 == std::string::npos) return false;
    const size_t q2 = json.find('"', q1 + 1);
    if (q2 == std::string::npos) return false;
    out = json.substr(q1 + 1, q2 - q1 - 1);
    return true;
}

bool is_safe_shm_name(const std::string& name) {
    if (name.size() < 2 || name.front() != '/') return false;
    if (name.find('/', 1) != std::string::npos) return false;
    if (name.find("..") != std::string::npos) return false;
    return true;
}

} // namespace

class POSIXShmAllocatorPlugin : public xinfer::plugin::IInferencePlugin {
public:
    ~POSIXShmAllocatorPlugin() override {
        release_region(true);
    }

    const char* get_name() const override { return "POSIX_Shared_Memory_Allocator"; }
    const char* get_version() const override { return "1.0.0"; }
    xinfer::plugin::PluginType get_type() const override { return xinfer::plugin::PluginType::MemoryAllocator; }

    bool initialize(const std::string& config_json) override {
        release_region(true);
        std::string requested_name = "/xinfer_shm_tensor_" + std::to_string(::getpid());
        std::string cfg_name;
        if (extract_json_string(config_json, "shm_name", cfg_name)) {
            if (!is_safe_shm_name(cfg_name)) {
                std::cerr << "[xInfer Plugin: Allocator] Invalid POSIX shm_name rejected." << std::endl;
                return false;
            }
            requested_name = cfg_name;
        }
        shm_name_ = requested_name;
        initialized_ = true;
        std::cout << "[xInfer Plugin: Allocator] POSIX SHM Allocator initialized (" << shm_name_ << ")." << std::endl;
        return true;
    }

    bool execute(xinfer::Tensor& input, xinfer::Tensor& output, [[maybe_unused]] void* stream) override {
        if (!initialized_) {
            std::cerr << "[xInfer Plugin: Allocator] POSIX SHM execute rejected: uninitialized." << std::endl;
            return false;
        }
        const size_t bytes = input.get_size_in_bytes();
        if (!input.data_raw() || bytes == 0) {
            std::cerr << "[xInfer Plugin: Allocator] POSIX SHM execute rejected: null or empty input." << std::endl;
            return false;
        }

        if (!ensure_region(bytes)) {
            return false;
        }

        std::memcpy(mapped_ptr_, input.data_raw(), bytes);

        if (output.data_raw() != nullptr) {
            if (output.get_size_in_bytes() < bytes) {
                std::cerr << "[xInfer Plugin: Allocator] POSIX SHM output tensor smaller than input." << std::endl;
                return false;
            }
            std::memcpy(output.data_raw(), mapped_ptr_, bytes);
        } else {
            output.set_data_ptr(mapped_ptr_);
        }
        return true;
    }

    void shutdown() override {
        release_region(true);
        initialized_ = false;
        std::cout << "[xInfer Plugin: Allocator] POSIX Shared Memory Allocator shut down." << std::endl;
    }

private:
    bool ensure_region(size_t bytes) {
        if (mapped_ptr_ != nullptr && mapped_size_ >= bytes) {
            return true;
        }
        release_region(false);

        fd_ = ::shm_open(shm_name_.c_str(), O_CREAT | O_RDWR, 0600);
        if (fd_ < 0) {
            std::cerr << "[xInfer Plugin: Allocator] shm_open failed for " << shm_name_ << "." << std::endl;
            return false;
        }
        if (::ftruncate(fd_, static_cast<off_t>(bytes)) != 0) {
            std::cerr << "[xInfer Plugin: Allocator] ftruncate failed for " << shm_name_ << "." << std::endl;
            release_region(true);
            return false;
        }
        void* addr = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
        if (addr == MAP_FAILED) {
            std::cerr << "[xInfer Plugin: Allocator] mmap failed for " << shm_name_ << "." << std::endl;
            release_region(true);
            return false;
        }
        mapped_ptr_ = addr;
        mapped_size_ = bytes;
        created_ = true;
        return true;
    }

    void release_region(bool unlink_name) {
        if (mapped_ptr_ != nullptr && mapped_size_ > 0) {
            ::munmap(mapped_ptr_, mapped_size_);
            mapped_ptr_ = nullptr;
            mapped_size_ = 0;
        }
        if (fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
        }
        if (unlink_name && created_ && !shm_name_.empty()) {
            ::shm_unlink(shm_name_.c_str());
            created_ = false;
        }
    }

    std::string shm_name_;
    int fd_{-1};
    void* mapped_ptr_{nullptr};
    size_t mapped_size_{0};
    bool created_{false};
    bool initialized_{false};
};

extern "C" {
    XINFER_API xinfer::plugin::IInferencePlugin* create_plugin() { return new POSIXShmAllocatorPlugin(); }
    XINFER_API void destroy_plugin(xinfer::plugin::IInferencePlugin* plugin) { delete plugin; }
}