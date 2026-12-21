#include "xinfer/memory.hpp"
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_set>

#ifdef XINFER_ENABLE_TENSORRT
#include <cuda_runtime.h>
#endif

namespace xinfer {

#ifdef XINFER_ENABLE_TENSORRT
namespace {
    std::mutex g_fallback_mutex;
    std::unordered_set<void*> g_malloc_fallbacks;
}
#endif

void* Memory::allocate_pinned(size_t bytes) {
    if (bytes == 0) return nullptr;
#ifdef XINFER_ENABLE_TENSORRT
    void* ptr = nullptr;
    if (cudaMallocHost(&ptr, bytes) == cudaSuccess) {
        return ptr;
    }
    void* fallback = std::malloc(bytes);
    if (fallback) {
        std::lock_guard<std::mutex> lock(g_fallback_mutex);
        g_malloc_fallbacks.insert(fallback);
    }
    return fallback;
#else
    return std::malloc(bytes);
#endif
}

void Memory::free_pinned(void* ptr) {
    if (!ptr) return;
#ifdef XINFER_ENABLE_TENSORRT
    {
        std::lock_guard<std::mutex> lock(g_fallback_mutex);
        auto it = g_malloc_fallbacks.find(ptr);
        if (it != g_malloc_fallbacks.end()) {
            g_malloc_fallbacks.erase(it);
            std::free(ptr);
            return;
        }
    }
    cudaFreeHost(ptr);
#else
    std::free(ptr);
#endif
}

void* Memory::allocate_device(size_t bytes) {
    if (bytes == 0) return nullptr;
#ifdef XINFER_ENABLE_TENSORRT
    void* ptr = nullptr;
    cudaError_t err = cudaMalloc(&ptr, bytes);
    if (err == cudaSuccess) {
        return ptr;
    }
    throw std::runtime_error(std::string("CUDA Device allocation failed: ") + cudaGetErrorString(err));
#else
    return std::malloc(bytes);
#endif
}

void Memory::free_device(void* ptr) {
    if (!ptr) return;
#ifdef XINFER_ENABLE_TENSORRT
    cudaFree(ptr);
#else
    std::free(ptr);
#endif
}

void Memory::copy_host_to_device(void* dst_device, const void* src_host, size_t bytes, void* stream) {
    if (bytes == 0) return;
    if (!dst_device || !src_host) {
        throw std::invalid_argument("Memory::copy_host_to_device received null pointer.");
    }
#ifdef XINFER_ENABLE_TENSORRT
    cudaStream_t cuda_stream = stream ? static_cast<cudaStream_t>(stream) : 0;
    cudaError_t err = cudaMemcpyAsync(dst_device, src_host, bytes, cudaMemcpyHostToDevice, cuda_stream);
    if (err != cudaSuccess) {
        throw std::runtime_error(std::string("cudaMemcpyAsync H2D failed: ") + cudaGetErrorString(err));
    }
#else
    (void)stream;
    std::memcpy(dst_device, src_host, bytes);
#endif
}

void Memory::copy_device_to_host(void* dst_host, const void* src_device, size_t bytes, void* stream) {
    if (bytes == 0) return;
    if (!dst_host || !src_device) {
        throw std::invalid_argument("Memory::copy_device_to_host received null pointer.");
    }
#ifdef XINFER_ENABLE_TENSORRT
    cudaStream_t cuda_stream = stream ? static_cast<cudaStream_t>(stream) : 0;
    cudaError_t err = cudaMemcpyAsync(dst_host, src_device, bytes, cudaMemcpyDeviceToHost, cuda_stream);
    if (err != cudaSuccess) {
        throw std::runtime_error(std::string("cudaMemcpyAsync D2H failed: ") + cudaGetErrorString(err));
    }
#else
    (void)stream;
    std::memcpy(dst_host, src_device, bytes);
#endif
}

} // namespace xinfer