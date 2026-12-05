#pragma once
#include <stratum/texture_asset.h>
#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>
namespace stratum::assets {
inline constexpr StratumTextureSettings default_texture_settings{1,STRATUM_FILTER_TRILINEAR,STRATUM_ADDRESS_REPEAT,STRATUM_ADDRESS_REPEAT,8192,0,1};
inline constexpr bool valid_settings(const StratumTextureSettings& s) noexcept {
    return s.mipmaps<=1&&s.filter<=2&&s.address_u<=2&&s.address_v<=2&&s.max_size>=1&&s.max_size<=8192&&
        (s.max_size&(s.max_size-1))==0&&s.flip_green<=1&&(s.anisotropy==1||s.anisotropy==2||s.anisotropy==4||s.anisotropy==8||s.anisotropy==16);
}
inline constexpr std::array<uint32_t,7> settings_words(const StratumTextureSettings& s) noexcept {
    return {s.mipmaps,s.filter,s.address_u,s.address_v,s.max_size,s.flip_green,s.anisotropy};
}
inline constexpr std::pair<uint32_t,uint32_t> limited_extent(uint32_t w,uint32_t h,uint32_t cap) noexcept {
    const auto largest=std::max(w,h);
    if(!largest||!cap||largest<=cap)return {w,h};
    return {std::max(1u,uint32_t((uint64_t(w)*cap+largest/2)/largest)),std::max(1u,uint32_t((uint64_t(h)*cap+largest/2)/largest))};
}
inline constexpr uint32_t mip_count(uint32_t w,uint32_t h,bool mips) noexcept {
    uint32_t levels=1;if(mips)while(w>1||h>1){w=std::max(1u,w/2);h=std::max(1u,h/2);++levels;}return levels;
}
inline constexpr uint64_t texture_storage(uint32_t w,uint32_t h,uint32_t pixelSize,bool mips) noexcept {
    uint64_t bytes=0;for(uint32_t i=0,n=mip_count(w,h,mips);i<n;++i){bytes+=uint64_t(w)*h*pixelSize;w=std::max(1u,w/2);h=std::max(1u,h/2);}return bytes;
}
}
