#include "RuntimeImpl.h"

namespace transparent {

namespace {

constexpr const char* kProvider = "WebGpuExecutionProvider";
#ifdef _WIN32
constexpr const char* kPluginFile = "onnxruntime_providers_webgpu.dll";
#elif defined(__APPLE__)
constexpr const char* kPluginFile = "libonnxruntime_providers_webgpu.dylib";
#else
constexpr const char* kPluginFile = "libonnxruntime_providers_webgpu.so";
#endif

} // namespace

Runtime::Runtime(const std::filesystem::path& pluginDirectory) : impl_(std::make_unique<Impl>()) {
    try {
        // A relative path would be searched for next to the ONNX Runtime library
        impl_->env.RegisterExecutionProviderLibrary(
            "webgpu", std::filesystem::absolute(pluginDirectory / kPluginFile).native());
    } catch (const Ort::Exception& error) {
        impl_->gpuProblem = error.what();
        return;
    }
    // The plugin picks the fastest GPU itself, whichever entry it is given
    for (const Ort::ConstEpDevice& device : impl_->env.GetEpDevices()) {
        if (std::string(device.EpName()) == kProvider) {
            impl_->gpu = {device};
            return;
        }
    }
    impl_->gpuProblem = "no graphics card with a working driver was found";
}

Runtime::~Runtime() = default;

bool Runtime::hasGpu() const {
    return !impl_->gpu.empty();
}

const std::string& Runtime::gpuProblem() const {
    return impl_->gpuProblem;
}

} // namespace transparent
