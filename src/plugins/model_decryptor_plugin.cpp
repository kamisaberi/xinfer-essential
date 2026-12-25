#include "xinfer/plugin.hpp"

#include <openssl/crypto.h>
#include <openssl/evp.h>

#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>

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

int hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

template <size_t N>
bool decode_hex_exact(const std::string& hex, std::array<uint8_t, N>& out) {
    if (hex.size() != N * 2) return false;
    for (size_t i = 0; i < N; ++i) {
        const int hi = hex_nibble(hex[i * 2]);
        const int lo = hex_nibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<uint8_t>((hi << 4) | lo);
    }
    return true;
}

} // namespace

class ModelDecryptorPlugin : public xinfer::plugin::IInferencePlugin {
public:
    ~ModelDecryptorPlugin() override {
        clear_material();
    }

    const char* get_name() const override { return "AES256_Model_Decryptor"; }
    const char* get_version() const override { return "1.0.0"; }
    xinfer::plugin::PluginType get_type() const override { return xinfer::plugin::PluginType::Security; }

    bool initialize(const std::string& config_json) override {
        clear_material();
        std::string key_hex;
        std::string iv_hex;
        std::string tag_hex;

        const bool has_k = extract_json_string(config_json, "key_hex", key_hex);
        const bool has_i = extract_json_string(config_json, "iv_hex", iv_hex);
        const bool has_t = extract_json_string(config_json, "tag_hex", tag_hex);

        if (!has_k && !has_i && !has_t) {
            std::cerr << "[xInfer Plugin: Security] AES-256-GCM Model Decryptor unconfigured "
                      << "(no key_hex/iv_hex/tag_hex supplied); execute() will fail closed." << std::endl;
            return true;
        }

        if (!has_k || !has_i || !has_t ||
            !decode_hex_exact(key_hex, key_) ||
            !decode_hex_exact(iv_hex, iv_) ||
            !decode_hex_exact(tag_hex, tag_)) {
            clear_material();
            std::cerr << "[xInfer Plugin: Security] AES-256-GCM Model Decryptor invalid hex material." << std::endl;
            return false;
        }

        configured_ = true;
        std::cout << "[xInfer Plugin: Security] AES-256-GCM Model Decryptor configured." << std::endl;
        return true;
    }

    bool execute(xinfer::Tensor& input, xinfer::Tensor& output, [[maybe_unused]] void* stream) override {
        if (!configured_) {
            std::cerr << "[xInfer Plugin: Security] AES-256-GCM decrypt rejected: plugin unconfigured." << std::endl;
            return false;
        }

        const size_t in_bytes = input.get_size_in_bytes();
        if (!input.data_raw() || !output.data_raw() || in_bytes == 0) {
            std::cerr << "[xInfer Plugin: Security] AES-256-GCM decrypt rejected: null or empty tensor." << std::endl;
            return false;
        }
        if (output.get_size_in_bytes() < in_bytes ||
            in_bytes > static_cast<size_t>(std::numeric_limits<int>::max())) {
            std::cerr << "[xInfer Plugin: Security] AES-256-GCM decrypt rejected: invalid buffer size." << std::endl;
            return false;
        }

        EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
        if (!ctx) return false;

        bool ok = false;
        int out_len = 0;
        int final_len = 0;
        auto* out_buf = output.data<uint8_t>();
        const auto* in_buf = input.data<uint8_t>();

        if (EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, static_cast<int>(iv_.size()), nullptr) == 1 &&
            EVP_DecryptInit_ex(ctx, nullptr, nullptr, key_.data(), iv_.data()) == 1 &&
            EVP_DecryptUpdate(ctx, out_buf, &out_len, in_buf, static_cast<int>(in_bytes)) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, static_cast<int>(tag_.size()), tag_.data()) == 1 &&
            EVP_DecryptFinal_ex(ctx, out_buf + out_len, &final_len) > 0) {
            ok = (static_cast<size_t>(out_len + final_len) == in_bytes);
        }

        EVP_CIPHER_CTX_free(ctx);
        if (!ok) {
            OPENSSL_cleanse(out_buf, in_bytes);
            std::cerr << "[xInfer Plugin: Security] AES-256-GCM authentication tag verification failed." << std::endl;
        }
        return ok;
    }

    void shutdown() override {
        clear_material();
        std::cout << "[xInfer Plugin: Security] AES-256-GCM Model Decryptor shut down (keys zeroized)." << std::endl;
    }

private:
    void clear_material() {
        OPENSSL_cleanse(key_.data(), key_.size());
        OPENSSL_cleanse(iv_.data(), iv_.size());
        OPENSSL_cleanse(tag_.data(), tag_.size());
        configured_ = false;
    }

    std::array<uint8_t, 32> key_{};
    std::array<uint8_t, 12> iv_{};
    std::array<uint8_t, 16> tag_{};
    bool configured_{false};
};

extern "C" {
    XINFER_API xinfer::plugin::IInferencePlugin* create_plugin() {
        return new ModelDecryptorPlugin();
    }
    XINFER_API void destroy_plugin(xinfer::plugin::IInferencePlugin* plugin) {
        delete plugin;
    }
}