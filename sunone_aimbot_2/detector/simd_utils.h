#pragma once

#include <cstddef>
#include <cstdint>

#ifdef _MSC_VER
#include <intrin.h>
#endif

namespace SimdUtils
{

inline bool detectAvx2F16c() noexcept
{
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_AMD64))
    int cpuInfo[4]{};
    __cpuid(cpuInfo, 0);
    if (cpuInfo[0] < 7)
        return false;

    __cpuid(cpuInfo, 1);
    const bool hasOsXsave = (cpuInfo[2] & (1 << 27)) != 0;
    const bool hasAvx = (cpuInfo[2] & (1 << 28)) != 0;
    const bool hasF16c = (cpuInfo[2] & (1 << 29)) != 0;
    if (!hasOsXsave || !hasAvx || !hasF16c)
        return false;

    const unsigned long long xcr0 = _xgetbv(0);
    if ((xcr0 & 0x6ull) != 0x6ull)
        return false;

    int extInfo[4]{};
    __cpuidex(extInfo, 7, 0);
    const bool hasAvx2 = (extInfo[1] & (1 << 5)) != 0;
    return hasAvx2;
#else
    return false;
#endif
}

inline bool hasAvx2F16c() noexcept
{
    static const bool supported = detectAvx2F16c();
    return supported;
}

// Implemented in simd_utils_avx2.cpp (compiled with /arch:AVX2 on MSVC).
// Callers must guard with hasAvx2F16c().
void convertFp16ToFp32Avx2(const uint16_t* src, float* dst, size_t count) noexcept;

void findMaxClassScoresBlockAvx2(
    const float* classBasePtr,
    int strideCols,
    int startCol,
    int blockLen,
    int numClasses,
    float* outMaxScores,
    int* outMaxClassIds) noexcept;

} // namespace SimdUtils
