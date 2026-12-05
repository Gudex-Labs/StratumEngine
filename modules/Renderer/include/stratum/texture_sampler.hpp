#pragma once
#include <stratum/renderer.h>
namespace stratum::render {
struct TextureSampler {uint32_t filter,addressU,addressV,anisotropy;};
inline bool valid_texture_sampler(const StratumTextureDesc& d) noexcept {
    if(d.linear_filter>1||d.repeat>1||d.mipmaps>1)return false;
    if(d.size==sizeof(StratumTextureDesc))return true;
    if(d.size!=sizeof(StratumTextureDescEx))return false;
    const auto& e=reinterpret_cast<const StratumTextureDescEx&>(d);
    return e.filter<=2&&e.address_u<=2&&e.address_v<=2&&(e.anisotropy==1||e.anisotropy==2||e.anisotropy==4||e.anisotropy==8||e.anisotropy==16);
}
inline TextureSampler texture_sampler(const StratumTextureDesc& d) noexcept {
    if(d.size==sizeof(StratumTextureDescEx)){const auto& e=reinterpret_cast<const StratumTextureDescEx&>(d);return {e.filter,e.address_u,e.address_v,e.anisotropy};}
    return {d.linear_filter?2u:0u,d.repeat,d.repeat,1};
}
}
