#pragma once
#include <algorithm>
#include <bit>
#include <cstdint>

namespace stratum::vkpreview {
inline uint32_t mipLevels(uint32_t width,uint32_t height) noexcept {
    return std::bit_width(std::max(width,height));
}
inline uint32_t mipSide(uint32_t side,uint32_t level) noexcept {
    return level<32?std::max(1u,side>>level):1u;
}
}
