#define WIN32_LEAN_AND_MEAN
#define _WINSOCKAPI_
#include <winsock2.h>
#include <Windows.h>
#include <dml_provider_factory.h>
#include <wrl/client.h>
#include <iostream>
#include <thread>
#include <atomic>
#include <chrono>
#include <limits>
#include <algorithm>
#include <cmath>
#include <dxgi.h>
#include <utility>
#include <filesystem>
#include <memory>
#include <unordered_map>
#include <stdexcept>

#include "dml_detector.h"
#include "dml_gpu_context.h"
#include "onnx_fp16_converter.h"
#include "simd_utils.h"
#include "auth/embedded_model.h"
#include "sunone_aimbot_2.h"
#include "nodes/vision_runtime.h"
#include "postProcess.h"
#include "capture.h"
#include "runtime/input_state.h"
#include "other_tools.h"

namespace
{
float halfToFloat(uint16_t h) noexcept
{
    const uint32_t sign = static_cast<uint32_t>(h & 0x8000u) << 16;
    uint32_t exp = (h >> 10) & 0x1Fu;
    uint32_t mant = h & 0x03FFu;
    uint32_t bits = 0;
    if (exp == 0)
    {
        if (mant != 0)
        {
            exp = 127 - 15 + 1;
            while ((mant & 0x0400u) == 0)
            {
                mant <<= 1;
                --exp;
            }
            mant &= 0x03FFu;
            bits = sign | (exp << 23) | (mant << 13);
        }
        else
        {
            bits = sign;
        }
    }
    else if (exp == 0x1Fu)
    {
        bits = sign | 0x7F800000u | (mant << 13);
    }
    else
    {
        bits = sign | ((exp + (127 - 15)) << 23) | (mant << 13);
    }
    float out = 0.0f;
    std::memcpy(&out, &bits, sizeof(float));
    return out;
}

const float* getTensorFloatPtr(Ort::Value& tensor, std::vector<float>& fp32Scratch)
{
    auto info = tensor.GetTensorTypeAndShapeInfo();
    const auto elemType = info.GetElementType();
    if (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT)
        return tensor.GetTensorData<float>();

    if (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16)
    {
        const size_t count = info.GetElementCount();
        const auto* rawHalf = reinterpret_cast<const uint16_t*>(tensor.GetTensorData<Ort::Float16_t>());
        fp32Scratch.resize(count);
        if (SimdUtils::hasAvx2F16c())
        {
            SimdUtils::convertFp16ToFp32Avx2(rawHalf, fp32Scratch.data(), count);
        }
        else
        {
            for (size_t i = 0; i < count; ++i)
                fp32Scratch[i] = halfToFloat(rawHalf[i]);
        }
        return fp32Scratch.data();
    }
    return nullptr;
}

bool tryInt64ToInt(int64_t value, int* out)
{
    if (!out)
    {
        return false;
    }

    if (value < static_cast<int64_t>(std::numeric_limits<int>::min()) ||
        value > static_cast<int64_t>(std::numeric_limits<int>::max()))
    {
        return false;
    }

    *out = static_cast<int>(value);
    return true;
}

float sigmoidFloat(float x)
{
    if (x >= 0.0f)
    {
        const float z = std::exp(-x);
        return 1.0f / (1.0f + z);
    }
    const float z = std::exp(x);
    return z / (1.0f + z);
}

float softplusFloat(float x)
{
    if (x > 20.0f) return x;
    if (x < -20.0f) return std::exp(x);
    return std::log1p(std::exp(x));
}

bool isShape4(const std::vector<int64_t>& shape)
{
    return shape.size() == 4 && shape[0] > 0 && shape[1] > 0 && shape[2] > 0 && shape[3] > 0;
}

size_t nchwOffset(int batch, int channel, int y, int x, int channels, int height, int width)
{
    return (((static_cast<size_t>(batch) * static_cast<size_t>(channels) + static_cast<size_t>(channel))
        * static_cast<size_t>(height) + static_cast<size_t>(y)) * static_cast<size_t>(width))
        + static_cast<size_t>(x);
}

int findOutputIndex(const std::vector<std::string>& names, const char* wanted)
{
    for (int i = 0; i < static_cast<int>(names.size()); ++i)
    {
        if (names[i] == wanted)
            return i;
    }
    return -1;
}

OrtLoggingLevel getDmlOrtLogLevel()
{
    return config.verbose ? ORT_LOGGING_LEVEL_WARNING : ORT_LOGGING_LEVEL_ERROR;
}

std::vector<Detection> decodeSunPointRaw(
    const float* heat,
    const std::vector<int64_t>& heatShape,
    const float* box,
    const std::vector<int64_t>& boxShape,
    const float* offset,
    const std::vector<int64_t>& offsetShape,
    int batchIndex,
    int targetW,
    int targetH,
    float confThreshold,
    float nmsThreshold,
    int maxDetections,
    std::chrono::duration<double, std::milli>* nmsTime)
{
    std::vector<Detection> detections;
    if (!heat || !box || !offset || !isShape4(heatShape) || !isShape4(boxShape) || !isShape4(offsetShape))
        return detections;

    const int batch = static_cast<int>(heatShape[0]);
    const int classes = static_cast<int>(heatShape[1]);
    const int gridH = static_cast<int>(heatShape[2]);
    const int gridW = static_cast<int>(heatShape[3]);
    if (batchIndex < 0 || batchIndex >= batch || classes <= 0 || gridH <= 0 || gridW <= 0)
        return detections;
    if (boxShape[0] != heatShape[0] || boxShape[1] != 4 || boxShape[2] != heatShape[2] || boxShape[3] != heatShape[3])
        return detections;
    if (offsetShape[0] != heatShape[0] || offsetShape[1] != 2 || offsetShape[2] != heatShape[2] || offsetShape[3] != heatShape[3])
        return detections;

    const float strideX = static_cast<float>(targetW) / static_cast<float>(gridW);
    const float strideY = static_cast<float>(targetH) / static_cast<float>(gridH);
    const float logitThreshold = (confThreshold <= 0.0f)
        ? -std::numeric_limits<float>::infinity()
        : (confThreshold >= 1.0f
            ? std::numeric_limits<float>::infinity()
            : std::log(confThreshold / (1.0f - confThreshold)));
    detections.reserve(static_cast<size_t>(std::max(maxDetections, 16)));

    for (int c = 0; c < classes; ++c)
    {
        for (int y = 0; y < gridH; ++y)
        {
            for (int x = 0; x < gridW; ++x)
            {
                const size_t heatIdx = nchwOffset(batchIndex, c, y, x, classes, gridH, gridW);
                const float heatLogit = heat[heatIdx];
                if (heatLogit <= logitThreshold)
                    continue;
                const float score = sigmoidFloat(heatLogit);
                if (score <= confThreshold)
                    continue;

                bool isPeak = true;
                for (int yy = std::max(0, y - 1); yy <= std::min(gridH - 1, y + 1) && isPeak; ++yy)
                {
                    for (int xx = std::max(0, x - 1); xx <= std::min(gridW - 1, x + 1); ++xx)
                    {
                        if (yy == y && xx == x)
                            continue;
                        const size_t neighborIdx = nchwOffset(batchIndex, c, yy, xx, classes, gridH, gridW);
                        if (heat[neighborIdx] > heatLogit)
                        {
                            isPeak = false;
                            break;
                        }
                    }
                }
                if (!isPeak)
                    continue;

                const float offX = sigmoidFloat(offset[nchwOffset(batchIndex, 0, y, x, 2, gridH, gridW)]);
                const float offY = sigmoidFloat(offset[nchwOffset(batchIndex, 1, y, x, 2, gridH, gridW)]);
                const float centerX = (static_cast<float>(x) + offX) * strideX;
                const float centerY = (static_cast<float>(y) + offY) * strideY;

                const float left = softplusFloat(box[nchwOffset(batchIndex, 0, y, x, 4, gridH, gridW)]) * strideX;
                const float top = softplusFloat(box[nchwOffset(batchIndex, 1, y, x, 4, gridH, gridW)]) * strideY;
                const float right = softplusFloat(box[nchwOffset(batchIndex, 2, y, x, 4, gridH, gridW)]) * strideX;
                const float bottom = softplusFloat(box[nchwOffset(batchIndex, 3, y, x, 4, gridH, gridW)]) * strideY;

                const float x1 = std::clamp(centerX - left, 0.0f, static_cast<float>(targetW));
                const float y1 = std::clamp(centerY - top, 0.0f, static_cast<float>(targetH));
                const float x2 = std::clamp(centerX + right, 0.0f, static_cast<float>(targetW));
                const float y2 = std::clamp(centerY + bottom, 0.0f, static_cast<float>(targetH));
                if (x2 <= x1 || y2 <= y1)
                    continue;

                cv::Rect rect;
                rect.x = static_cast<int>(x1);
                rect.y = static_cast<int>(y1);
                rect.width = std::max(1, static_cast<int>(x2 - x1));
                rect.height = std::max(1, static_cast<int>(y2 - y1));
                detections.push_back(Detection{ rect, score, c });
            }
        }
    }

    if (maxDetections > 0 && detections.size() > static_cast<size_t>(maxDetections))
    {
        const auto kth = detections.begin() + maxDetections;
        std::nth_element(
            detections.begin(),
            kth,
            detections.end(),
            [](const Detection& a, const Detection& b) { return a.confidence > b.confidence; });
        detections.resize(static_cast<size_t>(maxDetections));
    }

    std::sort(
        detections.begin(),
        detections.end(),
        [](const Detection& a, const Detection& b) { return a.confidence > b.confidence; });
    NMS(detections, nmsThreshold, nmsTime);
    return detections;
}

}

std::string GetDMLDeviceName(int deviceId)
{
    Microsoft::WRL::ComPtr<IDXGIFactory1> dxgiFactory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&dxgiFactory))))
        return "Unknown";

    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    if (FAILED(dxgiFactory->EnumAdapters1(deviceId, &adapter)))
        return "Invalid device ID";

    DXGI_ADAPTER_DESC1 desc;
    if (FAILED(adapter->GetDesc1(&desc)))
        return "Failed to get description";

    std::wstring wname(desc.Description);
    return WideToUtf8(wname);
}

DirectMLDetector::DirectMLDetector(const std::string& model_path, int deviceId, bool cpuOnly)
    :
    env(getDmlOrtLogLevel(), "DML_Detector"),
    memory_info(Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault)),
    cpu_output_memory_info(Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU))
{
    device_id=std::max(0,deviceId);
    cpu_only=cpuOnly;
    if (!model_path.empty()&&!initializeModel(model_path))
    {
        std::cerr << "[DML] Detector started without an active model. "
                  << "Select another ONNX model or fix the model/provider compatibility." << std::endl;
    }
}

DirectMLDetector::~DirectMLDetector()
{
    shouldExit = true;
    inferenceCV.notify_all();
#if !defined(USE_CUDA) && defined(AIMBOT_HAS_DIRECTML_EX)
    bound_gpu_input_ = Ort::Value{ nullptr };
    io_binding_.reset();
#endif
    session = Ort::Session{ nullptr };
#if !defined(USE_CUDA) && defined(AIMBOT_HAS_DIRECTML_EX)
    gpu_context.reset();
#endif
}

bool DirectMLDetector::isReady() const
{
    return model_ready.load();
}

Ort::SessionOptions DirectMLDetector::createSessionOptions(
    bool useDirectML,
    GraphOptimizationLevel graphOptimizationLevel)
{
    Ort::SessionOptions options;
    options.SetLogId("DML_Detector");
    options.SetLogSeverityLevel(static_cast<int>(getDmlOrtLogLevel()));
    options.SetGraphOptimizationLevel(graphOptimizationLevel);
    options.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
    options.DisableMemPattern();
    options.SetIntraOpNumThreads(1);
    options.SetInterOpNumThreads(1);

    if (useDirectML)
    {
        const OrtApi& ortApi = Ort::GetApi();
        auto tryOverrideDenotation = [&](const char* denotation, int64_t val) {
            if (OrtStatus* st = ortApi.AddFreeDimensionOverride(options, denotation, val))
                ortApi.ReleaseStatus(st);
        };
        auto tryOverrideName = [&](const char* name, int64_t val) {
            if (OrtStatus* st = ortApi.AddFreeDimensionOverrideByName(options, name, val))
                ortApi.ReleaseStatus(st);
        };
        tryOverrideDenotation("DATA_BATCH", 1);
        tryOverrideName("batch", 1);
        tryOverrideName("batch_size", 1);
        tryOverrideName("N", 1);
        if (config.detection_resolution > 0)
        {
            const int64_t res = static_cast<int64_t>(config.detection_resolution);
            tryOverrideName("height", res);
            tryOverrideName("width", res);
            tryOverrideName("H", res);
            tryOverrideName("W", res);
        }

        bool attachedCustomDml = false;
#if !defined(USE_CUDA) && defined(AIMBOT_HAS_DIRECTML_EX)
        if (!gpu_context)
        {
            auto candidate = std::make_unique<DmlGpuContext>();
            std::string initErr;
            if (candidate->initialize(device_id, &initErr))
            {
                gpu_context = std::move(candidate);
            }
            else
            {
                std::cerr << "[DML] D3D12 Compute context unavailable (" << initErr
                          << "); falling back to standard DirectML provider." << std::endl;
            }
        }
        if (gpu_context && gpu_context->isReady())
        {
            std::string epErr;
            if (gpu_context->appendExecutionProvider(options, &epErr))
            {
                attachedCustomDml = true;
            }
            else
            {
                std::cerr << "[DML] SessionOptionsAppendExecutionProvider_DML1 failed (" << epErr
                          << "); falling back to standard DirectML provider." << std::endl;
                gpu_context.reset();
            }
        }
#endif
        if (!attachedCustomDml)
        {
            Ort::ThrowOnError(OrtSessionOptionsAppendExecutionProvider_DML(options, device_id));
        }
        using_gpu_io_binding = attachedCustomDml;
    }
    else
    {
        using_gpu_io_binding = false;
    }

    return options;
}

bool DirectMLDetector::tryInitializeModel(
    const std::string& model_path,
    const void* memoryData,
    size_t memorySize,
    bool useDirectML,
    GraphOptimizationLevel graphOptimizationLevel,
    const char* providerLabel,
    std::string* error)
{
    try
    {
        Ort::SessionOptions options = createSessionOptions(useDirectML, graphOptimizationLevel);
        std::unique_ptr<Ort::Session> sessionPtr;
        if (memoryData && memorySize > 0)
        {
            sessionPtr = std::make_unique<Ort::Session>(env, memoryData, memorySize, options);
        }
        else
        {
            std::wstring model_path_wide = std::filesystem::u8path(model_path).wstring();
            sessionPtr = std::make_unique<Ort::Session>(env, model_path_wide.c_str(), options);
        }
        Ort::Session& newSession = *sessionPtr;

        std::string newInputName = newSession.GetInputNameAllocated(0, allocator).get();

        std::vector<std::string> newOutputNames;
        const size_t outputCount = newSession.GetOutputCount();
        newOutputNames.reserve(outputCount);
        for (size_t i = 0; i < outputCount; ++i)
        {
            newOutputNames.emplace_back(newSession.GetOutputNameAllocated(i, allocator).get());
        }

        const int newHeatOutputIndex = findOutputIndex(newOutputNames, "heat");
        const int newBoxOutputIndex = findOutputIndex(newOutputNames, "box");
        const int newOffsetOutputIndex = findOutputIndex(newOutputNames, "offset");
        const bool newSunpointRawOutput =
            newHeatOutputIndex >= 0 &&
            newBoxOutputIndex >= 0 &&
            newOffsetOutputIndex >= 0;

        Ort::TypeInfo input_type_info = newSession.GetInputTypeInfo(0);
        auto input_tensor_info = input_type_info.GetTensorTypeAndShapeInfo();
        std::vector<int64_t> newInputShape = input_tensor_info.GetShape();
        ONNXTensorElementDataType newInputElemType = input_tensor_info.GetElementType();

        int newModelInputH = -1;
        int newModelInputW = -1;
        if (newInputShape.size() > 2)
        {
            int converted = 0;
            if (tryInt64ToInt(newInputShape[2], &converted))
                newModelInputH = converted;
        }
        if (newInputShape.size() > 3)
        {
            int converted = 0;
            if (tryInt64ToInt(newInputShape[3], &converted))
                newModelInputW = converted;
        }

        bool isStatic = true;
        for (auto d : newInputShape) if (d <= 0) isStatic = false;

        session = std::move(*sessionPtr);
#if !defined(USE_CUDA) && defined(AIMBOT_HAS_DIRECTML_EX)
        bound_gpu_input_ = Ort::Value{ nullptr };
        io_binding_.reset();
        bound_batch_ = 0;
        bound_w_ = 0;
        bound_h_ = 0;
        bound_tensor_gen_ = 0;
#endif
        input_name = std::move(newInputName);
        output_names = std::move(newOutputNames);
        output_name = output_names.empty() ? std::string() : output_names.front();
        output_name_ptrs.clear();
        output_name_ptrs.reserve(output_names.size());
        for (const auto& name : output_names)
            output_name_ptrs.push_back(name.c_str());

        input_shape = std::move(newInputShape);
        model_input_type = newInputElemType;
        model_input_h = newModelInputH;
        model_input_w = newModelInputW;
        model_input_static = isStatic;
        loaded_model_path = (memoryData && memorySize > 0) ? "[embedded]" : model_path;
        heat_output_index = newHeatOutputIndex;
        box_output_index = newBoxOutputIndex;
        offset_output_index = newOffsetOutputIndex;
        sunpoint_raw_output = newSunpointRawOutput;
        using_directml_provider = useDirectML;
        activeFp16Precision.store(model_input_type == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16, std::memory_order_relaxed);
        logged_first_zero_copy = false;
        logged_first_zero_copy_error = false;
        model_ready.store(true);

        std::string displayPath = (memoryData && memorySize > 0) ? "[embedded]" : model_path;
        std::cout << "[DML] Model initialized with " << providerLabel
                  << " provider: " << displayPath << std::endl;

        if (useDirectML && using_gpu_io_binding)
        {
            std::cout << "[DML] Native D3D12 Compute + Zero-Copy IoBinding active on "
                      << GetDMLDeviceName(device_id)
                      << (model_input_type == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16 ? " (FP16)" : " (FP32)")
                      << std::endl;
        }

        if (useDirectML && config.verbose)
            std::cout << "[DirectML] Using adapter: " << GetDMLDeviceName(device_id) << std::endl;

        if (config.verbose)
        {
            std::cout << "[DML] Outputs:";
            for (const auto& name : output_names)
                std::cout << " " << name;
            std::cout << (sunpoint_raw_output ? " (SunPoint raw)" : "") << std::endl;
        }

        return true;
    }
    catch (const Ort::Exception& e)
    {
        if (error) *error = e.what();
    }
    catch (const std::exception& e)
    {
        if (error) *error = e.what();
    }
    catch (...)
    {
        if (error) *error = "unknown exception";
    }

    return false;
}

bool DirectMLDetector::initializeModel(const std::string& model_path)
{
    env.UpdateEnvWithCustomLogLevel(getDmlOrtLogLevel());
    const bool hadReadySession = model_ready.load();

    std::vector<uint8_t> memoryBuffer;
    std::vector<uint8_t> fp16MemoryBuffer;
    const void* memData = nullptr;
    size_t memSize = 0;

    // Check if model file exists on disk, otherwise load embedded encrypted model
    if (model_path.empty() || !std::filesystem::exists(std::filesystem::u8path(model_path)))
    {
        memoryBuffer = EmbeddedModel::LoadModelFromMemory();
        if (!memoryBuffer.empty())
        {
            memData = memoryBuffer.data();
            memSize = memoryBuffer.size();
            std::cout << "[DML] Loading embedded AI model from memory ("
                      << (memSize / (1024 * 1024)) << " MB)..." << std::endl;
        }
        else
        {
            std::cerr << "[DML] Model file not found on disk: " << model_path
                      << " and embedded model could not be loaded." << std::endl;
            return false;
        }
    }

    auto runTryInitWith = [&](const std::string& pathArg, const void* bufPtr, size_t bufLen,
                              bool useDml, GraphOptimizationLevel level, const char* label, std::string* err) {
        return tryInitializeModel(pathArg, bufPtr, bufLen, useDml, level, label, err);
    };

    bool success = false;
    if (cpu_only)
    {
        std::string error;
        if (runTryInitWith(model_path, memData, memSize, false, GraphOptimizationLevel::ORT_ENABLE_ALL, "CPU", &error))
            success = true;
        else
            std::cerr << "[DML] CPU initialization failed: " << error << std::endl;
    }
    else
    {
        std::string effectiveModelPath = model_path;
        const void* effectiveMemData = memData;
        size_t effectiveMemSize = memSize;
        bool usingAutoFp16 = false;

        if (memData && memSize > 0)
        {
            auto conv = OnnxFp16Converter::convertModelMemory(
                static_cast<const uint8_t*>(memData), memSize, fp16MemoryBuffer);
            if (conv.status == OnnxFp16Converter::ConvertStatus::Converted && !fp16MemoryBuffer.empty())
            {
                effectiveMemData = fp16MemoryBuffer.data();
                effectiveMemSize = fp16MemoryBuffer.size();
                usingAutoFp16 = true;
                std::cout << "[DML] Auto-converted embedded model FP32 -> FP16 in memory ("
                          << conv.convertedTensors << " tensors)." << std::endl;
            }
        }
        else
        {
            bool usedCache = false;
            bool builtNow = false;
            std::string cacheMsg;
            effectiveModelPath = OnnxFp16Converter::getOrCreateFp16CacheFile(
                model_path, &usedCache, &builtNow, &cacheMsg);
            if (usedCache && effectiveModelPath != model_path)
            {
                usingAutoFp16 = true;
                if (builtNow)
                {
                    std::cout << "[DML] Auto-converted ONNX model FP32 -> FP16 (" << cacheMsg
                              << ") -> " << effectiveModelPath << std::endl;
                }
                else
                {
                    std::cout << "[DML] Using cached FP16 model: " << effectiveModelPath << std::endl;
                }
            }
        }

        auto tryDirectMlChain = [&](const std::string& p, const void* mPtr, size_t mLen) -> bool {
            std::string directMlError;
            if (runTryInitWith(p, mPtr, mLen, true, GraphOptimizationLevel::ORT_ENABLE_ALL, "DirectML", &directMlError))
                return true;
            std::string directMlCompatError;
            std::cerr << "[DML] Retrying DirectML with compatibility graph optimizations." << std::endl;
            return runTryInitWith(p, mPtr, mLen, true, GraphOptimizationLevel::ORT_ENABLE_BASIC, "DirectML compatibility", &directMlCompatError);
        };

        if (tryDirectMlChain(effectiveModelPath, effectiveMemData, effectiveMemSize))
        {
            success = true;
        }
        else if (usingAutoFp16)
        {
            std::cerr << "[DML] Auto-FP16 session could not start; falling back to original FP32 model." << std::endl;
            if (!memData && effectiveModelPath != model_path)
            {
                std::error_code rmEc;
                std::filesystem::remove(std::filesystem::u8path(effectiveModelPath), rmEc);
            }
            if (tryDirectMlChain(model_path, memData, memSize))
                success = true;
        }

        if (!success)
        {
            std::string cpuError;
            std::cerr << "[DML] Falling back to ONNX Runtime CPU provider. Detection may be slower." << std::endl;
            if (runTryInitWith(model_path, memData, memSize, false, GraphOptimizationLevel::ORT_ENABLE_ALL, "CPU", &cpuError))
            {
                success = true;
            }
        }
    }

    // Securely wipe decrypted buffers from RAM after session creation
    EmbeddedModel::SecureWipe(fp16MemoryBuffer);
    EmbeddedModel::SecureWipe(memoryBuffer);

    if (success)
    {
        return true;
    }

    if (hadReadySession)
    {
        std::cerr << "[DML] Keeping the previous working detector session." << std::endl;
    }
    else
    {
        model_ready.store(false);
        using_directml_provider = false;
    }

    return false;
}

void DirectMLDetector::preprocessFrameToTensor(const cv::Mat& frame, float* dst, int target_w, int target_h)
{
    if (!dst || target_w <= 0 || target_h <= 0)
        return;

    const size_t channelSize = static_cast<size_t>(target_w) * static_cast<size_t>(target_h);
    cv::Mat rgbPlanes[3] = {
        cv::Mat(target_h, target_w, CV_32F, dst),
        cv::Mat(target_h, target_w, CV_32F, dst + channelSize),
        cv::Mat(target_h, target_w, CV_32F, dst + channelSize * 2)
    };

    auto clearTensor = [&]()
    {
        rgbPlanes[0].setTo(0.0f);
        rgbPlanes[1].setTo(0.0f);
        rgbPlanes[2].setTo(0.0f);
    };

    if (frame.empty())
    {
        clearTensor();
        return;
    }

    if (frame.channels() == 1)
    {
        cv::Mat grayResized;
        if (frame.cols != target_w || frame.rows != target_h)
        {
            cv::resize(frame, preprocessGrayResizeBuffer, cv::Size(target_w, target_h), 0, 0, cv::INTER_LINEAR);
            grayResized = preprocessGrayResizeBuffer;
        }
        else
        {
            grayResized = frame;
        }

        grayResized.convertTo(preprocessGrayFloatBuffer, CV_32F, 1.0f / 255.0f);
        preprocessGrayFloatBuffer.copyTo(rgbPlanes[0]);
        preprocessGrayFloatBuffer.copyTo(rgbPlanes[1]);
        preprocessGrayFloatBuffer.copyTo(rgbPlanes[2]);
        return;
    }

    cv::Mat bgrFrame;
    switch (frame.channels())
    {
    case 4:
        cv::cvtColor(frame, preprocessBgrBuffer, cv::COLOR_BGRA2BGR);
        bgrFrame = preprocessBgrBuffer;
        break;
    case 3:
        bgrFrame = frame;
        break;
    default:
        clearTensor();
        return;
    }

    cv::Mat resizedBgr;
    if (bgrFrame.cols != target_w || bgrFrame.rows != target_h)
    {
        cv::resize(bgrFrame, preprocessResizeBuffer, cv::Size(target_w, target_h), 0, 0, cv::INTER_LINEAR);
        resizedBgr = preprocessResizeBuffer;
    }
    else
    {
        resizedBgr = bgrFrame;
    }

    resizedBgr.convertTo(preprocessFloatBuffer, CV_32FC3, 1.0f / 255.0f);

    cv::Mat bgrToRgbPlanes[3] = {
        rgbPlanes[2],
        rgbPlanes[1],
        rgbPlanes[0]
    };
    cv::split(preprocessFloatBuffer, bgrToRgbPlanes);
}

std::vector<std::vector<Detection>> DirectMLDetector::decodeOutputs(
    std::vector<Ort::Value>& output_tensors,
    size_t batch_size,
    int target_w,
    int target_h,
    const std::vector<std::pair<int, int>>& orig_sizes,
    const NodeGraph::Node& settings,
    std::chrono::duration<double, std::milli>& nmsTimeTmp)
{
    std::vector<std::vector<Detection>> empty;
    if (output_tensors.empty())
        return empty;

    std::vector<std::vector<Detection>> batchDetections(batch_size);
    const float conf_thr = static_cast<float>(NodeGraph::parameter(settings, "confidence_threshold"));
    const float nms_thr = static_cast<float>(NodeGraph::parameter(settings, "nms_threshold"));
    const int max_detections = std::max(1, static_cast<int>(NodeGraph::parameter(settings, "max_detections")));

    outputFp32Scratch.resize(output_tensors.size());

    if (sunpoint_raw_output)
    {
        const int heatIdx = heat_output_index;
        const int boxIdx = box_output_index;
        const int offsetIdx = offset_output_index;
        if (heatIdx < 0 || boxIdx < 0 || offsetIdx < 0)
        {
            std::cerr << "[DirectMLDetector] SunPoint raw outputs are missing." << std::endl;
            return empty;
        }

        const float* heatData = getTensorFloatPtr(output_tensors[heatIdx], outputFp32Scratch[heatIdx]);
        const float* boxData = getTensorFloatPtr(output_tensors[boxIdx], outputFp32Scratch[boxIdx]);
        const float* offsetData = getTensorFloatPtr(output_tensors[offsetIdx], outputFp32Scratch[offsetIdx]);
        if (!heatData || !boxData || !offsetData)
            return empty;

        std::vector<int64_t> heatShape = output_tensors[heatIdx].GetTensorTypeAndShapeInfo().GetShape();
        std::vector<int64_t> boxShape = output_tensors[boxIdx].GetTensorTypeAndShapeInfo().GetShape();
        std::vector<int64_t> offsetShape = output_tensors[offsetIdx].GetTensorTypeAndShapeInfo().GetShape();

        for (size_t b = 0; b < batch_size; ++b)
        {
            std::vector<Detection> detections = decodeSunPointRaw(
                heatData,
                heatShape,
                boxData,
                boxShape,
                offsetData,
                offsetShape,
                static_cast<int>(b),
                target_w,
                target_h,
                conf_thr,
                nms_thr,
                max_detections,
                &nmsTimeTmp);

            const int orig_w = orig_sizes[b].first;
            const int orig_h = orig_sizes[b].second;
            if (target_w != orig_w || target_h != orig_h)
            {
                float scaleX = static_cast<float>(orig_w) / target_w;
                float scaleY = static_cast<float>(orig_h) / target_h;
                for (auto& d : detections)
                {
                    d.box.x = static_cast<int>(d.box.x * scaleX);
                    d.box.y = static_cast<int>(d.box.y * scaleY);
                    d.box.width = static_cast<int>(d.box.width * scaleX);
                    d.box.height = static_cast<int>(d.box.height * scaleY);
                }
            }

            batchDetections[b] = std::move(detections);
        }
        return batchDetections;
    }

    const float* outData = getTensorFloatPtr(output_tensors.front(), outputFp32Scratch.front());
    if (!outData)
        return empty;

    Ort::TensorTypeAndShapeInfo outInfo = output_tensors.front().GetTensorTypeAndShapeInfo();
    std::vector<int64_t> outShape = outInfo.GetShape();
    if (outShape.size() < 3)
    {
        std::cerr << "[DirectMLDetector] Unexpected output tensor rank." << std::endl;
        return empty;
    }

    int rows = 0;
    int cols = 0;
    if (!tryInt64ToInt(outShape[1], &rows) || !tryInt64ToInt(outShape[2], &cols) || rows <= 0 || cols <= 0)
    {
        std::cerr << "[DirectMLDetector] Output tensor dimensions are invalid." << std::endl;
        return empty;
    }
    const int explicitClasses = static_cast<int>(NodeGraph::parameter(settings, "class_count"));
    const int num_classes = explicitClasses > 0 ? explicitClasses : rows - 4;

    for (size_t b = 0; b < batch_size; ++b)
    {
        const float* ptr = outData + b * rows * cols;
        std::vector<int64_t> shp = { static_cast<int64_t>(rows), static_cast<int64_t>(cols) };
        std::vector<Detection> detections = postProcessYoloDML(ptr, shp, num_classes, conf_thr, nms_thr, max_detections, &nmsTimeTmp);

        const int orig_w = orig_sizes[b].first;
        const int orig_h = orig_sizes[b].second;
        if (target_w != orig_w || target_h != orig_h)
        {
            float scaleX = static_cast<float>(orig_w) / target_w;
            float scaleY = static_cast<float>(orig_h) / target_h;
            for (auto& d : detections)
            {
                d.box.x = static_cast<int>(d.box.x * scaleX);
                d.box.y = static_cast<int>(d.box.y * scaleY);
                d.box.width = static_cast<int>(d.box.width * scaleX);
                d.box.height = static_cast<int>(d.box.height * scaleY);
            }
        }

        batchDetections[b] = std::move(detections);
    }

    return batchDetections;
}

#if !defined(USE_CUDA) && defined(AIMBOT_HAS_DIRECTML_EX)
bool DirectMLDetector::ensureGpuIoBinding(size_t batchSize, int targetW, int targetH, size_t byteSize)
{
    if (!gpu_context || !gpu_context->isReady())
        return false;

    const uint64_t currentGen = gpu_context->tensorGeneration();
    if (io_binding_ &&
        bound_batch_ == batchSize &&
        bound_w_ == targetW &&
        bound_h_ == targetH &&
        bound_tensor_gen_ == currentGen)
    {
        return true;
    }

    if (!io_binding_)
    {
        io_binding_ = std::make_unique<Ort::IoBinding>(session);
    }
    else
    {
        io_binding_->ClearBoundInputs();
        io_binding_->ClearBoundOutputs();
    }

    std::vector<int64_t> ort_input_shape{
        static_cast<int64_t>(batchSize),
        3,
        static_cast<int64_t>(targetH),
        static_cast<int64_t>(targetW)
    };
    bound_gpu_input_ = gpu_context->createBoundInputTensor(ort_input_shape, model_input_type, byteSize);
    io_binding_->BindInput(input_name.c_str(), bound_gpu_input_);
    for (const auto& outName : output_names)
        io_binding_->BindOutput(outName.c_str(), cpu_output_memory_info);

    bound_batch_ = batchSize;
    bound_w_ = targetW;
    bound_h_ = targetH;
    bound_tensor_gen_ = currentGen;
    return true;
}
#endif

std::vector<Detection> DirectMLDetector::detectGpuSurface(
    const DmlSharedSurface& surface,
    const NodeGraph::Node& settings,
    bool* usedZeroCopy)
{
    if (usedZeroCopy) *usedZeroCopy = false;
    std::vector<Detection> empty;
    if (!isReady() || !surface.valid())
        return empty;

#if !defined(USE_CUDA) && defined(AIMBOT_HAS_DIRECTML_EX)
    if (!using_directml_provider || !using_gpu_io_binding || !gpu_context || !gpu_context->matchesAdapter(surface.adapterLuid))
        return empty;
    if (output_name_ptrs.empty())
        return empty;

    const int model_h = model_input_h;
    const int model_w = model_input_w;
    const bool useFixed = (model_input_static || NodeGraph::parameter(settings, "fixed_input_size") != 0) && model_h > 0 && model_w > 0;
    const int target_h = useFixed ? model_h : surface.height;
    const int target_w = useFixed ? model_w : surface.width;
    if (target_h <= 0 || target_w <= 0)
        return empty;

    auto t0 = std::chrono::steady_clock::now();
    std::string gpuErr;
    if (!gpu_context->preprocessSharedSurface(surface, target_w, target_h, model_input_type, &gpuErr))
    {
        zeroCopyErrorsTotal.fetch_add(1, std::memory_order_relaxed);
        if (!logged_first_zero_copy_error)
        {
            logged_first_zero_copy_error = true;
            std::cerr << "[DML] Zero-Copy shared surface failed, falling back to CPU frame: "
                      << (gpuErr.empty() ? "unknown error" : gpuErr) << std::endl;
        }
        return empty;
    }
    auto t1 = std::chrono::steady_clock::now();

    const size_t elemBytes = (model_input_type == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16) ? 2 : 4;
    const size_t byteSize = static_cast<size_t>(3) * static_cast<size_t>(target_h) * static_cast<size_t>(target_w) * elemBytes;
    if (!ensureGpuIoBinding(1, target_w, target_h, byteSize))
        return empty;

    auto t2 = std::chrono::steady_clock::now();
    session.Run(Ort::RunOptions{ nullptr }, *io_binding_);
    auto t3 = std::chrono::steady_clock::now();

    auto output_tensors = io_binding_->GetOutputValues();
    auto t4 = std::chrono::steady_clock::now();

    std::chrono::duration<double, std::milli> nmsTimeTmp{ 0 };
    std::vector<std::pair<int, int>> origSizes{ { surface.width, surface.height } };
    auto batch = decodeOutputs(output_tensors, 1, target_w, target_h, origSizes, settings, nmsTimeTmp);
    auto t5 = std::chrono::steady_clock::now();

    lastPreprocessTimeDML = t1 - t0;
    lastInferenceTimeDML = t3 - t2;
    lastCopyTimeDML = t4 - t3;
    lastPostprocessTimeDML = t5 - t4;
    lastNmsTimeDML = nmsTimeTmp;

    zeroCopyFramesTotal.fetch_add(1, std::memory_order_relaxed);
    if (!logged_first_zero_copy)
    {
        logged_first_zero_copy = true;
        std::cout << "[DML] Zero-Copy GPU->GPU verified! First captured frame processed directly in VRAM "
                  << "(preprocess=" << lastPreprocessTimeDML.count()
                  << " ms, infer=" << lastInferenceTimeDML.count() << " ms)" << std::endl;
    }

    if (usedZeroCopy) *usedZeroCopy = true;
    return batch.empty() ? empty : std::move(batch.front());
#else
    return empty;
#endif
}

std::vector<std::vector<Detection>> DirectMLDetector::detectBatch(const std::vector<cv::Mat>& frames, const NodeGraph::Node& settings)
{
    std::vector<std::vector<Detection>> empty;
    if (!isReady()) return empty;
    if (frames.empty()) return empty;
    const size_t batch_size = frames.size();

    const int model_h = model_input_h;
    const int model_w = model_input_w;
    const bool useFixed = (model_input_static||NodeGraph::parameter(settings,"fixed_input_size")!=0) && model_h > 0 && model_w > 0;

    const int target_h = useFixed ? model_h : frames.front().rows;
    const int target_w = useFixed ? model_w : frames.front().cols;
    if(target_h<=0||target_w<=0)return empty;
    if (output_name_ptrs.empty())
    {
        std::cerr << "[DirectMLDetector] No output tensors are defined." << std::endl;
        return empty;
    }

    std::vector<std::pair<int, int>> origSizes;
    origSizes.reserve(batch_size);
    for (const auto& f : frames)
        origSizes.emplace_back(f.cols, f.rows);

#if !defined(USE_CUDA) && defined(AIMBOT_HAS_DIRECTML_EX)
    if (using_directml_provider && using_gpu_io_binding && gpu_context && gpu_context->isReady())
    {
        auto t0 = std::chrono::steady_clock::now();
        if (gpu_context->preprocessCpuBatch(frames, target_w, target_h, model_input_type, nullptr))
        {
            auto t1 = std::chrono::steady_clock::now();
            const size_t elemBytes = (model_input_type == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16) ? 2 : 4;
            const size_t byteSize = batch_size * static_cast<size_t>(3) * static_cast<size_t>(target_h) * static_cast<size_t>(target_w) * elemBytes;
            if (ensureGpuIoBinding(batch_size, target_w, target_h, byteSize))
            {
                auto t2 = std::chrono::steady_clock::now();
                session.Run(Ort::RunOptions{ nullptr }, *io_binding_);
                auto t3 = std::chrono::steady_clock::now();

                auto output_tensors = io_binding_->GetOutputValues();
                auto t4 = std::chrono::steady_clock::now();

                std::chrono::duration<double, std::milli> nmsTimeTmp{ 0 };
                auto batchDetections = decodeOutputs(output_tensors, batch_size, target_w, target_h, origSizes, settings, nmsTimeTmp);
                auto t5 = std::chrono::steady_clock::now();

                lastPreprocessTimeDML = t1 - t0;
                lastInferenceTimeDML = t3 - t2;
                lastCopyTimeDML = t4 - t3;
                lastPostprocessTimeDML = t5 - t4;
                lastNmsTimeDML = nmsTimeTmp;
                gpuUploadFramesTotal.fetch_add(batch_size, std::memory_order_relaxed);
                return batchDetections;
            }
        }
    }
#endif

    auto t0 = std::chrono::steady_clock::now();
    const size_t frameTensorSize =
        static_cast<size_t>(3) * static_cast<size_t>(target_h) * static_cast<size_t>(target_w);
    input_tensor_values.resize(batch_size * frameTensorSize);

    for (size_t b = 0; b < batch_size; ++b)
    {
        float* dst = input_tensor_values.data() + b * frameTensorSize;
        preprocessFrameToTensor(frames[b], dst, target_w, target_h);
    }
    auto t1 = std::chrono::steady_clock::now();

    std::vector<int64_t> ort_input_shape{
        static_cast<int64_t>(batch_size),
        3,
        static_cast<int64_t>(target_h),
        static_cast<int64_t>(target_w)
    };
    Ort::Value input_tensor{ nullptr };
    if (model_input_type == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16)
    {
        input_tensor_fp16_values.resize(input_tensor_values.size());
        for (size_t i = 0; i < input_tensor_values.size(); ++i)
            input_tensor_fp16_values[i] = OnnxFp16Converter::floatToHalfBits(input_tensor_values[i]);
        input_tensor = Ort::Value::CreateTensor<Ort::Float16_t>(
            memory_info,
            reinterpret_cast<Ort::Float16_t*>(input_tensor_fp16_values.data()),
            input_tensor_fp16_values.size(),
            ort_input_shape.data(),
            ort_input_shape.size());
    }
    else
    {
        input_tensor = Ort::Value::CreateTensor<float>(
            memory_info, input_tensor_values.data(), input_tensor_values.size(),
            ort_input_shape.data(), ort_input_shape.size());
    }

    const char* input_names[] = { input_name.c_str() };

    auto t2 = std::chrono::steady_clock::now();
    auto output_tensors = session.Run(Ort::RunOptions{ nullptr },
        input_names, &input_tensor, 1,
        output_name_ptrs.data(), output_name_ptrs.size());
    auto t3 = std::chrono::steady_clock::now();

    auto t4 = std::chrono::steady_clock::now();
    std::chrono::duration<double, std::milli> nmsTimeTmp{ 0 };
    auto batchDetections = decodeOutputs(output_tensors, batch_size, target_w, target_h, origSizes, settings, nmsTimeTmp);
    auto t5 = std::chrono::steady_clock::now();

    lastPreprocessTimeDML = t1 - t0;
    lastInferenceTimeDML = t3 - t2;
    lastCopyTimeDML = t4 - t3;
    lastPostprocessTimeDML = t5 - t4;
    lastNmsTimeDML = nmsTimeTmp;
    cpuFallbackFramesTotal.fetch_add(batch_size, std::memory_order_relaxed);

    return batchDetections;
}

void DirectMLDetector::processFrame(
    const cv::Mat& detection_frame,
    const cv::Mat& source_frame,
    std::chrono::steady_clock::time_point frameTimestamp)
{
    const auto generation=detectionBuffer.currentGeneration();
    detectionBuffer.withCurrentGeneration(generation,[&] {
        auto packet=NodeVision::makeFrame(detection_frame,source_frame,frameTimestamp,generation);
        std::lock_guard<std::mutex> lock(inferenceMutex);
        currentGraphFrame=std::move(packet);
        frameReady=true;
        inferenceCV.notify_one();
    });
}

void DirectMLDetector::processFrameGpu(
    const DmlSharedSurface& surface,
    std::chrono::steady_clock::time_point frameTimestamp)
{
    const auto generation = detectionBuffer.currentGeneration();
    detectionBuffer.withCurrentGeneration(generation, [&] {
        auto packet = NodeVision::makeFrameDmlGpu(surface, frameTimestamp, generation);
        std::lock_guard<std::mutex> lock(inferenceMutex);
        currentGraphFrame = std::move(packet);
        frameReady = true;
        inferenceCV.notify_one();
    });
}

void DirectMLDetector::dmlInferenceThread()
{
    struct ModelSlot
    {
        std::unique_ptr<DirectMLDetector> detector;
        std::string fingerprint;
        std::string error;
        std::chrono::steady_clock::time_point attemptedAt{};
    };
    std::unordered_map<int,ModelSlot> models;
    auto infer=[&](int nodeKey,const NodeGraph::FrameStream& packet,const NodeGraph::Node& settings)->NodeGraph::DetectionStream {
        try
        {
            const std::string backend=NodeGraph::textParameter(settings,"backend");
            if(backend!="DML"&&backend!="CPU")throw std::runtime_error("This build supports DML/CPU inference, not "+backend);
            const std::string path=NodeVision::resolveModelPath(settings);
            if(path.empty())throw std::runtime_error("Select a model for this Inference node.");
            const int device=static_cast<int>(NodeGraph::parameter(settings,"dml_device_id"));
            const std::string fingerprint=path+"|"+std::to_string(device)+"|"+backend;
            auto& slot=models[nodeKey];
            const auto now=std::chrono::steady_clock::now();
            if(slot.fingerprint!=fingerprint||!slot.detector||!slot.detector->isReady())
            {
                if(slot.fingerprint==fingerprint&&now-slot.attemptedAt<std::chrono::seconds(2))
                {NodeVision::reportError(nodeKey,slot.error);return {};}
                slot.fingerprint=fingerprint;slot.attemptedAt=now;
                slot.detector.reset();
                slot.detector=std::make_unique<DirectMLDetector>(path,device,backend=="CPU");
                if(!slot.detector->isReady())throw std::runtime_error("The selected model/provider could not be initialized.");
                activeFp16Precision.store(slot.detector->activeFp16Precision.load(std::memory_order_relaxed), std::memory_order_relaxed);
            }
            std::vector<Detection> singleDetections;
            bool ranZeroCopy = false;
            const auto nativeStorage = NodeVision::storage(packet);
            if (nativeStorage && nativeStorage->dmlGpu.valid() && backend != "CPU")
            {
                singleDetections = slot.detector->detectGpuSurface(nativeStorage->dmlGpu, settings, &ranZeroCopy);
            }
            if (!ranZeroCopy)
            {
                const cv::Mat image=NodeVision::cpuImage(packet);
                if(image.empty())throw std::runtime_error("Inference received an empty image.");
                const auto detected=slot.detector->detectBatch({image},settings);
                if(detected.empty())throw std::runtime_error("Model inference produced no output batch.");
                singleDetections = detected.back();
            }
            auto result=std::make_shared<NodeGraph::DetectionFrame>();
            result->version=packet->version;result->generation=packet->generation;
            result->timestampSeconds=packet->timestampSeconds;result->width=packet->width;result->height=packet->height;result->fresh=true;
            result->modelName=NodeGraph::textParameter(settings,"model_path");
            result->objects.reserve(singleDetections.size());
            for(const auto& detection:singleDetections)result->objects.push_back({static_cast<double>(detection.box.x),static_cast<double>(detection.box.y),
                static_cast<double>(detection.box.width),static_cast<double>(detection.box.height),detection.classId,detection.confidence});
            lastPreprocessTimeDML=slot.detector->lastPreprocessTimeDML;lastInferenceTimeDML=slot.detector->lastInferenceTimeDML;
            lastCopyTimeDML=slot.detector->lastCopyTimeDML;lastPostprocessTimeDML=slot.detector->lastPostprocessTimeDML;lastNmsTimeDML=slot.detector->lastNmsTimeDML;
            activeFp16Precision.store(slot.detector->activeFp16Precision.load(std::memory_order_relaxed), std::memory_order_relaxed);
            uint64_t zcSum = 0, upSum = 0, fbSum = 0, errSum = 0;
            for (const auto& kv : models)
            {
                if (!kv.second.detector) continue;
                zcSum += kv.second.detector->zeroCopyFramesTotal.load(std::memory_order_relaxed);
                upSum += kv.second.detector->gpuUploadFramesTotal.load(std::memory_order_relaxed);
                fbSum += kv.second.detector->cpuFallbackFramesTotal.load(std::memory_order_relaxed);
                errSum += kv.second.detector->zeroCopyErrorsTotal.load(std::memory_order_relaxed);
            }
            zeroCopyFramesTotal.store(zcSum, std::memory_order_relaxed);
            gpuUploadFramesTotal.store(upSum, std::memory_order_relaxed);
            cpuFallbackFramesTotal.store(fbSum, std::memory_order_relaxed);
            zeroCopyErrorsTotal.store(errSum, std::memory_order_relaxed);
            slot.error.clear();NodeVision::reportError(nodeKey,"");
            return result;
        }
        catch(const std::exception& error)
        {
            const auto slot=models.find(nodeKey);if(slot!=models.end())slot->second.error=error.what();
            NodeVision::reportError(nodeKey,error.what());return {};
        }
    };
    try
    {
        std::uint64_t providerRevision=0;
        while(!shouldExit)
        {
            const auto revision=NodeGraph::service().revision();
            if(revision!=providerRevision)
            {
                const auto active=NodeGraph::service().providerNodes(NodeGraph::NodeKind::Inference);
                for(auto it=models.begin();it!=models.end();)
                {
                    const bool keep=std::any_of(active.begin(),active.end(),[&](const NodeGraph::Node& node){
                        return node.runtimeKey==it->first&&NodeGraph::parameter(node,"enabled")!=0;});
                    if(!keep)it=models.erase(it);else ++it;
                }
                providerRevision=revision;
            }
            NodeGraph::FrameStream frame;
            {
                std::unique_lock<std::mutex> lock(inferenceMutex);
                inferenceCV.wait_for(lock,std::chrono::milliseconds(50),[&]{return frameReady||shouldExit;});
                if(shouldExit)break;
                if(!frameReady)continue;
                frame=std::move(currentGraphFrame);frameReady=false;
            }
            if(!frame||detectionBuffer.isPaused()||!detectionBuffer.withCurrentGeneration(frame->generation,[]{}))continue;
            NodeVision::processFrame(frame,infer);
        }
    }
    catch(const std::exception& error)
    {
        std::cerr<<"[DML] Vision thread failed: "<<error.what()<<std::endl;
        shouldExit=true;inferenceCV.notify_all();detectionBuffer.cv.notify_all();
    }
}
