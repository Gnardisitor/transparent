#pragma once

#include <filesystem>
#include <memory>
#include <string>

namespace transparent {

enum class Backend { Gpu, Cpu };

// One per process, shared by every loaded model
class Runtime {
public:
    // pluginDirectory holds the GPU plugin library
    explicit Runtime(const std::filesystem::path& pluginDirectory);
    ~Runtime();

    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;

    bool hasGpu() const;
    // Why the GPU cannot be used, empty when it can
    const std::string& gpuProblem() const;

    struct Impl;
    Impl& impl() const { return *impl_; }

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace transparent
