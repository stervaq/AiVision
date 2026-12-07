#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace OnnxFp16Converter
{

enum class ConvertStatus
{
    Converted,
    AlreadyFp16,
    UnsupportedModel,
    ParseError
};

struct ConvertResult
{
    ConvertStatus status = ConvertStatus::ParseError;
    std::string detail;
    size_t convertedTensors = 0;
};

uint16_t floatToHalfBits(float value) noexcept;
float halfBitsToFloat(uint16_t half) noexcept;

// Converts a serialized ONNX ModelProto (FP32) into an equivalent FP16 ModelProto in memory.
ConvertResult convertModelMemory(
    const uint8_t* srcData,
    size_t srcSize,
    std::vector<uint8_t>& outFp16Model);

// Resolves or creates a cached "<modelPath>.dml_fp16" file next to modelPath.
// Automatically rebuilds the cache if the source .onnx file size or timestamp changes.
// Returns the cached FP16 path on success, or the original modelPath if already FP16 / unsupported.
std::string getOrCreateFp16CacheFile(
    const std::string& modelPath,
    bool* outUsedFp16Cache = nullptr,
    bool* outBuiltNow = nullptr,
    std::string* outMessage = nullptr);

} // namespace OnnxFp16Converter
