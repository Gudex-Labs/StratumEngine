#pragma once
#include <stratum/materialx_graphics.h>
#include <stratum/math/math.hpp>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

// A small built-in, linear HDR studio environment. It is generated once per
// renderer instance, independent of material assets. MaterialX performs all
// BRDF evaluation and filtered importance sampling. The diffuse image is the
// exact cosine-normalized convolution of this degree-2 lighting function.
namespace stratum::mxenv {
inline constexpr uint32_t width=64,height=32,mips=7,samples=8;
inline constexpr float intensity=0.6f;
inline constexpr float pi=3.14159265358979323846f;
inline constexpr StratumMxEnvironment defaults{intensity,0,samples,mips,0};
inline constexpr std::string_view radiance="u_envRadiance", irradiance="u_envIrradiance";
inline constexpr std::string_view radianceId="@stratum/studio-radiance", irradianceId="@stratum/studio-irradiance";
inline constexpr std::string_view resource(std::string_view name) noexcept {
    return name==radiance?radianceId:name==irradiance?irradianceId:std::string_view{};
}
inline bool valid(const StratumMxEnvironment& e) noexcept {
    return std::isfinite(e.intensity)&&e.intensity>=0&&e.intensity<=4&&
           std::isfinite(e.yaw_degrees)&&std::abs(e.yaw_degrees)<=180&&
           (e.samples==8||e.samples==16||e.samples==32)&&e.radiance_mips>=1&&e.radiance_mips<=11&&e.latlong<=1;
}
inline auto matrix(const StratumMxEnvironment& e) noexcept {
    using namespace stratum::math;
    const auto yaw=RotationZ(-e.yaw_degrees*pi/180.f);
    return FromLinear(e.latlong?RotationX(-pi/2.f)*yaw:yaw);
}
// Inputs are positive finite normal half values in [0.1, 4]; rounded binary16.
inline uint16_t half(float f) noexcept {
    int e{};const float mantissa=std::frexp(f,&e)*2.f;
    return static_cast<uint16_t>(((e+14)*1024)+std::lround((mantissa-1.f)*1024.f));
}
inline std::array<float,3> evaluate(float x,float y,float z,bool diffuse) noexcept {
    // Z-up sky and broad colored studio lobes; values are scene-linear.
    const float d1=.6f*x+.8f*z, d2=-.8f*x+.6f*y;
    const auto q=[=](float d){return diffuse?(1.f+d*d)*.25f:d*d;};
    const float sky=(diffuse?2.f/3.f:1.f)*z;
    return {.28f+.16f*sky+2.2f*q(d1)+.12f*q(d2),
            .30f+.18f*sky+1.65f*q(d1)+.45f*q(d2),
            .34f+.24f*sky+1.10f*q(d1)+1.55f*q(d2)};
}
inline std::vector<uint16_t> pixels(bool diffuse){
    std::vector<uint16_t> data;data.reserve(width*height*4);
    for(uint32_t row=0;row<height;++row){
        const float lat=pi*(.5f-(float(row)+.5f)/height),c=std::cos(lat),y=std::sin(lat);
        for(uint32_t col=0;col<width;++col){
            const float lon=2.f*pi*((float(col)+.5f)/width-.5f);
            const auto rgb=evaluate(c*std::sin(lon),y,-c*std::cos(lon),diffuse);
            for(auto f:rgb)data.push_back(half(f));data.push_back(0x3c00);
        }
    }return data;
}
}
