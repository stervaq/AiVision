#include "dml_gpu_context.h"

#if !defined(USE_CUDA) && defined(AIMBOT_HAS_DIRECTML_EX)

#include <d3dcompiler.h>
#include <cstring>
#include <sstream>

namespace
{
std::string formatHr(const char* step, HRESULT hr)
{
    std::ostringstream oss;
    oss << step << " failed (hr=0x" << std::hex << static_cast<uint32_t>(hr) << ")";
    return oss.str();
}

constexpr const char* kPreprocessHlsl = R"hlsl(
cbuffer PreprocessParams : register(b0)
{
    uint srcW;
    uint srcH;
    uint dstW;
    uint dstH;
    uint batchIndex;
};

Texture2D<float4> srcTex : register(t0);
RWByteAddressBuffer dstTensor : register(u0);
SamplerState linearSampler : register(s0);

float4 loadOrSamplePixel(uint x, uint y)
{
    if (srcW == dstW && srcH == dstH)
    {
        return srcTex.Load(int3(int(x), int(y), 0));
    }
    float2 uv = float2((float(x) + 0.5f) / float(dstW), (float(y) + 0.5f) / float(dstH));
    return srcTex.SampleLevel(linearSampler, uv, 0.0f);
}

[numthreads(16, 16, 1)]
void CSMainFp32(uint3 dtid : SV_DispatchThreadID)
{
    uint x = dtid.x;
    uint y = dtid.y;
    if (x >= dstW || y >= dstH)
        return;

    float4 c = loadOrSamplePixel(x, y);
    uint hw = dstW * dstH;
    uint baseElem = batchIndex * (3u * hw);
    uint pix = y * dstW + x;

    dstTensor.Store((baseElem + 0u * hw + pix) * 4u, asuint(c.x));
    dstTensor.Store((baseElem + 1u * hw + pix) * 4u, asuint(c.y));
    dstTensor.Store((baseElem + 2u * hw + pix) * 4u, asuint(c.z));
}

float sampleChannelAt(uint elemIdx, uint hw)
{
    uint plane = elemIdx / hw;
    uint rem = elemIdx - plane * hw;
    uint y = rem / dstW;
    uint x = rem - y * dstW;
    float4 c = loadOrSamplePixel(x, y);
    return (plane == 0u) ? c.x : ((plane == 1u) ? c.y : c.z);
}

[numthreads(256, 1, 1)]
void CSMainFp16(uint3 dtid : SV_DispatchThreadID)
{
    uint hw = dstW * dstH;
    uint frameElems = 3u * hw;
    uint e0 = dtid.x * 2u;
    if (e0 >= frameElems)
        return;

    float v0 = sampleChannelAt(e0, hw);
    float v1 = (e0 + 1u < frameElems) ? sampleChannelAt(e0 + 1u, hw) : 0.0f;
    uint packed = (f32tof16(v0) & 0xFFFFu) | ((f32tof16(v1) & 0xFFFFu) << 16);
    uint byteOffset = (batchIndex * frameElems + e0) * 2u;
    dstTensor.Store(byteOffset, packed);
}

[numthreads(16, 16, 1)]
void CSMainFp16Pairs2D(uint3 dtid : SV_DispatchThreadID)
{
    uint x0 = dtid.x * 2u;
    uint y = dtid.y;
    if (x0 >= dstW || y >= dstH)
        return;

    float4 c0 = loadOrSamplePixel(x0, y);
    float4 c1 = loadOrSamplePixel(x0 + 1u, y);

    uint hw = dstW * dstH;
    uint baseElem = batchIndex * (3u * hw);
    uint pix = y * dstW + x0;

    uint rPacked = (f32tof16(c0.x) & 0xFFFFu) | ((f32tof16(c1.x) & 0xFFFFu) << 16);
    uint gPacked = (f32tof16(c0.y) & 0xFFFFu) | ((f32tof16(c1.y) & 0xFFFFu) << 16);
    uint bPacked = (f32tof16(c0.z) & 0xFFFFu) | ((f32tof16(c1.z) & 0xFFFFu) << 16);

    dstTensor.Store((baseElem + 0u * hw + pix) * 2u, rPacked);
    dstTensor.Store((baseElem + 1u * hw + pix) * 2u, gPacked);
    dstTensor.Store((baseElem + 2u * hw + pix) * 2u, bPacked);
}
)hlsl";

size_t alignUp(size_t value, size_t alignment) noexcept
{
    return (value + alignment - 1) & ~(alignment - 1);
}
} // namespace

DmlGpuContext::DmlGpuContext() = default;

DmlGpuContext::~DmlGpuContext()
{
    waitForGpuIdle();
    releaseTensorAllocation();
    if (fenceEvent_)
    {
        CloseHandle(fenceEvent_);
        fenceEvent_ = nullptr;
    }
}

bool DmlGpuContext::initialize(int deviceId, std::string* error)
{
    if (deviceId < 0)
    {
        if (error) *error = "Invalid DirectML device_id.";
        return false;
    }
    deviceId_ = deviceId;

    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
    if (FAILED(hr))
    {
        if (error) *error = formatHr("CreateDXGIFactory1", hr);
        return false;
    }

    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    hr = factory->EnumAdapters1(static_cast<UINT>(deviceId), &adapter);
    if (FAILED(hr) || !adapter)
    {
        if (error) *error = formatHr("EnumAdapters1", hr);
        return false;
    }

    DXGI_ADAPTER_DESC1 desc{};
    hr = adapter->GetDesc1(&desc);
    if (FAILED(hr))
    {
        if (error) *error = formatHr("IDXGIAdapter1::GetDesc1", hr);
        return false;
    }
    adapterLuid_ = desc.AdapterLuid;

    hr = D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&d3d12Device_));
    if (FAILED(hr))
    {
        if (error) *error = formatHr("D3D12CreateDevice", hr);
        return false;
    }

    D3D12_COMMAND_QUEUE_DESC qDesc{};
    qDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    qDesc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
    qDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
    hr = d3d12Device_->CreateCommandQueue(&qDesc, IID_PPV_ARGS(&cmdQueue_));
    if (FAILED(hr))
    {
        if (error) *error = formatHr("CreateCommandQueue", hr);
        return false;
    }

    hr = DMLCreateDevice(d3d12Device_.Get(), DML_CREATE_DEVICE_FLAG_NONE, IID_PPV_ARGS(&dmlDevice_));
    if (FAILED(hr))
    {
        if (error) *error = formatHr("DMLCreateDevice", hr);
        return false;
    }

    const OrtApi& ortApi = Ort::GetApi();
    OrtStatus* ortStatus = ortApi.GetExecutionProviderApi(
        "DML", ORT_API_VERSION, reinterpret_cast<const void**>(&dmlApi_));
    if (ortStatus != nullptr || !dmlApi_)
    {
        if (ortStatus)
        {
            if (error) *error = std::string("GetExecutionProviderApi(DML): ") + ortApi.GetErrorMessage(ortStatus);
            ortApi.ReleaseStatus(ortStatus);
        }
        else if (error)
        {
            *error = "GetExecutionProviderApi(DML) returned null.";
        }
        return false;
    }

    dmlMemoryInfo_ = Ort::MemoryInfo("DML", OrtDeviceAllocator, deviceId_, OrtMemTypeDefault);

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.NumDescriptors = static_cast<UINT>((DmlSharedSurface::kMaxSlots + kMaxBatchSize) * 2);
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    hr = d3d12Device_->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&srvUavHeap_));
    if (FAILED(hr))
    {
        if (error) *error = formatHr("CreateDescriptorHeap", hr);
        return false;
    }
    descriptorSize_ = d3d12Device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    hr = d3d12Device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&cmdAllocator_));
    if (FAILED(hr))
    {
        if (error) *error = formatHr("CreateCommandAllocator", hr);
        return false;
    }

    hr = d3d12Device_->CreateCommandList(
        0, D3D12_COMMAND_LIST_TYPE_DIRECT, cmdAllocator_.Get(), nullptr, IID_PPV_ARGS(&cmdList_));
    if (FAILED(hr))
    {
        if (error) *error = formatHr("CreateCommandList", hr);
        return false;
    }
    cmdList_->Close();

    hr = d3d12Device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&internalFence_));
    if (FAILED(hr))
    {
        if (error) *error = formatHr("CreateFence", hr);
        return false;
    }

    fenceEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!fenceEvent_)
    {
        if (error) *error = "CreateEventW failed.";
        return false;
    }

    if (!createComputePipelines(error))
        return false;

    ready_ = true;
    return true;
}

bool DmlGpuContext::createComputePipelines(std::string* error)
{
    D3D12_DESCRIPTOR_RANGE ranges[2]{};
    ranges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    ranges[0].NumDescriptors = 1;
    ranges[0].BaseShaderRegister = 0;
    ranges[0].RegisterSpace = 0;
    ranges[0].OffsetInDescriptorsFromTableStart = 0;

    ranges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
    ranges[1].NumDescriptors = 1;
    ranges[1].BaseShaderRegister = 0;
    ranges[1].RegisterSpace = 0;
    ranges[1].OffsetInDescriptorsFromTableStart = 1;

    D3D12_ROOT_PARAMETER rootParams[2]{};
    rootParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    rootParams[0].Constants.ShaderRegister = 0;
    rootParams[0].Constants.RegisterSpace = 0;
    rootParams[0].Constants.Num32BitValues = 5;
    rootParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    rootParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rootParams[1].DescriptorTable.NumDescriptorRanges = 2;
    rootParams[1].DescriptorTable.pDescriptorRanges = ranges;
    rootParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    sampler.ShaderRegister = 0;
    sampler.RegisterSpace = 0;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    D3D12_ROOT_SIGNATURE_DESC rsDesc{};
    rsDesc.NumParameters = 2;
    rsDesc.pParameters = rootParams;
    rsDesc.NumStaticSamplers = 1;
    rsDesc.pStaticSamplers = &sampler;
    rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;

    Microsoft::WRL::ComPtr<ID3DBlob> sigBlob;
    Microsoft::WRL::ComPtr<ID3DBlob> errBlob;
    HRESULT hr = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errBlob);
    if (FAILED(hr))
    {
        if (error)
        {
            std::string msg = errBlob ? std::string(static_cast<const char*>(errBlob->GetBufferPointer()), errBlob->GetBufferSize()) : "";
            *error = formatHr("D3D12SerializeRootSignature", hr) + " " + msg;
        }
        return false;
    }

    hr = d3d12Device_->CreateRootSignature(
        0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(&rootSignature_));
    if (FAILED(hr))
    {
        if (error) *error = formatHr("CreateRootSignature", hr);
        return false;
    }

    auto compileCs = [&](const char* entryPoint, Microsoft::WRL::ComPtr<ID3D12PipelineState>& outPso) -> bool {
        Microsoft::WRL::ComPtr<ID3DBlob> csBlob;
        Microsoft::WRL::ComPtr<ID3DBlob> csErr;
        HRESULT cHr = D3DCompile(
            kPreprocessHlsl,
            std::strlen(kPreprocessHlsl),
            "dml_preprocess.hlsl",
            nullptr,
            nullptr,
            entryPoint,
            "cs_5_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3,
            0,
            &csBlob,
            &csErr);
        if (FAILED(cHr))
        {
            if (error)
            {
                std::string msg = csErr ? std::string(static_cast<const char*>(csErr->GetBufferPointer()), csErr->GetBufferSize()) : "";
                *error = formatHr(entryPoint, cHr) + " " + msg;
            }
            return false;
        }

        D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc{};
        psoDesc.pRootSignature = rootSignature_.Get();
        psoDesc.CS = { csBlob->GetBufferPointer(), csBlob->GetBufferSize() };
        cHr = d3d12Device_->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&outPso));
        if (FAILED(cHr))
        {
            if (error) *error = formatHr("CreateComputePipelineState", cHr);
            return false;
        }
        return true;
    };

    return compileCs("CSMainFp32", psoFp32_)
        && compileCs("CSMainFp16", psoFp16_)
        && compileCs("CSMainFp16Pairs2D", psoFp16Pairs2D_);
}

bool DmlGpuContext::appendExecutionProvider(Ort::SessionOptions& options, std::string* error)
{
    if (!ready_ || !dmlApi_ || !dmlDevice_ || !cmdQueue_)
    {
        if (error) *error = "DmlGpuContext is not initialized.";
        return false;
    }

    OrtStatus* st = dmlApi_->SessionOptionsAppendExecutionProvider_DML1(
        options, dmlDevice_.Get(), cmdQueue_.Get());
    if (st != nullptr)
    {
        if (error) *error = std::string("SessionOptionsAppendExecutionProvider_DML1: ") + Ort::GetApi().GetErrorMessage(st);
        Ort::GetApi().ReleaseStatus(st);
        return false;
    }
    return true;
}

void DmlGpuContext::releaseTensorAllocation()
{
    if (dmlTensorAlloc_ && dmlApi_)
    {
        OrtStatus* st = dmlApi_->FreeGPUAllocation(dmlTensorAlloc_);
        if (st) Ort::GetApi().ReleaseStatus(st);
        dmlTensorAlloc_ = nullptr;
    }
    inputTensorBuffer_.Reset();
    tensorBufferBytes_ = 0;
}

void DmlGpuContext::waitForGpuIdle()
{
    if (!cmdQueue_ || !internalFence_ || !fenceEvent_)
        return;

    const uint64_t val = ++lastSubmittedFence_;
    if (SUCCEEDED(cmdQueue_->Signal(internalFence_.Get(), val)))
    {
        if (internalFence_->GetCompletedValue() < val)
        {
            if (SUCCEEDED(internalFence_->SetEventOnCompletion(val, fenceEvent_)))
                WaitForSingleObject(fenceEvent_, 2000);
        }
    }
}

bool DmlGpuContext::waitForPreviousSubmit(std::string* error)
{
    if (lastSubmittedFence_ == 0)
        return true;
    if (internalFence_->GetCompletedValue() >= lastSubmittedFence_)
        return true;
    HRESULT hr = internalFence_->SetEventOnCompletion(lastSubmittedFence_, fenceEvent_);
    if (FAILED(hr))
    {
        if (error) *error = formatHr("SetEventOnCompletion", hr);
        return false;
    }
    WaitForSingleObject(fenceEvent_, 2000);
    return true;
}

bool DmlGpuContext::ensureTensorBuffer(size_t requiredBytes, std::string* error)
{
    const size_t alignedBytes = alignUp(std::max<size_t>(256, requiredBytes), 256);
    if (inputTensorBuffer_ && dmlTensorAlloc_ && tensorBufferBytes_ >= alignedBytes)
        return true;

    waitForGpuIdle();
    releaseTensorAllocation();

    D3D12_HEAP_PROPERTIES heapProps{};
    heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

    D3D12_RESOURCE_DESC bufDesc{};
    bufDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    bufDesc.Width = alignedBytes;
    bufDesc.Height = 1;
    bufDesc.DepthOrArraySize = 1;
    bufDesc.MipLevels = 1;
    bufDesc.Format = DXGI_FORMAT_UNKNOWN;
    bufDesc.SampleDesc.Count = 1;
    bufDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    bufDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

    HRESULT hr = d3d12Device_->CreateCommittedResource(
        &heapProps,
        D3D12_HEAP_FLAG_NONE,
        &bufDesc,
        D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
        nullptr,
        IID_PPV_ARGS(&inputTensorBuffer_));
    if (FAILED(hr))
    {
        if (error) *error = formatHr("CreateCommittedResource(inputTensorBuffer)", hr);
        return false;
    }

    OrtStatus* st = dmlApi_->CreateGPUAllocationFromD3DResource(inputTensorBuffer_.Get(), &dmlTensorAlloc_);
    if (st != nullptr || !dmlTensorAlloc_)
    {
        if (st)
        {
            if (error) *error = std::string("CreateGPUAllocationFromD3DResource: ") + Ort::GetApi().GetErrorMessage(st);
            Ort::GetApi().ReleaseStatus(st);
        }
        inputTensorBuffer_.Reset();
        return false;
    }

    tensorBufferBytes_ = alignedBytes;
    ++tensorGeneration_;
    updateSharedDescriptors();
    updateUploadDescriptors();
    return true;
}

void DmlGpuContext::updateSharedDescriptors()
{
    if (!d3d12Device_ || !srvUavHeap_ || !inputTensorBuffer_)
        return;

    D3D12_CPU_DESCRIPTOR_HANDLE cpuStart = srvUavHeap_->GetCPUDescriptorHandleForHeapStart();
    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.Texture2D.MipLevels = 1;

    D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc{};
    uavDesc.Format = DXGI_FORMAT_R32_TYPELESS;
    uavDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
    uavDesc.Buffer.FirstElement = 0;
    uavDesc.Buffer.NumElements = static_cast<UINT>(tensorBufferBytes_ / 4);
    uavDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;

    for (uint32_t i = 0; i < cachedSlotCount_ && i < DmlSharedSurface::kMaxSlots; ++i)
    {
        if (!sharedSlotTextures_[i])
            continue;
        D3D12_CPU_DESCRIPTOR_HANDLE srvCpu = cpuStart;
        srvCpu.ptr += static_cast<SIZE_T>(i * 2) * descriptorSize_;
        d3d12Device_->CreateShaderResourceView(sharedSlotTextures_[i].Get(), &srvDesc, srvCpu);

        D3D12_CPU_DESCRIPTOR_HANDLE uavCpu = srvCpu;
        uavCpu.ptr += descriptorSize_;
        d3d12Device_->CreateUnorderedAccessView(inputTensorBuffer_.Get(), nullptr, &uavDesc, uavCpu);
    }
}

void DmlGpuContext::updateUploadDescriptors()
{
    if (!d3d12Device_ || !srvUavHeap_ || !inputTensorBuffer_)
        return;

    D3D12_CPU_DESCRIPTOR_HANDLE cpuStart = srvUavHeap_->GetCPUDescriptorHandleForHeapStart();
    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.Texture2D.MipLevels = 1;

    D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc{};
    uavDesc.Format = DXGI_FORMAT_R32_TYPELESS;
    uavDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
    uavDesc.Buffer.FirstElement = 0;
    uavDesc.Buffer.NumElements = static_cast<UINT>(tensorBufferBytes_ / 4);
    uavDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;

    for (size_t b = 0; b < uploadTexCount_ && b < kMaxBatchSize; ++b)
    {
        if (!uploadDefaultTextures_[b])
            continue;
        const size_t slot = DmlSharedSurface::kMaxSlots + b;
        D3D12_CPU_DESCRIPTOR_HANDLE srvCpu = cpuStart;
        srvCpu.ptr += (slot * 2) * descriptorSize_;
        d3d12Device_->CreateShaderResourceView(uploadDefaultTextures_[b].Get(), &srvDesc, srvCpu);

        D3D12_CPU_DESCRIPTOR_HANDLE uavCpu = srvCpu;
        uavCpu.ptr += descriptorSize_;
        d3d12Device_->CreateUnorderedAccessView(inputTensorBuffer_.Get(), nullptr, &uavDesc, uavCpu);
    }
}

bool DmlGpuContext::ensureSharedPoolOpened(const DmlSharedSurface& surface, std::string* error)
{
    if (cachedPoolId_ == surface.poolId &&
        cachedSlotCount_ == surface.slotCount &&
        cachedPoolW_ == surface.width &&
        cachedPoolH_ == surface.height &&
        cachedSharedFenceHandle_ == surface.sharedFenceHandle &&
        cachedSlotHandles_ == surface.allSlotTextureHandles &&
        sharedCaptureFence_ &&
        sharedSlotTextures_[surface.slotIndex])
    {
        return true;
    }

    waitForGpuIdle();
    for (auto& tex : sharedSlotTextures_) tex.Reset();
    sharedCaptureFence_.Reset();
    cachedPoolId_ = 0;
    cachedSlotCount_ = 0;
    cachedPoolW_ = 0;
    cachedPoolH_ = 0;
    cachedSharedFenceHandle_ = nullptr;
    cachedSlotHandles_.fill(nullptr);
    cachedPoolLifetime_.reset();

    HRESULT hr = d3d12Device_->OpenSharedHandle(surface.sharedFenceHandle, IID_PPV_ARGS(&sharedCaptureFence_));
    if (FAILED(hr))
    {
        if (error) *error = formatHr("OpenSharedHandle(Fence)", hr);
        return false;
    }

    for (uint32_t i = 0; i < surface.slotCount && i < DmlSharedSurface::kMaxSlots; ++i)
    {
        if (!surface.allSlotTextureHandles[i])
        {
            if (error) *error = "Null shared texture handle in DmlSharedSurface.";
            return false;
        }
        hr = d3d12Device_->OpenSharedHandle(surface.allSlotTextureHandles[i], IID_PPV_ARGS(&sharedSlotTextures_[i]));
        if (FAILED(hr))
        {
            if (error) *error = formatHr("OpenSharedHandle(Texture)", hr);
            return false;
        }
    }

    cachedPoolId_ = surface.poolId;
    cachedSlotCount_ = surface.slotCount;
    cachedPoolW_ = surface.width;
    cachedPoolH_ = surface.height;
    cachedSharedFenceHandle_ = surface.sharedFenceHandle;
    cachedSlotHandles_ = surface.allSlotTextureHandles;
    cachedPoolLifetime_ = surface.poolLifetime;
    updateSharedDescriptors();
    return true;
}

bool DmlGpuContext::ensureUploadResources(size_t batchCount, int srcW, int srcH, std::string* error)
{
    const size_t rowPitch = alignUp(static_cast<size_t>(srcW) * 4, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
    const size_t sliceBytes = alignUp(rowPitch * static_cast<size_t>(srcH), D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
    const size_t totalUploadBytes = sliceBytes * batchCount;

    if (uploadBuffer_ && uploadBufferBytes_ >= totalUploadBytes &&
        uploadTexW_ == srcW && uploadTexH_ == srcH && uploadTexCount_ >= batchCount)
    {
        return true;
    }

    waitForGpuIdle();

    if (!uploadBuffer_ || uploadBufferBytes_ < totalUploadBytes)
    {
        uploadBuffer_.Reset();
        D3D12_HEAP_PROPERTIES uploadHeap{};
        uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;

        D3D12_RESOURCE_DESC bufDesc{};
        bufDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        bufDesc.Width = totalUploadBytes;
        bufDesc.Height = 1;
        bufDesc.DepthOrArraySize = 1;
        bufDesc.MipLevels = 1;
        bufDesc.Format = DXGI_FORMAT_UNKNOWN;
        bufDesc.SampleDesc.Count = 1;
        bufDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        HRESULT hr = d3d12Device_->CreateCommittedResource(
            &uploadHeap,
            D3D12_HEAP_FLAG_NONE,
            &bufDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(&uploadBuffer_));
        if (FAILED(hr))
        {
            if (error) *error = formatHr("CreateCommittedResource(uploadBuffer)", hr);
            return false;
        }
        uploadBufferBytes_ = totalUploadBytes;
    }

    if (uploadTexW_ != srcW || uploadTexH_ != srcH || uploadTexCount_ < batchCount)
    {
        for (auto& t : uploadDefaultTextures_) t.Reset();
        D3D12_HEAP_PROPERTIES defaultHeap{};
        defaultHeap.Type = D3D12_HEAP_TYPE_DEFAULT;

        D3D12_RESOURCE_DESC texDesc{};
        texDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        texDesc.Width = static_cast<UINT64>(srcW);
        texDesc.Height = static_cast<UINT>(srcH);
        texDesc.DepthOrArraySize = 1;
        texDesc.MipLevels = 1;
        texDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        texDesc.SampleDesc.Count = 1;
        texDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

        for (size_t i = 0; i < batchCount; ++i)
        {
            HRESULT hr = d3d12Device_->CreateCommittedResource(
                &defaultHeap,
                D3D12_HEAP_FLAG_NONE,
                &texDesc,
                D3D12_RESOURCE_STATE_COPY_DEST,
                nullptr,
                IID_PPV_ARGS(&uploadDefaultTextures_[i]));
            if (FAILED(hr))
            {
                if (error) *error = formatHr("CreateCommittedResource(uploadDefaultTexture)", hr);
                return false;
            }
        }
        uploadTexW_ = srcW;
        uploadTexH_ = srcH;
        uploadTexCount_ = batchCount;
        updateUploadDescriptors();
    }

    return true;
}

bool DmlGpuContext::preprocessSharedSurface(
    const DmlSharedSurface& surface,
    int targetW,
    int targetH,
    ONNXTensorElementDataType elemType,
    std::string* error)
{
    if (!ready_ || !surface.valid() || !matchesAdapter(surface.adapterLuid))
        return false;
    if (targetW <= 0 || targetH <= 0)
        return false;

    const bool fp16 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16);
    if (!fp16 && elemType != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT)
        return false;
    if (fp16 && ((static_cast<size_t>(targetW) * static_cast<size_t>(targetH)) % 2 != 0))
        return false;

    const size_t elemBytes = fp16 ? 2 : 4;
    const size_t tensorBytes = static_cast<size_t>(3) * static_cast<size_t>(targetW) * static_cast<size_t>(targetH) * elemBytes;
    if (!ensureTensorBuffer(tensorBytes, error))
        return false;
    if (!ensureSharedPoolOpened(surface, error))
        return false;
    if (!waitForPreviousSubmit(error))
        return false;

    HRESULT hr = cmdQueue_->Wait(sharedCaptureFence_.Get(), surface.fenceValue);
    if (FAILED(hr))
    {
        if (error) *error = formatHr("ID3D12CommandQueue::Wait(sharedCaptureFence)", hr);
        return false;
    }

    hr = cmdAllocator_->Reset();
    if (FAILED(hr))
    {
        if (error) *error = formatHr("ID3D12CommandAllocator::Reset", hr);
        return false;
    }
    const bool useFp16Pairs2D = fp16 && ((targetW & 1) == 0) && psoFp16Pairs2D_;
    ID3D12PipelineState* pso = fp16 ? (useFp16Pairs2D ? psoFp16Pairs2D_.Get() : psoFp16_.Get()) : psoFp32_.Get();
    hr = cmdList_->Reset(cmdAllocator_.Get(), pso);
    if (FAILED(hr))
    {
        if (error) *error = formatHr("ID3D12GraphicsCommandList::Reset", hr);
        return false;
    }

    ID3D12Resource* srcTex = sharedSlotTextures_[surface.slotIndex].Get();

    D3D12_RESOURCE_BARRIER preBarrier{};
    preBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    preBarrier.Transition.pResource = srcTex;
    preBarrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    preBarrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
    preBarrier.Transition.StateAfter = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    cmdList_->ResourceBarrier(1, &preBarrier);

    ID3D12DescriptorHeap* heaps[] = { srvUavHeap_.Get() };
    cmdList_->SetDescriptorHeaps(1, heaps);
    cmdList_->SetComputeRootSignature(rootSignature_.Get());

    const uint32_t constants[5] = {
        static_cast<uint32_t>(surface.width),
        static_cast<uint32_t>(surface.height),
        static_cast<uint32_t>(targetW),
        static_cast<uint32_t>(targetH),
        0u
    };
    D3D12_GPU_DESCRIPTOR_HANDLE tableGpu = srvUavHeap_->GetGPUDescriptorHandleForHeapStart();
    tableGpu.ptr += static_cast<UINT64>(surface.slotIndex * 2) * descriptorSize_;
    cmdList_->SetComputeRoot32BitConstants(0, 5, constants, 0);
    cmdList_->SetComputeRootDescriptorTable(1, tableGpu);

    if (useFp16Pairs2D)
    {
        const uint32_t halfW = static_cast<uint32_t>(targetW / 2);
        cmdList_->Dispatch(
            static_cast<UINT>((halfW + 15u) / 16u),
            static_cast<UINT>((static_cast<uint32_t>(targetH) + 15u) / 16u),
            1);
    }
    else if (fp16)
    {
        const uint32_t pairs = static_cast<uint32_t>((3u * static_cast<uint32_t>(targetW) * static_cast<uint32_t>(targetH) + 1u) / 2u);
        cmdList_->Dispatch((pairs + 255u) / 256u, 1, 1);
    }
    else
    {
        cmdList_->Dispatch(
            static_cast<UINT>((targetW + 15) / 16),
            static_cast<UINT>((targetH + 15) / 16),
            1);
    }

    D3D12_RESOURCE_BARRIER postBarriers[2]{};
    postBarriers[0].Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    postBarriers[0].UAV.pResource = inputTensorBuffer_.Get();

    postBarriers[1].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    postBarriers[1].Transition.pResource = srcTex;
    postBarriers[1].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    postBarriers[1].Transition.StateBefore = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    postBarriers[1].Transition.StateAfter = D3D12_RESOURCE_STATE_COMMON;
    cmdList_->ResourceBarrier(2, postBarriers);

    hr = cmdList_->Close();
    if (FAILED(hr))
    {
        if (error) *error = formatHr("ID3D12GraphicsCommandList::Close", hr);
        return false;
    }

    ID3D12CommandList* lists[] = { cmdList_.Get() };
    cmdQueue_->ExecuteCommandLists(1, lists);
    cmdQueue_->Signal(internalFence_.Get(), ++lastSubmittedFence_);
    return true;
}

bool DmlGpuContext::preprocessCpuBatch(
    const std::vector<cv::Mat>& frames,
    int targetW,
    int targetH,
    ONNXTensorElementDataType elemType,
    std::string* error)
{
    if (!ready_ || frames.empty() || frames.size() > kMaxBatchSize)
        return false;
    if (targetW <= 0 || targetH <= 0)
        return false;

    const int srcW = frames.front().cols;
    const int srcH = frames.front().rows;
    if (srcW <= 0 || srcH <= 0)
        return false;
    for (const auto& f : frames)
    {
        if (f.empty() || f.cols != srcW || f.rows != srcH)
            return false;
        if (f.type() != CV_8UC4 && f.type() != CV_8UC3 && f.type() != CV_8UC1)
            return false;
    }

    const bool fp16 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16);
    if (!fp16 && elemType != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT)
        return false;
    if (fp16 && ((static_cast<size_t>(targetW) * static_cast<size_t>(targetH)) % 2 != 0))
        return false;

    const size_t batchSize = frames.size();
    const size_t elemBytes = fp16 ? 2 : 4;
    const size_t tensorBytes = batchSize * static_cast<size_t>(3) * static_cast<size_t>(targetW) * static_cast<size_t>(targetH) * elemBytes;
    if (!ensureTensorBuffer(tensorBytes, error))
        return false;
    if (!ensureUploadResources(batchSize, srcW, srcH, error))
        return false;
    if (!waitForPreviousSubmit(error))
        return false;

    const size_t rowPitch = alignUp(static_cast<size_t>(srcW) * 4, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
    const size_t sliceBytes = alignUp(rowPitch * static_cast<size_t>(srcH), D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);

    uint8_t* mapped = nullptr;
    D3D12_RANGE readRange{ 0, 0 };
    HRESULT hr = uploadBuffer_->Map(0, &readRange, reinterpret_cast<void**>(&mapped));
    if (FAILED(hr) || !mapped)
    {
        if (error) *error = formatHr("uploadBuffer_->Map", hr);
        return false;
    }

    for (size_t b = 0; b < batchSize; ++b)
    {
        const cv::Mat* bgraPtr = &frames[b];
        if (frames[b].type() == CV_8UC3)
        {
            cv::cvtColor(frames[b], cpuBgraScratch_, cv::COLOR_BGR2BGRA);
            bgraPtr = &cpuBgraScratch_;
        }
        else if (frames[b].type() == CV_8UC1)
        {
            cv::cvtColor(frames[b], cpuBgraScratch_, cv::COLOR_GRAY2BGRA);
            bgraPtr = &cpuBgraScratch_;
        }

        uint8_t* dstSlice = mapped + b * sliceBytes;
        const size_t rowBytes = static_cast<size_t>(srcW) * 4;
        for (int y = 0; y < srcH; ++y)
        {
            std::memcpy(dstSlice + static_cast<size_t>(y) * rowPitch, bgraPtr->ptr<uint8_t>(y), rowBytes);
        }
    }
    uploadBuffer_->Unmap(0, nullptr);

    hr = cmdAllocator_->Reset();
    if (FAILED(hr))
    {
        if (error) *error = formatHr("ID3D12CommandAllocator::Reset", hr);
        return false;
    }
    const bool useFp16Pairs2D = fp16 && ((targetW & 1) == 0) && psoFp16Pairs2D_;
    ID3D12PipelineState* pso = fp16 ? (useFp16Pairs2D ? psoFp16Pairs2D_.Get() : psoFp16_.Get()) : psoFp32_.Get();
    hr = cmdList_->Reset(cmdAllocator_.Get(), pso);
    if (FAILED(hr))
    {
        if (error) *error = formatHr("ID3D12GraphicsCommandList::Reset", hr);
        return false;
    }

    ID3D12DescriptorHeap* heaps[] = { srvUavHeap_.Get() };
    cmdList_->SetDescriptorHeaps(1, heaps);
    cmdList_->SetComputeRootSignature(rootSignature_.Get());

    D3D12_GPU_DESCRIPTOR_HANDLE gpuStart = srvUavHeap_->GetGPUDescriptorHandleForHeapStart();

    for (size_t b = 0; b < batchSize; ++b)
    {
        ID3D12Resource* dstTex = uploadDefaultTextures_[b].Get();

        D3D12_TEXTURE_COPY_LOCATION dstLoc{};
        dstLoc.pResource = dstTex;
        dstLoc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dstLoc.SubresourceIndex = 0;

        D3D12_TEXTURE_COPY_LOCATION srcLoc{};
        srcLoc.pResource = uploadBuffer_.Get();
        srcLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        srcLoc.PlacedFootprint.Offset = b * sliceBytes;
        srcLoc.PlacedFootprint.Footprint.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        srcLoc.PlacedFootprint.Footprint.Width = static_cast<UINT>(srcW);
        srcLoc.PlacedFootprint.Footprint.Height = static_cast<UINT>(srcH);
        srcLoc.PlacedFootprint.Footprint.Depth = 1;
        srcLoc.PlacedFootprint.Footprint.RowPitch = static_cast<UINT>(rowPitch);

        cmdList_->CopyTextureRegion(&dstLoc, 0, 0, 0, &srcLoc, nullptr);

        D3D12_RESOURCE_BARRIER toSrv{};
        toSrv.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        toSrv.Transition.pResource = dstTex;
        toSrv.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        toSrv.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        toSrv.Transition.StateAfter = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        cmdList_->ResourceBarrier(1, &toSrv);

        D3D12_GPU_DESCRIPTOR_HANDLE tableGpu = gpuStart;
        tableGpu.ptr += static_cast<UINT64>((DmlSharedSurface::kMaxSlots + b) * 2) * descriptorSize_;

        const uint32_t constants[5] = {
            static_cast<uint32_t>(srcW),
            static_cast<uint32_t>(srcH),
            static_cast<uint32_t>(targetW),
            static_cast<uint32_t>(targetH),
            static_cast<uint32_t>(b)
        };
        cmdList_->SetComputeRoot32BitConstants(0, 5, constants, 0);
        cmdList_->SetComputeRootDescriptorTable(1, tableGpu);

        if (useFp16Pairs2D)
        {
            const uint32_t halfW = static_cast<uint32_t>(targetW / 2);
            cmdList_->Dispatch(
                static_cast<UINT>((halfW + 15u) / 16u),
                static_cast<UINT>((static_cast<uint32_t>(targetH) + 15u) / 16u),
                1);
        }
        else if (fp16)
        {
            const uint32_t pairs = static_cast<uint32_t>((3u * static_cast<uint32_t>(targetW) * static_cast<uint32_t>(targetH) + 1u) / 2u);
            cmdList_->Dispatch((pairs + 255u) / 256u, 1, 1);
        }
        else
        {
            cmdList_->Dispatch(
                static_cast<UINT>((targetW + 15) / 16),
                static_cast<UINT>((targetH + 15) / 16),
                1);
        }

        D3D12_RESOURCE_BARRIER toCopyDest{};
        toCopyDest.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        toCopyDest.Transition.pResource = dstTex;
        toCopyDest.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        toCopyDest.Transition.StateBefore = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        toCopyDest.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
        cmdList_->ResourceBarrier(1, &toCopyDest);
    }

    D3D12_RESOURCE_BARRIER uavBarrier{};
    uavBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    uavBarrier.UAV.pResource = inputTensorBuffer_.Get();
    cmdList_->ResourceBarrier(1, &uavBarrier);

    hr = cmdList_->Close();
    if (FAILED(hr))
    {
        if (error) *error = formatHr("ID3D12GraphicsCommandList::Close", hr);
        return false;
    }

    ID3D12CommandList* lists[] = { cmdList_.Get() };
    cmdQueue_->ExecuteCommandLists(1, lists);
    cmdQueue_->Signal(internalFence_.Get(), ++lastSubmittedFence_);
    return true;
}

Ort::Value DmlGpuContext::createBoundInputTensor(
    const std::vector<int64_t>& shape,
    ONNXTensorElementDataType elemType,
    size_t requiredByteSize)
{
    return Ort::Value::CreateTensor(
        dmlMemoryInfo_,
        dmlTensorAlloc_,
        requiredByteSize,
        shape.data(),
        shape.size(),
        elemType);
}

#endif // !defined(USE_CUDA) && defined(AIMBOT_HAS_DIRECTML_EX)
