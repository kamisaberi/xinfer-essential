#include "xinfer/tensor.hpp"
#include "xinfer/memory.hpp"
#include <cstring>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace xinfer {

Tensor::Tensor(std::string name, std::vector<int64_t> shape, DataType type, void* data_ptr)
    : name_(std::move(name)), shape_(std::move(shape)), type_(type), data_ptr_(data_ptr) {}

size_t Tensor::element_count() const {
    if (shape_.empty()) return 0;

    size_t count = 1;
    for (int64_t dim : shape_) {
        if (dim <= 0) {
            return 0;
        }
        const size_t udim = static_cast<size_t>(dim);
        if (count > std::numeric_limits<size_t>::max() / udim) {
            throw std::overflow_error("Tensor element_count overflow for tensor: " + name_);
        }
        count *= udim;
    }
    return count;
}

size_t Tensor::get_size_in_bytes() const {
    const size_t count = element_count();
    const size_t elem_bytes = data_type_size(type_);
    if (elem_bytes == 0 || count == 0) {
        return 0;
    }
    if (count > std::numeric_limits<size_t>::max() / elem_bytes) {
        throw std::overflow_error("Tensor byte size overflow for tensor: " + name_);
    }
    return count * elem_bytes;
}

std::string Tensor::shape_string() const {
    std::ostringstream ss;
    ss << "[";
    for (size_t i = 0; i < shape_.size(); ++i) {
        ss << shape_[i] << (i + 1 < shape_.size() ? ", " : "");
    }
    ss << "]";
    return ss.str();
}

void Tensor::copy_from_host(const void* src_host, size_t bytes, void* stream) {
    if (bytes == 0) {
        return;
    }
    if (!src_host) {
        throw std::invalid_argument("Source host pointer is null for tensor: " + name_);
    }
    if (!data_ptr_) {
        throw std::runtime_error("Tensor data pointer is null for tensor: " + name_);
    }
    const size_t capacity = get_size_in_bytes();
    if (capacity > 0 && bytes > capacity) {
        throw std::out_of_range("copy_from_host size (" + std::to_string(bytes) +
                                " B) exceeds tensor capacity (" + std::to_string(capacity) +
                                " B) for tensor: " + name_);
    }
    Memory::copy_host_to_device(data_ptr_, src_host, bytes, stream);
}

} // namespace xinfer