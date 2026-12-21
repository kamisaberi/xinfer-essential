#include "xinfer/plugin_manager.hpp"
#include <dlfcn.h>
#include <iostream>
#include <stdexcept>

namespace xinfer::plugin {

PluginManager::~PluginManager() {
    for (auto& [name, loaded] : plugins_) {
        if (loaded.instance) {
            loaded.instance->shutdown();
            if (loaded.destroy_func) {
                loaded.destroy_func(loaded.instance.release());
            } else {
                loaded.instance.reset();
            }
        }
        if (loaded.handle_ptr) {
            dlclose(loaded.handle_ptr);
        }
    }
    plugins_.clear();
}

bool PluginManager::load_plugin(const std::string& plugin_so_path, const std::string& config_json) {
    dlerror();

    void* handle = dlopen(plugin_so_path.c_str(), RTLD_LAZY | RTLD_GLOBAL);
    if (!handle) {
        std::cerr << "[xInfer Plugin Error] dlopen failed for " << plugin_so_path << ": " << dlerror() << std::endl;
        return false;
    }

    auto create_func = reinterpret_cast<CreatePluginFunc>(dlsym(handle, "create_plugin"));
    const char* dlsym_err = dlerror();
    if (dlsym_err || !create_func) {
        std::cerr << "[xInfer Plugin Error] Failed to resolve 'create_plugin' in " << plugin_so_path
                  << ": " << (dlsym_err ? dlsym_err : "symbol null") << std::endl;
        dlclose(handle);
        return false;
    }

    dlerror();
    auto destroy_func = reinterpret_cast<DestroyPluginFunc>(dlsym(handle, "destroy_plugin"));
    if (dlerror() != nullptr) {
        destroy_func = nullptr;
    }

    IInferencePlugin* raw_instance = create_func();
    if (!raw_instance) {
        std::cerr << "[xInfer Plugin Error] 'create_plugin()' returned null in " << plugin_so_path << std::endl;
        dlclose(handle);
        return false;
    }

    const char* raw_name = raw_instance->get_name();
    if (!raw_name || *raw_name == '\0') {
        std::cerr << "[xInfer Plugin Error] Plugin returned null or empty name from " << plugin_so_path << std::endl;
        if (destroy_func) destroy_func(raw_instance);
        else delete raw_instance;
        dlclose(handle);
        return false;
    }

    std::string name(raw_name);
    if (!raw_instance->initialize(config_json)) {
        std::cerr << "[xInfer Plugin Error] initialize() failed for plugin: " << name << std::endl;
        if (destroy_func) destroy_func(raw_instance);
        else delete raw_instance;
        dlclose(handle);
        return false;
    }

    // Tear down any previously loaded plugin with the same name before replacing
    if (plugins_.find(name) != plugins_.end()) {
        unload_plugin(name);
    }

    LoadedPlugin loaded;
    loaded.handle_ptr = handle;
    loaded.instance = std::unique_ptr<IInferencePlugin>(raw_instance);
    loaded.destroy_func = destroy_func;

    std::cout << "[xInfer Plugin] Loaded Plugin: " << name
              << " (v" << raw_instance->get_version() << ") from " << plugin_so_path << std::endl;

    plugins_[name] = std::move(loaded);
    return true;
}

void PluginManager::unload_plugin(const std::string& plugin_name) {
    auto it = plugins_.find(plugin_name);
    if (it != plugins_.end()) {
        if (it->second.instance) {
            it->second.instance->shutdown();
            if (it->second.destroy_func) {
                it->second.destroy_func(it->second.instance.release());
            } else {
                it->second.instance.reset();
            }
        }
        if (it->second.handle_ptr) {
            dlclose(it->second.handle_ptr);
        }
        plugins_.erase(it);
        std::cout << "[xInfer Plugin] Unloaded plugin: " << plugin_name << std::endl;
    }
}

void PluginManager::execute_plugins(PluginType type, Tensor& input, Tensor& output, void* stream) {
    for (auto& [name, loaded] : plugins_) {
        if (loaded.instance && loaded.instance->get_type() == type) {
            if (!loaded.instance->execute(input, output, stream)) {
                std::cerr << "[xInfer Plugin Warning] execute() returned false for plugin: " << name << std::endl;
            }
        }
    }
}

std::vector<char> PluginManager::decrypt_model_buffer(const std::vector<char>& encrypted_buffer) {
    for (auto& [name, loaded] : plugins_) {
        if (loaded.instance && loaded.instance->get_type() == PluginType::Security) {
            std::cerr << "[xInfer Plugin Warning] Pass-through decrypt_model_buffer() invoked for plugin '"
                      << name << "'; no in-memory decryption hook is wired in this ABI version." << std::endl;
            return encrypted_buffer;
        }
    }
    return encrypted_buffer;
}

} // namespace xinfer::plugin