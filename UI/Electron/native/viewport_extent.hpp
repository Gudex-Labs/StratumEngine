#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace stratum::editor {
// Production HWND is GPU-only. Keep the old 518400-pixel budget solely in
// the offscreen readback test tool. Native target budget: at most UHD pixels,
// 4096 per dimension (~64 MiB color + depth at UHD with current formats).
inline constexpr std::uint32_t nativeMaxDimension=4096;
inline constexpr std::uint64_t nativeMaxPixels=3840ull*2160;
inline std::array<std::uint32_t,2> nativeExtent(std::uint32_t w,std::uint32_t h,double quality) noexcept {
    if(!w||!h||!(quality==.5||quality==.75||quality==1))return {};
    const double width=w*quality,height=h*quality;
    const auto factor=std::min({1.0,nativeMaxDimension/width,nativeMaxDimension/height,
        std::sqrt(static_cast<double>(nativeMaxPixels)/(width*height))});
    return {static_cast<std::uint32_t>(std::floor(width*factor)),
            static_cast<std::uint32_t>(std::floor(height*factor))};
}
}
