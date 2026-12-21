#include "xinfer/plugin.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>

class DynamicQuantizerPlugin : public xinfer::plugin::IInferencePlugin {
public:
    const char* get_name() const override { return "Dynamic_Quantizer_Engine"; }
    const char* get_version() const override { return "1.0.0"; }
    xinfer::plugin::PluginType get_type() const override { return xinfer::plugin::PluginType::MemoryAllocator; }

    bool initialize(const std::string& config_json) override {
        (void)config_json;
        std::cout << "[xInfer Plugin: Quantization] Dynamic INT8/FP16 Quantizer Initialized." << std::endl;
        return true;
    }

    bool execute(xinfer::Tensor& input, xinfer::Tensor& output, void* stream) override {
        (void)stream;
        const float* f32_data = input.data<float>();
        const size_t count = input.element_count();

        if (count == 0 || !f32_data) return false;

        int8_t* int8_output = output.data<int8_t>();
        if (!int8_output) return false;

        const size_t out_bytes = output.get_size_in_bytes();
        if (out_bytes < count) {
            std::cerr << "[xInfer Plugin: Quantization Error] Output tensor capacity (" << out_bytes
                      << " B) smaller than required INT8 elements (" << count << ")." << std::endl;
            return false;
        }

        bool found_finite = false;
        float min_val = 0.0f;
        float max_val = 0.0f;
        for (size_t i = 0; i < count; ++i) {
            const float v = f32_data[i];
            if (!std::isfinite(v)) continue;
            if (!found_finite) {
                min_val = v;
                max_val = v;
                found_finite = true;
            } else {
                min_val = std::min(min_val, v);
                max_val = std::max(max_val, v);
            }
        }

        if (!found_finite) {
            std::fill_n(int8_output, count, static_cast<int8_t>(0));
            return false;
        }

        float scale = (max_val - min_val) / 255.0f;
        if (!std::isfinite(scale) || scale <= 0.0f) scale = 1.0f;

        for (size_t i = 0; i < count; ++i) {
            float v = f32_data[i];
            if (std::isnan(v)) {
                v = min_val;
            } else if (std::isinf(v)) {
                v = (v > 0.0f) ? max_val : min_val;
            }
            const float quantized = (v - min_val) / scale - 128.0f;
            int8_output[i] = static_cast<int8_t>(std::clamp(quantized, -128.0f, 127.0f));
        }

        std::cout << "[xInfer Plugin: Quantization] Quantized " << count
                  << " Float32 elements -> INT8 (Scale: " << scale << ")." << std::endl;
        return true;
    }

    void shutdown() override {
        std::cout << "[xInfer Plugin: Quantization] Dynamic Quantizer shut down." << std::endl;
    }
};

extern "C" {
    XINFER_API xinfer::plugin::IInferencePlugin* create_plugin() {
        return new DynamicQuantizerPlugin();
    }
    XINFER_API void destroy_plugin(xinfer::plugin::IInferencePlugin* plugin) {
        delete plugin;
    }
}