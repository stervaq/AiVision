// Verifies both D3D12 Compute paths against the reference CPU preprocess:
//   1. CPU cv::Mat -> D3D12 Upload + HLSL Compute Shader -> DirectML IoBinding
//   2. D3D11 Shared Texture + Shared Fence -> D3D12 OpenSharedHandle + HLSL Compute -> DirectML IoBinding (true Zero-Copy)
// Skips (exit 0) only when no DirectML GPU or ONNX model is available.
//   dml_gpu_context_tests [model.onnx] [image.jpg] [--bench N]
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <d3d11_4.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <opencv2/opencv.hpp>

#include "dml_gpu_context.h"
#include "onnx_fp16_converter.h"

namespace
{
using Clock = std::chrono::steady_clock;
using Microsoft::WRL::ComPtr;

[[noreturn]] void fail(const std::string& message)
{
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
}

void require(bool condition, const std::string& message)
{
    if (!condition)
        fail(message);
}

std::string findDefaultModelPath()
{
    const char* candidates[] = {
        "models/cs_v5_teams_s.onnx",
        "../../dist/AiVision/models/cs_v5_teams_s.onnx",
        "../dist/AiVision/models/cs_v5_teams_s.onnx",
        "C:/sunone_aimbot_2/dist/AiVision/models/cs_v5_teams_s.onnx"
    };
    for (const char* c : candidates)
    {
        if (std::filesystem::exists(c))
            return c;
    }
    return "models/cs_v5_teams_s.onnx";
}

// Mathematical FP32 reference: normalize [0..1] in float32, bilinear resize in float32, BGR->RGB NCHW.
std::vector<float> referenceTensor(const cv::Mat& bgr, int w, int h)
{
    cv::Mat f;
    bgr.convertTo(f, CV_32FC3, 1.0 / 255.0);
    cv::Mat resized;
    if (f.cols != w || f.rows != h)
        cv::resize(f, resized, cv::Size(w, h), 0, 0, cv::INTER_LINEAR);
    else
        resized = f;
    std::vector<float> out(static_cast<size_t>(3) * w * h);
    cv::Mat planes[3] = {
        cv::Mat(h, w, CV_32F, out.data() + static_cast<size_t>(w) * h * 2),
        cv::Mat(h, w, CV_32F, out.data() + static_cast<size_t>(w) * h),
        cv::Mat(h, w, CV_32F, out.data())
    };
    cv::split(resized, planes);
    return out;
}

// Legacy CPU preprocess path (uint8 resize -> float32 normalize -> split) for apples-to-apples speed comparison.
std::vector<float> legacyCpuTensor(const cv::Mat& bgr, int w, int h)
{
    cv::Mat resized;
    if (bgr.cols != w || bgr.rows != h)
        cv::resize(bgr, resized, cv::Size(w, h), 0, 0, cv::INTER_LINEAR);
    else
        resized = bgr;
    cv::Mat f;
    resized.convertTo(f, CV_32FC3, 1.0 / 255.0);
    std::vector<float> out(static_cast<size_t>(3) * w * h);
    cv::Mat planes[3] = {
        cv::Mat(h, w, CV_32F, out.data() + static_cast<size_t>(w) * h * 2),
        cv::Mat(h, w, CV_32F, out.data() + static_cast<size_t>(w) * h),
        cv::Mat(h, w, CV_32F, out.data())
    };
    cv::split(f, planes);
    return out;
}

std::vector<float> runSession(Ort::Session& session, Ort::Value& input, const char* inputName, const char* outputName)
{
    auto outputs = session.Run(Ort::RunOptions{ nullptr }, &inputName, &input, 1, &outputName, 1);
    const auto info = outputs.front().GetTensorTypeAndShapeInfo();
    const float* data = outputs.front().GetTensorData<float>();
    return std::vector<float>(data, data + info.GetElementCount());
}

std::vector<float> runIoBinding(
    Ort::Session& session,
    Ort::Value& gpuInput,
    const char* inputName,
    const char* outputName,
    const Ort::MemoryInfo& cpuOutMem)
{
    Ort::IoBinding binding(session);
    binding.BindInput(inputName, gpuInput);
    binding.BindOutput(outputName, cpuOutMem);
    session.Run(Ort::RunOptions{ nullptr }, binding);
    auto outputs = binding.GetOutputValues();
    const auto info = outputs.front().GetTensorTypeAndShapeInfo();
    const size_t count = info.GetElementCount();
    if (info.GetElementType() == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16)
    {
        const auto* rawHalf = reinterpret_cast<const uint16_t*>(outputs.front().GetTensorData<Ort::Float16_t>());
        std::vector<float> decoded(count);
        for (size_t i = 0; i < count; ++i)
            decoded[i] = OnnxFp16Converter::halfBitsToFloat(rawHalf[i]);
        return decoded;
    }
    const float* data = outputs.front().GetTensorData<float>();
    return std::vector<float>(data, data + count);
}

// Reproduces the exact D3D11.1 shared texture + shared fence ring used by DuplicationAPIScreenCapture.
struct TestD3d11SharedProducer
{
    static inline uint64_t nextTestPoolId = 1000;
    uint64_t poolId = ++nextTestPoolId;
    LUID adapterLuid{};
    ComPtr<ID3D11Device5> device5;
    ComPtr<ID3D11DeviceContext4> context4;
    ComPtr<ID3D11Fence> fence;
    HANDLE sharedFenceHandle = nullptr;
    ComPtr<ID3D11Texture2D> sourceGpuTex;
    std::array<ComPtr<ID3D11Texture2D>, DmlSharedSurface::kMaxSlots> slotTextures{};
    std::array<HANDLE, DmlSharedSurface::kMaxSlots> sharedTexHandles{};
    uint64_t fenceValue = 0;
    uint32_t nextSlot = 0;
    int width = 0;
    int height = 0;

    ~TestD3d11SharedProducer()
    {
        for (HANDLE& h : sharedTexHandles)
        {
            if (h) { CloseHandle(h); h = nullptr; }
        }
        if (sharedFenceHandle)
        {
            CloseHandle(sharedFenceHandle);
            sharedFenceHandle = nullptr;
        }
    }

    bool init(const cv::Mat& bgrImage)
    {
        cv::Mat bgra;
        cv::cvtColor(bgrImage, bgra, cv::COLOR_BGR2BGRA);
        width = bgra.cols;
        height = bgra.rows;

        ComPtr<IDXGIFactory1> factory;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))
            return false;
        ComPtr<IDXGIAdapter1> adapter;
        if (FAILED(factory->EnumAdapters1(0, &adapter)) || !adapter)
            return false;
        DXGI_ADAPTER_DESC1 desc{};
        if (FAILED(adapter->GetDesc1(&desc)))
            return false;
        adapterLuid = desc.AdapterLuid;

        const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
        ComPtr<ID3D11Device> dev;
        ComPtr<ID3D11DeviceContext> ctx;
        if (FAILED(D3D11CreateDevice(
                adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0,
                levels, ARRAYSIZE(levels), D3D11_SDK_VERSION, &dev, nullptr, &ctx)))
            return false;

        if (FAILED(dev.As(&device5)) || FAILED(ctx.As(&context4)))
            return false;

        if (FAILED(device5->CreateFence(0, D3D11_FENCE_FLAG_SHARED, IID_PPV_ARGS(&fence))))
            return false;
        if (FAILED(fence->CreateSharedHandle(nullptr, GENERIC_ALL, nullptr, &sharedFenceHandle)))
            return false;

        D3D11_TEXTURE2D_DESC srcDesc{};
        srcDesc.Width = static_cast<UINT>(width);
        srcDesc.Height = static_cast<UINT>(height);
        srcDesc.MipLevels = 1;
        srcDesc.ArraySize = 1;
        srcDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        srcDesc.SampleDesc.Count = 1;
        srcDesc.Usage = D3D11_USAGE_DEFAULT;
        srcDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA initData{};
        initData.pSysMem = bgra.data;
        initData.SysMemPitch = static_cast<UINT>(bgra.step);
        if (FAILED(device5->CreateTexture2D(&srcDesc, &initData, &sourceGpuTex)))
            return false;

        D3D11_TEXTURE2D_DESC sharedDesc = srcDesc;
        sharedDesc.MiscFlags = D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
        for (uint32_t i = 0; i < DmlSharedSurface::kMaxSlots; ++i)
        {
            if (FAILED(device5->CreateTexture2D(&sharedDesc, nullptr, &slotTextures[i])))
                return false;
            ComPtr<IDXGIResource1> res1;
            if (FAILED(slotTextures[i].As(&res1)))
                return false;
            if (FAILED(res1->CreateSharedHandle(nullptr, GENERIC_ALL, nullptr, &sharedTexHandles[i])))
                return false;
        }
        return true;
    }

    DmlSharedSurface produceGpuFrame(const std::shared_ptr<TestD3d11SharedProducer>& selfOwner)
    {
        const uint32_t slot = nextSlot;
        nextSlot = (nextSlot + 1) % DmlSharedSurface::kMaxSlots;
        context4->CopyResource(slotTextures[slot].Get(), sourceGpuTex.Get());
        const uint64_t sig = ++fenceValue;
        require(SUCCEEDED(context4->Signal(fence.Get(), sig)), "ID3D11DeviceContext4::Signal failed");
        context4->Flush();

        DmlSharedSurface s;
        s.adapterLuid = adapterLuid;
        s.poolId = poolId;
        s.slotIndex = slot;
        s.slotCount = DmlSharedSurface::kMaxSlots;
        s.allSlotTextureHandles = sharedTexHandles;
        s.sharedFenceHandle = sharedFenceHandle;
        s.fenceValue = sig;
        s.width = width;
        s.height = height;
        s.poolLifetime = selfOwner;
        return s;
    }
};

void verifyAccuracy(
    const char* label,
    const std::vector<float>& actual,
    const std::vector<float>& expected,
    double maxMeanDiff = 1e-2,
    double maxAbsDiff = 5.0)
{
    require(actual.size() == expected.size(), std::string(label) + ": output size mismatch");
    double maxDiff = 0.0;
    double sumDiff = 0.0;
    for (size_t i = 0; i < actual.size(); ++i)
    {
        const double d = std::abs(static_cast<double>(actual[i]) - expected[i]);
        maxDiff = std::max(maxDiff, d);
        sumDiff += d;
    }
    const double meanDiff = sumDiff / static_cast<double>(actual.size());
    std::cout << "[" << label << "] elements=" << actual.size()
              << " maxDiff=" << maxDiff << " meanDiff=" << meanDiff << '\n';
    require(meanDiff < maxMeanDiff, std::string(label) + ": meanDiff exceeds tolerance");
    require(maxDiff < maxAbsDiff, std::string(label) + ": maxDiff exceeds tolerance");
}
} // namespace

int main(int argc, char** argv)
{
    std::string modelPath = findDefaultModelPath();
    std::string imagePath;
    int benchRuns = 0;
    int positional = 0;
    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--bench" && i + 1 < argc)
            benchRuns = std::max(0, std::atoi(argv[++i]));
        else if (positional++ == 0)
            modelPath = arg;
        else
            imagePath = arg;
    }

    if (!std::filesystem::exists(modelPath))
    {
        std::cout << "SKIP: model not found: " << modelPath << '\n';
        return 0;
    }

    DmlGpuContext context;
    std::string error;
    if (!context.initialize(0, &error))
    {
        std::cout << "SKIP: D3D12/DirectML unavailable: " << error << '\n';
        return 0;
    }

    cv::Mat image = imagePath.empty() ? cv::Mat() : cv::imread(imagePath, cv::IMREAD_COLOR);
    if (image.empty())
    {
        image.create(320, 320, CV_8UC3);
        cv::RNG rng(0x5A17);
        rng.fill(image, cv::RNG::UNIFORM, 0, 256);
    }

    Ort::Env env(ORT_LOGGING_LEVEL_ERROR, "dml_gpu_context_tests");
    const std::wstring wideModel = std::filesystem::path(modelPath).wstring();

    Ort::SessionOptions referenceOptions;
    referenceOptions.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
    referenceOptions.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
    referenceOptions.DisableMemPattern();
    Ort::ThrowOnError(OrtSessionOptionsAppendExecutionProvider_DML(referenceOptions, 0));
    Ort::Session referenceSession(env, wideModel.c_str(), referenceOptions);

    Ort::SessionOptions gpuOptions;
    gpuOptions.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
    gpuOptions.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
    gpuOptions.DisableMemPattern();
    require(context.appendExecutionProvider(gpuOptions, &error), "appendExecutionProvider: " + error);
    Ort::Session gpuSession(env, wideModel.c_str(), gpuOptions);

    Ort::AllocatorWithDefaultOptions allocator;
    const std::string inputName = referenceSession.GetInputNameAllocated(0, allocator).get();
    const std::string outputName = referenceSession.GetOutputNameAllocated(0, allocator).get();
    const auto inputInfo = referenceSession.GetInputTypeInfo(0).GetTensorTypeAndShapeInfo();
    const auto shape = inputInfo.GetShape();
    require(shape.size() == 4, "model input must be NCHW");
    require(inputInfo.GetElementType() == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT,
        "this check expects an FP32 model");
    const int h = shape[2] > 0 ? static_cast<int>(shape[2]) : 320;
    const int w = shape[3] > 0 ? static_cast<int>(shape[3]) : 320;

    const auto cpuMemory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    const auto cpuOutMem = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU);

    // 0. Reference CPU path
    auto cpuTensor = referenceTensor(image, w, h);
    const std::vector<int64_t> inputShape{ 1, 3, h, w };
    Ort::Value cpuInput = Ort::Value::CreateTensor<float>(
        cpuMemory, cpuTensor.data(), cpuTensor.size(), inputShape.data(), inputShape.size());
    const auto expected = runSession(referenceSession, cpuInput, inputName.c_str(), outputName.c_str());

    // 1. D3D12 Upload + HLSL Compute + IoBinding
    const size_t tensorBytes = cpuTensor.size() * sizeof(float);
    require(context.preprocessCpuBatch({ image }, w, h, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &error),
        "preprocessCpuBatch: " + error);
    Ort::Value gpuUploadInput = context.createBoundInputTensor(inputShape, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, tensorBytes);
    const auto actualUpload = runIoBinding(gpuSession, gpuUploadInput, inputName.c_str(), outputName.c_str(), cpuOutMem);
    verifyAccuracy("D3D12-Upload", actualUpload, expected);

    // 2. True D3D11->D3D12 Shared Handle + Shared Fence Zero-Copy + HLSL Compute + IoBinding (including resize check!)
    auto producer = std::make_shared<TestD3d11SharedProducer>();
    require(producer->init(image), "Failed to initialize D3D11.1 shared texture & fence producer");
    require(context.matchesAdapter(producer->adapterLuid), "D3D11 and D3D12 adapter LUID mismatch");

    for (uint32_t slotRun = 0; slotRun < DmlSharedSurface::kMaxSlots + 1; ++slotRun)
    {
        DmlSharedSurface surface = producer->produceGpuFrame(producer);
        require(context.preprocessSharedSurface(surface, w, h, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &error),
            "preprocessSharedSurface: " + error);
        Ort::Value gpuZeroCopyInput = context.createBoundInputTensor(inputShape, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, tensorBytes);
        const auto actualZeroCopy = runIoBinding(gpuSession, gpuZeroCopyInput, inputName.c_str(), outputName.c_str(), cpuOutMem);
        if (slotRun == 0)
            verifyAccuracy("D3D11->D3D12-ZeroCopy", actualZeroCopy, expected);
    }

    // 3. Non-320x320 resize check on D3D11->D3D12 Zero-Copy (640x640 -> 320x320 bilinear)
    cv::Mat resized640;
    cv::resize(image, resized640, cv::Size(640, 640), 0, 0, cv::INTER_LINEAR);
    auto producer640 = std::make_shared<TestD3d11SharedProducer>();
    require(producer640->init(resized640), "Failed to init 640x640 D3D11 shared producer");
    {
        auto cpu640 = referenceTensor(resized640, w, h);
        Ort::Value cpuIn640 = Ort::Value::CreateTensor<float>(
            cpuMemory, cpu640.data(), cpu640.size(), inputShape.data(), inputShape.size());
        const auto exp640 = runSession(referenceSession, cpuIn640, inputName.c_str(), outputName.c_str());

        DmlSharedSurface surf640 = producer640->produceGpuFrame(producer640);
        require(context.preprocessSharedSurface(surf640, w, h, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &error),
            "preprocessSharedSurface(640->320): " + error);
        Ort::Value gpuIn640 = context.createBoundInputTensor(inputShape, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, tensorBytes);
        const auto act640 = runIoBinding(gpuSession, gpuIn640, inputName.c_str(), outputName.c_str(), cpuOutMem);
        verifyAccuracy("D3D11->D3D12-ZeroCopy-Resize640to320", act640, exp640);
    }

    // 4. Native C++ Auto-FP16 ONNX Conversion + CSMainFp16 Zero-Copy HLSL + DirectML FP16 IoBinding
    bool usedFp16Cache = false;
    bool builtFp16Now = false;
    std::string fp16Msg;
    const std::string fp16Path = OnnxFp16Converter::getOrCreateFp16CacheFile(
        modelPath, &usedFp16Cache, &builtFp16Now, &fp16Msg);
    require(usedFp16Cache && fp16Path != modelPath && std::filesystem::exists(fp16Path),
        "OnnxFp16Converter failed: " + fp16Msg);

    // Second call must hit the stamp-verified cache without rebuilding
    bool usedCacheSecond = false;
    bool builtSecond = true;
    const std::string fp16PathSecond = OnnxFp16Converter::getOrCreateFp16CacheFile(
        modelPath, &usedCacheSecond, &builtSecond, nullptr);
    require(usedCacheSecond && !builtSecond && fp16PathSecond == fp16Path,
        "OnnxFp16Converter stamp cache check failed on second call");

    const std::wstring wideFp16Model = std::filesystem::path(fp16Path).wstring();
    Ort::Session gpuFp16Session(env, wideFp16Model.c_str(), gpuOptions);
    const auto fp16InInfo = gpuFp16Session.GetInputTypeInfo(0).GetTensorTypeAndShapeInfo();
    require(fp16InInfo.GetElementType() == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16,
        "Converted FP16 model input is not FLOAT16");

    const size_t fp16TensorBytes = cpuTensor.size() * sizeof(uint16_t);
    {
        DmlSharedSurface surfFp16 = producer->produceGpuFrame(producer);
        require(context.preprocessSharedSurface(surfFp16, w, h, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16, &error),
            "preprocessSharedSurface(FP16): " + error);
        Ort::Value gpuFp16Input = context.createBoundInputTensor(
            inputShape, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16, fp16TensorBytes);
        const auto actFp16 = runIoBinding(gpuFp16Session, gpuFp16Input, inputName.c_str(), outputName.c_str(), cpuOutMem);
        // Coordinates are in [0..320] px; FP16 mantissa ULP at 256..512 is 0.25 px
        verifyAccuracy("D3D11->D3D12-ZeroCopy-AutoFP16", actFp16, expected, 0.5, 10.0);
    }

    if (benchRuns > 0)
    {
        // Include realistic D3D11 staging download cost in the legacy baseline, since
        // without Zero-Copy DDA had to CopyResource + Map + memcpy from GPU to CPU first!
        ComPtr<ID3D11Texture2D> stagingTex;
        {
            D3D11_TEXTURE2D_DESC stDesc{};
            stDesc.Width = static_cast<UINT>(producer->width);
            stDesc.Height = static_cast<UINT>(producer->height);
            stDesc.MipLevels = 1;
            stDesc.ArraySize = 1;
            stDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            stDesc.SampleDesc.Count = 1;
            stDesc.Usage = D3D11_USAGE_STAGING;
            stDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            require(SUCCEEDED(producer->device5->CreateTexture2D(&stDesc, nullptr, &stagingTex)), "Create stagingTex");
        }

        auto simulateCpuDdaReadback = [&]() -> cv::Mat {
            producer->context4->CopyResource(stagingTex.Get(), producer->sourceGpuTex.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            require(SUCCEEDED(producer->context4->Map(stagingTex.Get(), 0, D3D11_MAP_READ, 0, &mapped)), "Map staging");
            cv::Mat cpuBgra(producer->height, producer->width, CV_8UC4);
            const size_t rowBytes = static_cast<size_t>(producer->width) * 4;
            for (int y = 0; y < producer->height; ++y)
                std::memcpy(cpuBgra.ptr<uint8_t>(y), static_cast<const uint8_t*>(mapped.pData) + y * mapped.RowPitch, rowBytes);
            producer->context4->Unmap(stagingTex.Get(), 0);
            cv::Mat bgr;
            cv::cvtColor(cpuBgra, bgr, cv::COLOR_BGRA2BGR);
            return bgr;
        };

        for (int i = 0; i < 15; ++i)
        {
            cv::Mat dl = simulateCpuDdaReadback();
            auto t = legacyCpuTensor(dl, w, h);
            Ort::Value in = Ort::Value::CreateTensor<float>(cpuMemory, t.data(), t.size(), inputShape.data(), inputShape.size());
            runSession(referenceSession, in, inputName.c_str(), outputName.c_str());

            DmlSharedSurface surf = producer->produceGpuFrame(producer);
            context.preprocessSharedSurface(surf, w, h, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, nullptr);
            Ort::Value g = context.createBoundInputTensor(inputShape, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, tensorBytes);
            runIoBinding(gpuSession, g, inputName.c_str(), outputName.c_str(), cpuOutMem);

            DmlSharedSurface surf16 = producer->produceGpuFrame(producer);
            context.preprocessSharedSurface(surf16, w, h, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16, nullptr);
            Ort::Value g16 = context.createBoundInputTensor(inputShape, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16, fp16TensorBytes);
            runIoBinding(gpuFp16Session, g16, inputName.c_str(), outputName.c_str(), cpuOutMem);
        }

        double legacyReadPre = 0.0, legacyInfer = 0.0;
        for (int i = 0; i < benchRuns; ++i)
        {
            auto t0 = Clock::now();
            cv::Mat dl = simulateCpuDdaReadback();
            auto t = legacyCpuTensor(dl, w, h);
            Ort::Value in = Ort::Value::CreateTensor<float>(cpuMemory, t.data(), t.size(), inputShape.data(), inputShape.size());
            auto t1 = Clock::now();
            runSession(referenceSession, in, inputName.c_str(), outputName.c_str());
            auto t2 = Clock::now();
            legacyReadPre += std::chrono::duration<double, std::milli>(t1 - t0).count();
            legacyInfer += std::chrono::duration<double, std::milli>(t2 - t1).count();
        }

        double zeroCopyCapturePre = 0.0, zeroCopyInfer = 0.0;
        for (int i = 0; i < benchRuns; ++i)
        {
            auto z0 = Clock::now();
            DmlSharedSurface surf = producer->produceGpuFrame(producer);
            context.preprocessSharedSurface(surf, w, h, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, nullptr);
            Ort::Value g = context.createBoundInputTensor(inputShape, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, tensorBytes);
            auto z1 = Clock::now();
            runIoBinding(gpuSession, g, inputName.c_str(), outputName.c_str(), cpuOutMem);
            auto z2 = Clock::now();
            zeroCopyCapturePre += std::chrono::duration<double, std::milli>(z1 - z0).count();
            zeroCopyInfer += std::chrono::duration<double, std::milli>(z2 - z1).count();
        }

        double fp16CapturePre = 0.0, fp16Infer = 0.0;
        for (int i = 0; i < benchRuns; ++i)
        {
            auto h0 = Clock::now();
            DmlSharedSurface surf16 = producer->produceGpuFrame(producer);
            context.preprocessSharedSurface(surf16, w, h, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16, nullptr);
            Ort::Value g16 = context.createBoundInputTensor(inputShape, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16, fp16TensorBytes);
            auto h1 = Clock::now();
            runIoBinding(gpuFp16Session, g16, inputName.c_str(), outputName.c_str(), cpuOutMem);
            auto h2 = Clock::now();
            fp16CapturePre += std::chrono::duration<double, std::milli>(h1 - h0).count();
            fp16Infer += std::chrono::duration<double, std::milli>(h2 - h1).count();
        }
        const double n = benchRuns;
        const double legTot = (legacyReadPre + legacyInfer) / n;
        const double zcTot = (zeroCopyCapturePre + zeroCopyInfer) / n;
        const double fp16Tot = (fp16CapturePre + fp16Infer) / n;
        std::cout << "BENCH_FULL_PIPELINE runs=" << benchRuns << " (GPU D3D11 Texture -> Inference Output)\n"
                  << "  Legacy (D3D11 Readback + CPU Preprocess + DML FP32): capture+pre=" << legacyReadPre / n
                  << " ms  infer=" << legacyInfer / n << " ms  total=" << legTot
                  << " ms (" << (1000.0 / legTot) << " FPS)\n"
                  << "  New-FP32 (D3D11->D3D12 Zero-Copy + HLSL + IoBinding FP32): capture+pre=" << zeroCopyCapturePre / n
                  << " ms  infer=" << zeroCopyInfer / n << " ms  total=" << zcTot
                  << " ms (" << (1000.0 / zcTot) << " FPS)\n"
                  << "  New-FP16 (D3D11->D3D12 Zero-Copy + HLSL + Auto-FP16): capture+pre=" << fp16CapturePre / n
                  << " ms  infer=" << fp16Infer / n << " ms  total=" << fp16Tot
                  << " ms (" << (1000.0 / fp16Tot) << " FPS)\n";
    }

    context.waitForGpuIdle();
    std::cout << "PASS\n";
    return 0;
}
