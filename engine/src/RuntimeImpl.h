#pragma once

#include "transparent/Runtime.h"

#include <onnxruntime_cxx_api.h>

namespace transparent {

struct Runtime::Impl {
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR, "transparent"};
    std::vector<Ort::ConstEpDevice> gpu; // empty or one entry
    std::string gpuProblem;
};

} // namespace transparent
