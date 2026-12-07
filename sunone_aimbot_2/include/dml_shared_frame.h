#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <opencv2/core.hpp>
#include <array>
#include <cstdint>
#include <functional>
#include <memory>

struct DmlSharedSurface
{
    static constexpr uint32_t kMaxSlots = 4;

    LUID adapterLuid{};
    uint64_t poolId = 0;
    uint32_t slotIndex = 0;
    uint32_t slotCount = 0;
    std::array<HANDLE, kMaxSlots> allSlotTextureHandles{};
    HANDLE sharedFenceHandle = nullptr;
    uint64_t fenceValue = 0;
    int width = 0;
    int height = 0;
    std::shared_ptr<const void> poolLifetime;
    std::function<cv::Mat()> downloadCpu;

    bool valid() const noexcept
    {
        return slotCount > 0 &&
               slotIndex < slotCount &&
               slotIndex < kMaxSlots &&
               allSlotTextureHandles[slotIndex] != nullptr &&
               sharedFenceHandle != nullptr &&
               width > 0 &&
               height > 0;
    }
};
