#pragma once
#include <stratum/materialx_graphics.h>
#include <cmath>
#include <cstddef>

namespace stratum::mxpass {
inline bool blended(uint32_t blend) noexcept {return blend==STRATUM_MX_TRANSLUCENT||blend==STRATUM_MX_ADDITIVE;}
inline bool valid(const StratumMxRenderState& r) noexcept {
    return r.blend<=STRATUM_MX_ADDITIVE&&r.two_sided<=1&&std::isfinite(r.cutoff)&&r.cutoff>=0&&r.cutoff<=1;
}
inline bool drawSize(uint32_t size) noexcept {
    return size==sizeof(StratumMxDraw)||size==offsetof(StratumMxDraw,render)||size==offsetof(StratumMxDraw,environment);
}
inline StratumMxRenderState render(const StratumMxDraw& p) noexcept {
    return p.base.size==sizeof(p)?p.render:StratumMxRenderState{};
}
}
