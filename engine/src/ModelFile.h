#pragma once

#include <filesystem>
#include <map>
#include <string>

namespace transparent {

// The metadata of an ONNX file, read without loading its weights
std::map<std::string, std::string> readMetadata(const std::filesystem::path& path);

} // namespace transparent
