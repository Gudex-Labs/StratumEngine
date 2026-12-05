#pragma once
#include <stratum/texture_asset.h>
#include <algorithm>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace stratum::assets {
// Input: verified WIC 32bppBGRA, top row first. Output: engine opaque
// sRGB RGBA8, bottom row first. This is the only channel/row conversion.
inline void bgra_top_down_to_opaque_rgba_bottom_up(std::span<std::uint8_t> pixels) {
    if (pixels.size() != STRATUM_TEXTURE_BYTES)
        throw std::invalid_argument("Invalid BGRA texture buffer size");
    constexpr std::size_t stride = STRATUM_TEXTURE_SIDE * 4u;
    for (std::size_t y = 0; y < STRATUM_TEXTURE_SIDE / 2; ++y) {
        auto first = pixels.data() + y * stride;
        auto opposite = pixels.data() + (STRATUM_TEXTURE_SIDE - 1 - y) * stride;
        std::swap_ranges(first, first + stride, opposite);
    }
    for (std::size_t i = 0; i < pixels.size(); i += 4) {
        std::swap(pixels[i], pixels[i + 2]);
        pixels[i + 3] = 255;
    }
}
}
