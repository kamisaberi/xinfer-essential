#include "xinfer/plugin.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

class TPM2HardwareKeyExchangePlugin : public xinfer::plugin::IInferencePlugin {
public:
    const char* get_name() const override { return "TPM2_Hardware_Key_Exchange"; }
    const char* get_version() const override { return "1.0.0"; }
    xinfer::plugin::PluginType get_type() const override { return xinfer::plugin::PluginType::Security; }

    bool initialize([[maybe_unused]] const std::string& config_json) override {
        has_tpm2_ = false;
        device_path_.clear();

        for (const char* candidate : {"/dev/tpmrm0", "/dev/tpm0"}) {
            std::error_code ec;
            if (!std::filesystem::exists(candidate, ec) || ec) continue;
            std::ifstream dev(candidate, std::ios::binary);
            if (dev.is_open()) {
                has_tpm2_ = true;
                device_path_ = candidate;
                break;
            }
        }

        if (has_tpm2_) {
            std::cout << "[xInfer Plugin: Security] TPM 2.0 device detected (" << device_path_
                      << "); note full TSS2 ESYS quote exchange requires linking libtss2-esys." << std::endl;
        } else {
            std::cerr << "[xInfer Plugin: Security] No hardware TPM 2.0 device (/dev/tpmrm0 or /dev/tpm0) "
                      << "detected; hardware key attestation unavailable (fail-closed)." << std::endl;
        }
        return true;
    }

    bool execute(xinfer::Tensor& input,
                 [[maybe_unused]] xinfer::Tensor& output,
                 [[maybe_unused]] void* stream) override {
        if (!has_tpm2_) {
            std::cerr << "[xInfer Plugin: Security] TPM 2.0 attestation rejected: no hardware device attached." << std::endl;
            return false;
        }
        if (!input.data_raw() || input.get_size_in_bytes() == 0) {
            std::cerr << "[xInfer Plugin: Security] TPM 2.0 check rejected: null or empty tensor." << std::endl;
            return false;
        }
        std::cerr << "[xInfer Plugin: Security] TPM 2.0 device (" << device_path_
                  << ") present, but libtss2-esys attestation RPC is not linked in this build." << std::endl;
        return false;
    }

    void shutdown() override {
        has_tpm2_ = false;
        device_path_.clear();
        std::cout << "[xInfer Plugin: Security] TPM 2.0 Key Exchange Plugin shut down." << std::endl;
    }

private:
    bool has_tpm2_{false};
    std::string device_path_;
};

extern "C" {
    XINFER_API xinfer::plugin::IInferencePlugin* create_plugin() {
        return new TPM2HardwareKeyExchangePlugin();
    }
    XINFER_API void destroy_plugin(xinfer::plugin::IInferencePlugin* plugin) {
        delete plugin;
    }
}