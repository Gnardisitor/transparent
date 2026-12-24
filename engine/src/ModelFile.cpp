#include "ModelFile.h"

#include "transparent/Error.h"

#include <cstdint>
#include <fstream>

namespace transparent {

namespace {

// Field numbers from onnx.proto
constexpr std::uint64_t kMetadataProps = 14;
constexpr std::uint64_t kEntryKey = 1;
constexpr std::uint64_t kEntryValue = 2;
constexpr std::uint64_t kMaxEntrySize = 1 << 20;

enum WireType { Varint = 0, Fixed64 = 1, Bytes = 2, Fixed32 = 5 };

// Reads fields of a protobuf message within [position, end)
class FieldReader {
public:
    FieldReader(std::istream& stream, std::uint64_t end)
        : stream_(stream), position_(static_cast<std::uint64_t>(stream.tellg())), end_(end) {}

    // Returns false at the end, otherwise the stream is at the start of the field's content
    bool next() {
        stream_.seekg(static_cast<std::streamoff>(position_));
        if (position_ >= end_) {
            return false;
        }
        const std::uint64_t tag = varint();
        number = tag >> 3;
        size = 0;
        switch (tag & 7) {
            case Varint: varint(); break;
            case Fixed64: size = 8; break;
            case Bytes: size = varint(); break;
            case Fixed32: size = 4; break;
            default: throw Error("not a protobuf message");
        }
        if (!stream_ || size > end_ - position_) {
            throw Error("not a protobuf message");
        }
        position_ += size;
        return true;
    }

    std::uint64_t end() const { return position_; }

    std::uint64_t number = 0;
    std::uint64_t size = 0;

private:
    std::uint64_t varint() {
        std::uint64_t value = 0;
        for (int shift = 0; shift < 64 && position_ < end_; shift += 7) {
            const int byte = stream_.get();
            ++position_;
            value |= static_cast<std::uint64_t>(byte & 0x7f) << shift;
            if (!(byte & 0x80)) {
                return value;
            }
        }
        throw Error("not a protobuf message");
    }

    std::istream& stream_;
    std::uint64_t position_;
    std::uint64_t end_;
};

std::string readText(std::istream& stream, std::uint64_t size) {
    std::string text(size, '\0');
    stream.read(text.data(), static_cast<std::streamsize>(size));
    return text;
}

} // namespace

std::map<std::string, std::string> readMetadata(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::error_code error;
    const std::uint64_t length = std::filesystem::file_size(path, error);
    if (!file || error) {
        throw ModelError("the model file cannot be opened");
    }
    std::map<std::string, std::string> result;
    try {
        FieldReader model(file, length);
        while (model.next()) {
            if (model.number != kMetadataProps || model.size > kMaxEntrySize) {
                continue;
            }
            std::string key;
            std::string value;
            FieldReader entry(file, model.end());
            while (entry.next()) {
                if (entry.number == kEntryKey) {
                    key = readText(file, entry.size);
                } else if (entry.number == kEntryValue) {
                    value = readText(file, entry.size);
                }
            }
            result[key] = value;
        }
    } catch (const Error&) {
        throw ModelError("the file is not a valid ONNX model");
    }
    return result;
}

} // namespace transparent
