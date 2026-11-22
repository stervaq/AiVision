#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <iostream>
#include <cstring>
#include <algorithm>

#include "embedded_model.h"
#include "../resource.h"

namespace EmbeddedModel {

static uint64_t Fnv1a64(const char* str)
{
    uint64_t h = 0xCBF29CE484222325ULL;
    while (*str)
    {
        h = (h ^ static_cast<uint8_t>(*str++)) * 0x100000001B3ULL;
    }
    return h;
}

static void DecryptInPlace(uint8_t* data, size_t size, uint64_t seed)
{
    uint64_t state = seed;
    size_t i = 0;
    while (i < size)
    {
        state += 0x9E3779B97F4A7C15ULL;
        uint64_t z = state;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        uint64_t k = z ^ (z >> 31);

        uint8_t kBytes[8];
        std::memcpy(kBytes, &k, 8);

        size_t chunk = (std::min)(static_cast<size_t>(8), size - i);
        for (size_t j = 0; j < chunk; ++j)
        {
            data[i + j] ^= kBytes[j];
        }
        i += chunk;
    }
}

std::vector<uint8_t> LoadModelFromMemory()
{
    HMODULE hMod = GetModuleHandleW(nullptr);
    HRSRC hRes = FindResourceW(hMod, MAKEINTRESOURCEW(IDR_EMBEDDED_MODEL), RT_RCDATA);
    if (!hRes)
    {
        std::cerr << "[EmbeddedModel] Resource IDR_EMBEDDED_MODEL not found in executable." << std::endl;
        return {};
    }

    HGLOBAL hGlobal = LoadResource(hMod, hRes);
    if (!hGlobal)
    {
        std::cerr << "[EmbeddedModel] Failed to load resource." << std::endl;
        return {};
    }

    DWORD resSize = SizeofResource(hMod, hRes);
    const void* resData = LockResource(hGlobal);
    if (!resData || resSize == 0)
    {
        std::cerr << "[EmbeddedModel] Resource is empty." << std::endl;
        return {};
    }

    std::vector<uint8_t> buffer(resSize);
    std::memcpy(buffer.data(), resData, resSize);

    uint64_t seed = Fnv1a64("AiVision-Secret-2026-Deadlock-KeyAuth-B0UgaF0owF");
    DecryptInPlace(buffer.data(), buffer.size(), seed);

    return buffer;
}

void SecureWipe(std::vector<uint8_t>& buffer)
{
    if (!buffer.empty())
    {
        SecureZeroMemory(buffer.data(), buffer.size());
        buffer.clear();
        buffer.shrink_to_fit();
    }
}

} // namespace EmbeddedModel
