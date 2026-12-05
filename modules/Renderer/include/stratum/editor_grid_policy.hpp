#pragma once
#include <stratum/editor_grid.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
namespace stratum::grid {
static_assert(sizeof(StratumEditorGridDesc)==16);
static_assert(offsetof(StratumEditorGridDisplayDesc,base)==0);
static_assert(sizeof(StratumEditorGridDisplayDesc)==20);
inline float renderScale(uint32_t w,uint32_t h,uint32_t displayW,uint32_t displayH) noexcept {
    if(!w||!h||!displayW||!displayH)return 1.f;
    return std::clamp(std::min(float(w)/float(displayW),float(h)/float(displayH)),.001f,1.f);
}
inline bool valid(const StratumEditorGridDesc* d) noexcept {
    if(!d||(d->size!=sizeof(*d)&&d->size!=sizeof(StratumEditorGridDisplayDesc))||d->plane>2||d->orthographic>1||
       !std::isfinite(d->base_step)||d->base_step<1||d->base_step>5000)return false;
    if(d->size==sizeof(StratumEditorGridDisplayDesc)) {
        const float s=reinterpret_cast<const StratumEditorGridDisplayDesc*>(d)->render_scale;
        return std::isfinite(s)&&s>=.001f&&s<=1.f;
    }
    return true;
}
inline float scale(const StratumEditorGridDesc& d) noexcept {
    return d.size==sizeof(StratumEditorGridDisplayDesc)?reinterpret_cast<const StratumEditorGridDisplayDesc*>(&d)->render_scale:1.f;
}
// CPU reference for the shader's continuous, world-anchored hierarchy.
struct Lod {float fine,coarse,blend;};
inline Lod lod(float step,float displayFootprint) noexcept {
    const float ratio=std::max(1.f,displayFootprint*24.f/step);
    const float decade=std::pow(10.f,std::floor(std::log10(ratio)));
    const float q=ratio/decade;
    const float lo=q<2.f?1.f:q<5.f?2.f:5.f,hi=q<2.f?2.f:q<5.f?5.f:10.f;
    const float t=std::clamp(std::log(q/lo)/std::log(hi/lo),0.f,1.f);
    return {std::max(1.f,step*decade*lo),std::max(1.f,step*decade*hi),t*t*(3.f-2.f*t)};
}
inline float coverage(float distance,float width) noexcept {
    return std::clamp(std::min(distance+.5f,width*.5f)-std::max(distance-.5f,-width*.5f),0.f,1.f);
}
}
