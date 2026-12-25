#include "xinfer/engine.hpp"
#include "xinfer/hub.hpp"
#include <stdexcept>

// Conditional Header Includes (15/15 Targets)
#ifdef XINFER_ENABLE_TENSORRT
#include "backends/tensorrt/tensorrt_backend.hpp"
#endif

#ifdef XINFER_ENABLE_OPENVINO
#include "backends/openvino/openvino_backend.hpp"
#endif

#ifdef XINFER_ENABLE_RKNN
#include "backends/rknn/rknn_backend.hpp"
#endif

#ifdef XINFER_ENABLE_VITIS_AI
#include "backends/vitis_ai/vitis_backend.hpp"
#endif

#ifdef XINFER_ENABLE_QNN
#include "backends/qnn/qnn_backend.hpp"
#endif

#ifdef XINFER_ENABLE_COREML
#include "backends/coreml/coreml_backend.hpp"
#endif

#ifdef XINFER_ENABLE_RYZEN_AI
#include "backends/ryzen_ai/ryzen_backend.hpp"
#endif

#ifdef XINFER_ENABLE_NEUROPILOT
#include "backends/neuropilot/neuropilot_backend.hpp"
#endif

#ifdef XINFER_ENABLE_HAILO
#include "backends/hailo/hailo_backend.hpp"
#endif

#ifdef XINFER_ENABLE_CVFLOW
#include "backends/cvflow/cvflow_backend.hpp"
#endif

#ifdef XINFER_ENABLE_ENN
#include "backends/enn/enn_backend.hpp"
#endif

#ifdef XINFER_ENABLE_EDGE_TPU
#include "backends/edge_tpu/edgetpu_backend.hpp"
#endif

#ifdef XINFER_ENABLE_FPGA_AI
#include "backends/fpga_ai/fpga_backend.hpp"
#endif

#ifdef XINFER_ENABLE_VECTORBLOX
#include "backends/vectorblox/vectorblox_backend.hpp"
#endif

#ifdef XINFER_ENABLE_SENSAI
#include "backends/sensai/sensai_backend.hpp"
#endif

namespace xinfer {

Engine::Engine(Target target) : target_(target) {
    switch (target_) {
        case Target::TensorRT:
#ifdef XINFER_ENABLE_TENSORRT
            backend_ = std::make_unique<TensorRTBackend>();
#else
            throw std::runtime_error("TensorRT backend disabled in this build.");
#endif
            break;

        case Target::OpenVINO:
#ifdef XINFER_ENABLE_OPENVINO
            backend_ = std::make_unique<OpenVINOBackend>();
#else
            throw std::runtime_error("OpenVINO backend disabled in this build.");
#endif
            break;

        case Target::RKNN:
#ifdef XINFER_ENABLE_RKNN
            backend_ = std::make_unique<RKNNBackend>();
#else
            throw std::runtime_error("RKNN backend disabled in this build.");
#endif
            break;

        case Target::VitisAI:
#ifdef XINFER_ENABLE_VITIS_AI
            backend_ = std::make_unique<VitisAIBackend>();
#else
            throw std::runtime_error("AMD Vitis AI backend disabled in this build.");
#endif
            break;

        case Target::QNN:
#ifdef XINFER_ENABLE_QNN
            backend_ = std::make_unique<QNNBackend>();
#else
            throw std::runtime_error("Qualcomm QNN backend disabled in this build.");
#endif
            break;

        case Target::CoreML:
#ifdef XINFER_ENABLE_COREML
            backend_ = std::make_unique<CoreMLBackend>();
#else
            throw std::runtime_error("Apple CoreML backend disabled in this build.");
#endif
            break;

        case Target::RyzenAI:
#ifdef XINFER_ENABLE_RYZEN_AI
            backend_ = std::make_unique<RyzenAIBackend>();
#else
            throw std::runtime_error("AMD Ryzen AI backend disabled in this build.");
#endif
            break;

        case Target::NeuroPilot:
#ifdef XINFER_ENABLE_NEUROPILOT
            backend_ = std::make_unique<NeuroPilotBackend>();
#else
            throw std::runtime_error("MediaTek NeuroPilot backend disabled in this build.");
#endif
            break;

        case Target::Hailo:
#ifdef XINFER_ENABLE_HAILO
            backend_ = std::make_unique<HailoBackend>();
#else
            throw std::runtime_error("HailoRT backend disabled in this build.");
#endif
            break;

        case Target::CVFlow:
#ifdef XINFER_ENABLE_CVFLOW
            backend_ = std::make_unique<CVFlowBackend>();
#else
            throw std::runtime_error("Ambarella CVFlow backend disabled in this build.");
#endif
            break;

        case Target::ENN:
#ifdef XINFER_ENABLE_ENN
            backend_ = std::make_unique<ENNBackend>();
#else
            throw std::runtime_error("Samsung ENN backend disabled in this build.");
#endif
            break;

        case Target::EdgeTPU:
#ifdef XINFER_ENABLE_EDGE_TPU
            backend_ = std::make_unique<EdgeTPUBackend>();
#else
            throw std::runtime_error("Google Coral Edge TPU backend disabled in this build.");
#endif
            break;

        case Target::FPGA_AI:
#ifdef XINFER_ENABLE_FPGA_AI
            backend_ = std::make_unique<FPGAAIBackend>();
#else
            throw std::runtime_error("Intel FPGA AI Suite backend disabled in this build.");
#endif
            break;

        case Target::VectorBlox:
#ifdef XINFER_ENABLE_VECTORBLOX
            backend_ = std::make_unique<VectorBloxBackend>();
#else
            throw std::runtime_error("Microchip VectorBlox backend disabled in this build.");
#endif
            break;

        case Target::SensAI:
#ifdef XINFER_ENABLE_SENSAI
            backend_ = std::make_unique<SensAIBackend>();
#else
            throw std::runtime_error("Lattice sensAI backend disabled in this build.");
#endif
            break;

        default:
            throw std::runtime_error("Unknown target backend requested: " + target_to_string(target_));
    }
}

void Engine::load_model(const std::string& model_path) {
    if (!backend_) throw std::runtime_error("Backend uninitialized!");
    std::string resolved_path = ModelHub::fetch_model(model_path);
    backend_->load_model(resolved_path);
}

void Engine::infer() {
    if (!backend_) throw std::runtime_error("Backend uninitialized!");
    backend_->infer();
}

Tensor& Engine::get_input_tensor(const std::string& name) {
    return backend_->get_input_tensor(name);
}

Tensor& Engine::get_output_tensor(const std::string& name) {
    return backend_->get_output_tensor(name);
}

std::vector<std::string> Engine::input_names() const {
    if (!backend_) return {};
    return backend_->input_names();
}

std::vector<std::string> Engine::output_names() const {
    if (!backend_) return {};
    return backend_->output_names();
}

} // namespace xinfer