#include "xinfer/plugin.hpp"

#include <openssl/crypto.h>
#include <openssl/evp.h>

#include <array>
#include <cstdint>
#include <iostream>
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

bool decode_sha256_hex(const std::string& hex, std::array<uint8_t, 32>& out) {
    if (hex.size() != 64) return false;
    for (size_t i = 0; i < 32; ++i) {
        const int hi = hex_nibble(hex[i * 2]);
        const int lo = hex_nibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<uint8_t>((hi << 4) | lo);
    }
    return true;
}

} // namespace

class WatermarkVerifierPlugin : public xinfer::plugin::IInferencePlugin {
public:
    const char* get_name() const override { return "Watermark_Model_Verifier"; }
    const char* get_version() const override { return "1.0.0"; }
    xinfer::plugin::PluginType get_type() const override { return xinfer::plugin::PluginType::Security; }

    bool initialize(const std::string& config_json) override {
        configured_ = false;
        expected_sha256_.fill(0);

        std::string digest_hex;
        if (!extract_json_string(config_json, "expected_sha256", digest_hex)) {
            std::cerr << "[xInfer Plugin: Security] Watermark Verifier unconfigured "
                      << "(no expected_sha256 supplied); execute() will fail closed." << std::endl;
            return true;
        }
        if (!decode_sha256_hex(digest_hex, expected_sha256_)) {
            std::cerr << "[xInfer Plugin: Security] Watermark Verifier invalid expected_sha256 hex." << std::endl;
            return false;
        }
        configured_ = true;
        std::cout << "[xInfer Plugin: Security] Watermark SHA-256 Digest Verifier configured." << std::endl;
        return true;
    }

    bool execute(xinfer::Tensor& input,
                 [[maybe_unused]] xinfer::Tensor& output,
                 [[maybe_unused]] void* stream) override {
        if (!configured_) {
            std::cerr << "[xInfer Plugin: Security] Watermark verification rejected: unconfigured." << std::endl;
            return false;
        }
        const size_t bytes = input.get_size_in_bytes();
        if (!input.data_raw() || bytes == 0) {
            std::cerr << "[xInfer Plugin: Security] Watermark verification rejected: null or empty tensor." << std::endl;
            return false;
        }

        std::array<uint8_t, 32> actual{};
        unsigned int md_len = 0;
        if (EVP_Digest(input.data_raw(), bytes, actual.data(), &md_len, EVP_sha256(), nullptr) != 1 ||
            md_len != actual.size()) {
            std::cerr << "[xInfer Plugin: Security] Watermark SHA-256 computation failed." << std::endl;
            return false;
        }

        const bool match = (CRYPTO_memcmp(actual.data(), expected_sha256_.data(), actual.size()) == 0);
        if (!match) {
            std::cerr << "[xInfer Plugin: Security] Watermark SHA-256 mismatch (tampered weights)." << std::endl;
        }
        return match;
    }

    void shutdown() override {
        OPENSSL_cleanse(expected_sha256_.data(), expected_sha256_.size());
        configured_ = false;
        std::cout << "[xInfer Plugin: Security] Watermark Verifier shut down." << std::endl;
    }

private:
    std::array<uint8_t, 32> expected_sha256_{};
    bool configured_{false};
};

extern "C" {
    XINFER_API xinfer::plugin::IInferencePlugin* create_plugin() { return new WatermarkVerifierPlugin(); }
    XINFER_API void destroy_plugin(xinfer::plugin::IInferencePlugin* plugin) { delete plugin; }
}