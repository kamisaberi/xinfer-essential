#include "xinfer/hub.hpp"
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <spawn.h>
#include <stdexcept>
#include <string>
#include <sys/wait.h>
#include <vector>

extern char** environ;

namespace xinfer {

namespace {
    bool is_offline_enabled() {
        const char* val = std::getenv("XINFER_OFFLINE");
        if (!val || !*val) return false;
        std::string s(val);
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return (s == "1" || s == "true" || s == "yes" || s == "on");
    }

    bool is_allowed_url(const std::string& url) {
        if (url.rfind("https://", 0) != 0 && url.rfind("http://", 0) != 0) {
            return false;
        }
        for (unsigned char c : url) {
            if (c <= 0x1F || c == 0x7F || std::isspace(c)) {
                return false;
            }
        }
        return true;
    }

    std::string sanitize_cache_filename(const std::string& raw) {
        std::string name = raw;
        const size_t qpos = name.find_first_of("?#");
        if (qpos != std::string::npos) {
            name = name.substr(0, qpos);
        }
        const size_t slash = name.find_last_of("/\\");
        if (slash != std::string::npos) {
            name = name.substr(slash + 1);
        }
        if (name.empty() || name == "." || name == "..") {
            throw std::invalid_argument("Invalid model filename derived from: " + raw);
        }
        for (unsigned char c : name) {
            if (c <= 0x1F || c == 0x7F || c == '/' || c == '\\') {
                throw std::invalid_argument("Unsafe character in model filename: " + raw);
            }
        }
        return name;
    }
} // namespace

bool ModelHub::file_exists(const std::string& path) {
    std::error_code ec;
    return std::filesystem::exists(path, ec) && std::filesystem::is_regular_file(path, ec);
}

std::string ModelHub::resolve_alias_url(const std::string& model_name) {
    if (model_name.rfind("http://", 0) == 0 || model_name.rfind("https://", 0) == 0) {
        return model_name;
    }
    if (model_name == "threat_detector.onnx") {
        return "https://github.com/kamisaberi/blackbox/releases/download/v1.0.0/threat_detector.onnx";
    }
    if (model_name == "yolov8n.onnx") {
        return "https://github.com/kamisaberi/xinfer/releases/download/v1.0.0/yolov8n.onnx";
    }
    return "https://github.com/kamisaberi/xinfer/releases/download/v1.0.0/" + model_name;
}

bool ModelHub::download_file(const std::string& url, const std::string& destination_path) {
    if (is_offline_enabled()) {
        std::cerr << "[xInfer ModelHub] Outbound download blocked (XINFER_OFFLINE enabled): " << url << std::endl;
        return false;
    }
    if (!is_allowed_url(url)) {
        std::cerr << "[xInfer ModelHub Error] Rejected disallowed URL scheme or characters: " << url << std::endl;
        return false;
    }

    const std::string tmp_path = destination_path + ".part";
    std::error_code ec;
    std::filesystem::remove(tmp_path, ec);

    std::cout << "[xInfer ModelHub] Downloading ONNX model from: " << url << std::endl;
    std::cout << "[xInfer ModelHub] Saving to: " << destination_path << " ..." << std::endl;

    // Shell-free execution via posix_spawnp prevents OS command injection
    std::vector<std::string> args = {
        "curl", "-f", "-sSL", "--connect-timeout", "15", "--max-time", "120",
        "-o", tmp_path, "--", url
    };
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (std::string& a : args) {
        argv.push_back(a.data());
    }
    argv.push_back(nullptr);

    pid_t pid = -1;
    int spawn_rc = posix_spawnp(&pid, "curl", nullptr, nullptr, argv.data(), environ);
    if (spawn_rc != 0) {
        std::cerr << "[xInfer ModelHub Error] Failed to spawn curl (rc=" << spawn_rc << ")." << std::endl;
        return false;
    }

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            std::filesystem::remove(tmp_path, ec);
            return false;
        }
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        std::cerr << "[xInfer ModelHub Error] curl failed with exit status: "
                  << (WIFEXITED(status) ? WEXITSTATUS(status) : -1) << std::endl;
        std::filesystem::remove(tmp_path, ec);
        return false;
    }

    if (!file_exists(tmp_path) || std::filesystem::file_size(tmp_path, ec) == 0 || ec) {
        std::cerr << "[xInfer ModelHub Error] Downloaded model file is empty or unreadable." << std::endl;
        std::filesystem::remove(tmp_path, ec);
        return false;
    }

    std::filesystem::rename(tmp_path, destination_path, ec);
    if (ec) {
        std::cerr << "[xInfer ModelHub Error] Failed to move downloaded file into place: " << ec.message() << std::endl;
        std::filesystem::remove(tmp_path, ec);
        return false;
    }

    std::cout << "[xInfer ModelHub] ONNX model download completed successfully!" << std::endl;
    return true;
}

std::string ModelHub::fetch_model(const std::string& model_name_or_url, const std::string& cache_dir) {
    if (file_exists(model_name_or_url)) {
        return model_name_or_url;
    }

    const std::string filename = sanitize_cache_filename(model_name_or_url);

    std::error_code ec;
    if (!std::filesystem::exists(cache_dir, ec)) {
        std::filesystem::create_directories(cache_dir, ec);
    }

    const std::string cached_filepath = (std::filesystem::path(cache_dir) / filename).string();

    if (file_exists(cached_filepath)) {
        std::cout << "[xInfer ModelHub] Using cached local ONNX model: " << cached_filepath << std::endl;
        return cached_filepath;
    }

    if (is_offline_enabled()) {
        throw std::runtime_error("xInfer ModelHub offline mode: local model not found for " + model_name_or_url);
    }

    std::string download_url = resolve_alias_url(model_name_or_url);
    if (!download_file(download_url, cached_filepath)) {
        throw std::runtime_error("xInfer ModelHub failed to download ONNX model: " + model_name_or_url);
    }

    return cached_filepath;
}

} // namespace xinfer