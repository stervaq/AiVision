#include "simd_utils.h"

#include <immintrin.h>

namespace SimdUtils
{

void convertFp16ToFp32Avx2(const uint16_t* src, float* dst, size_t count) noexcept
{
    size_t i = 0;
    for (; i + 8 <= count; i += 8)
    {
        const __m128i half8 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
        const __m256 float8 = _mm256_cvtph_ps(half8);
        _mm256_storeu_ps(dst + i, float8);
    }

    for (; i < count; ++i)
    {
        const __m128i half1 = _mm_cvtsi32_si128(static_cast<int>(src[i]));
        const __m128 float4 = _mm_cvtph_ps(half1);
        dst[i] = _mm_cvtss_f32(float4);
    }
}

void findMaxClassScoresBlockAvx2(
    const float* classBasePtr,
    int strideCols,
    int startCol,
    int blockLen,
    int numClasses,
    float* outMaxScores,
    int* outMaxClassIds) noexcept
{
    const float* row0 = classBasePtr + startCol;
    int k = 0;
    for (; k + 8 <= blockLen; k += 8)
    {
        const __m256 v = _mm256_loadu_ps(row0 + k);
        _mm256_storeu_ps(outMaxScores + k, v);
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(outMaxClassIds + k), _mm256_setzero_si256());
    }
    for (; k < blockLen; ++k)
    {
        outMaxScores[k] = row0[k];
        outMaxClassIds[k] = 0;
    }

    for (int c = 1; c < numClasses; ++c)
    {
        const float* row = classBasePtr + static_cast<size_t>(c) * static_cast<size_t>(strideCols) + startCol;
        const __m256i classVec = _mm256_set1_epi32(c);

        k = 0;
        for (; k + 8 <= blockLen; k += 8)
        {
            const __m256 curMax = _mm256_loadu_ps(outMaxScores + k);
            const __m256 cand = _mm256_loadu_ps(row + k);
            const __m256 mask = _mm256_cmp_ps(cand, curMax, _CMP_GT_OQ);
            if (_mm256_movemask_ps(mask) != 0)
            {
                const __m256 nextMax = _mm256_blendv_ps(curMax, cand, mask);
                _mm256_storeu_ps(outMaxScores + k, nextMax);

                const __m256i curIds = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(outMaxClassIds + k));
                const __m256i nextIds = _mm256_blendv_epi8(curIds, classVec, _mm256_castps_si256(mask));
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(outMaxClassIds + k), nextIds);
            }
        }

        for (; k < blockLen; ++k)
        {
            const float score = row[k];
            if (score > outMaxScores[k])
            {
                outMaxScores[k] = score;
                outMaxClassIds[k] = c;
            }
        }
    }
}

} // namespace SimdUtils
