#pragma once

#if !defined(USE_CUDA) && defined(AIMBOT_HAS_DIRECTML_EX)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include <dml_provider_factory.h>
#include <onnxruntime_cxx_api.h>
#include <opencv2/opencv.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "dml_shared_frame.h"

class DmlGpuContext
{
public:
    static constexpr size_t kMaxBatchSize = 8;

    DmlGpuContext();
    ~DmlGpuContext();

    DmlGpuContext(const DmlGpuContext&) = delete;
    DmlGpuContext& operator=(const DmlGpuContext&) = delete;

    bool initialize(int deviceId, std::string* error = nullptr);
    bool isReady() const noexcept { return ready_; }
    LUID adapterLuid() const noexcept { return adapterLuid_; }
    bool matchesAdapter(LUID other) const noexcept
    {
        return ready_ && adapterLuid_.HighPart == other.HighPart && adapterLuid_.LowPart == other.LowPart;
    }

    bool appendExecutionProvider(Ort::SessionOptions& options, std::string* error = nullptr);

    // True zero-copy GPU path: D3D11 shared surface -> D3D12 Compute Shader -> DirectML tensor buffer.
    bool preprocessSharedSurface(
        const DmlSharedSurface& surface,
        int targetW,
        int targetH,
        ONNXTensorElementDataType elemType,
        std::string* error = nullptr);

    // GPU-accelerated path for CPU cv::Mat frames: Upload BGRA -> D3D12 Compute Shader -> DirectML tensor buffer.
    bool preprocessCpuBatch(
        const std::vector<cv::Mat>& frames,
        int targetW,
        int targetH,
        ONNXTensorElementDataType elemType,
        std::string* error = nullptr);

    Ort::Value createBoundInputTensor(
        const std::vector<int64_t>& shape,
        ONNXTensorElementDataType elemType,
        size_t requiredByteSize);

    void releaseTensorAllocation();
    void waitForGpuIdle();
    uint64_t tensorGeneration() const noexcept { return tensorGeneration_; }

private:
    bool createComputePipelines(std::string* error);
    bool ensureTensorBuffer(size_t requiredBytes, std::string* error);
    bool ensureUploadResources(size_t batchCount, int srcW, int srcH, std::string* error);
    bool ensureSharedPoolOpened(const DmlSharedSurface& surface, std::string* error);
    void updateSharedDescriptors();
    void updateUploadDescriptors();
    bool waitForPreviousSubmit(std::string* error);

    int deviceId_ = 0;
    bool ready_ = false;
    LUID adapterLuid_{};

    const OrtDmlApi* dmlApi_ = nullptr;
    Ort::MemoryInfo dmlMemoryInfo_{ nullptr };

    Microsoft::WRL::ComPtr<ID3D12Device> d3d12Device_;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> cmdQueue_;
    Microsoft::WRL::ComPtr<IDMLDevice> dmlDevice_;

    Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoFp32_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoFp16_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoFp16Pairs2D_;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> srvUavHeap_;
    UINT descriptorSize_ = 0;

    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> cmdAllocator_;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> cmdList_;
    Microsoft::WRL::ComPtr<ID3D12Fence> internalFence_;
    HANDLE fenceEvent_ = nullptr;
    uint64_t lastSubmittedFence_ = 0;

    // Persistent output NCHW tensor buffer in D3D12 DEFAULT heap + DirectML allocation wrapper
    Microsoft::WRL::ComPtr<ID3D12Resource> inputTensorBuffer_;
    void* dmlTensorAlloc_ = nullptr;
    size_t tensorBufferBytes_ = 0;
    uint64_t tensorGeneration_ = 0;

    // Cached opened handles from DuplicationAPIScreenCapture's D3D11 shared pool
    uint64_t cachedPoolId_ = 0;
    uint32_t cachedSlotCount_ = 0;
    int cachedPoolW_ = 0;
    int cachedPoolH_ = 0;
    HANDLE cachedSharedFenceHandle_ = nullptr;
    std::array<HANDLE, DmlSharedSurface::kMaxSlots> cachedSlotHandles_{};
    std::shared_ptr<const void> cachedPoolLifetime_;
    std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, DmlSharedSurface::kMaxSlots> sharedSlotTextures_{};
    Microsoft::WRL::ComPtr<ID3D12Fence> sharedCaptureFence_;

    // Upload heap + intermediate BGRA DEFAULT textures for cv::Mat CPU frames
    Microsoft::WRL::ComPtr<ID3D12Resource> uploadBuffer_;
    size_t uploadBufferBytes_ = 0;
    int uploadTexW_ = 0;
    int uploadTexH_ = 0;
    size_t uploadTexCount_ = 0;
    std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, kMaxBatchSize> uploadDefaultTextures_{};
    cv::Mat cpuBgraScratch_;
};

#endif // !defined(USE_CUDA) && defined(AIMBOT_HAS_DIRECTML_EX)
