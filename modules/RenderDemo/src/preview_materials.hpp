#pragma once
#include <stratum/world.h>
#include <stratum/renderer.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
namespace stratum::demo {
inline constexpr uint32_t previewDimension=256;
inline uint32_t preview_hash(uint32_t x,uint32_t y,uint32_t seed) noexcept {
    uint32_t v=x*0x9e3779b9u^y*0x85ebca6bu^seed;v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;return v^(v>>16);
}
inline float preview_noise(float x,float y,uint32_t cells,uint32_t seed) noexcept {
    x*=cells;y*=cells;const auto ix=static_cast<uint32_t>(x),iy=static_cast<uint32_t>(y);
    float u=x-ix,v=y-iy;u=u*u*(3-2*u);v=v*v*(3-2*v);
    const auto h=[&](uint32_t a,uint32_t b){return float(preview_hash(a%cells,b%cells,seed)&65535u)/65535.f;};
    return std::lerp(std::lerp(h(ix,iy),h(ix+1,iy),u),std::lerp(h(ix,iy+1),h(ix+1,iy+1),u),v);
}
inline std::vector<uint8_t> preview_pixels(uint32_t kind){
    const uint32_t dim=previewDimension;std::vector<uint8_t> pixels(size_t(dim)*dim*4);
    for(uint32_t y=0;y<dim;++y)for(uint32_t x=0;x<dim;++x){
        const float u=float(x)/dim,v=float(y)/dim;
        const float broad=preview_noise(u,v,5,12)-.5f,mid=preview_noise(u,v,23,34)-.5f;
        const float grain=float(preview_hash(x,y,56)&255)/255.f-.5f;
        std::array<float,3> rgb{};float detail=broad*28+mid*18+grain*11;
        if(kind==STRATUM_PREVIEW_BRICK){
            const int row=int(y/16),px=int((x+(row%2)*16)%32),py=int(y%16);
            const bool mortar=px<2||py<2;const bool bevel=px==2||py==2||px==31||py==15;
            const float variation=float(preview_hash((x+(row%2)*16)%dim/32,row,99)&255)/255.f-.5f;
            rgb=mortar?std::array<float,3>{118,116,105}:std::array<float,3>{151,85,61};
            detail+=mortar?0:variation*28-(bevel?16:0);
        }else if(kind==STRATUM_PREVIEW_CONCRETE){
            rgb={145,145,137};detail+=broad*14;
            const auto edge=std::min(x,dim-x);if(edge<2||y<2)detail-=22;
            if((preview_hash(x,y,85)&255)<5)detail-=30;
        }else if(kind==STRATUM_PREVIEW_STEEL){
            rgb={104,122,120};detail+=grain*9;
            if(x%64<2||y%128<2)detail-=42;
            const int dx=int(x%64)-5,dy=int(y%128)-5;if(dx*dx+dy*dy<=4)detail+=39;
            const float rust=preview_noise(u,v,13,85);if(rust>.75f){rgb={134,85,53};detail+=mid*12;}
        }else if(kind==STRATUM_PREVIEW_ASPHALT){
            rgb={75,77,77};detail=grain*35+mid*15+broad*12;
            if((preview_hash(x,y,19)&63)==0)detail+=38;
        }else{ // Portal-like ceramic panels, original design, not copied game assets.
            rgb={192,194,188};detail=broad*11+grain*4;
            if(x%128<3||y%128<3){rgb={73,78,78};detail*=.3f;}
            else if(x%128<5||y%128<5||x%128>125||y%128>125)detail-=22;
        }
        const size_t i=(size_t(y)*dim+x)*4;
        for(int c=0;c<3;++c)pixels[i+c]=static_cast<uint8_t>(std::clamp(rgb[c]+detail,0.f,255.f));
        pixels[i+3]=255;
    }
    return pixels;
}
}
