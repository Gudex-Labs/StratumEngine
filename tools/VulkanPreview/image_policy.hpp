#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>
namespace stratum::vkpreview {
inline float decodeSrgb(float x){return x<=.04045f?x/12.92f:std::pow((x+.055f)/1.055f,2.4f);}
inline float encodeSrgb(float x){return x<=.0031308f?12.92f*x:1.055f*std::pow(x,1.f/2.4f)-.055f;}
inline float shoulder(float x){return x<=.65f?x:.65f+.35f*(1.f-std::exp(-(x-.65f)/.35f));}
struct MipLevel{uint32_t side;size_t offset;};
struct MipChain{std::vector<uint8_t> pixels;std::vector<MipLevel> levels;};
inline MipChain mipChain(const std::vector<uint8_t>& base,uint32_t side,uint32_t layers){
    if(!side||side>4096||(side&(side-1))||!layers||layers>256||base.size()!=size_t(side)*side*layers*4)throw std::invalid_argument("Invalid mip source");
    MipChain out{base,{{side,0}}};
    while(side>1){const auto prev=out.levels.back();const uint32_t next=side/2;const size_t offset=out.pixels.size();out.pixels.resize(offset+size_t(next)*next*layers*4);
        for(uint32_t l=0;l<layers;++l)for(uint32_t y=0;y<next;++y)for(uint32_t x=0;x<next;++x)for(uint32_t c=0;c<4;++c){float sum=0;
            for(uint32_t dy=0;dy<2;++dy)for(uint32_t dx=0;dx<2;++dx){float v=out.pixels[prev.offset+((size_t(l)*side+y*2+dy)*side+x*2+dx)*4+c]/255.f;sum+=c==3?v:decodeSrgb(v);}
            float v=sum*.25f;if(c!=3)v=encodeSrgb(v);out.pixels[offset+((size_t(l)*next+y)*next+x)*4+c]=uint8_t(std::clamp(v,0.f,1.f)*255.f+.5f);
        }out.levels.push_back({next,offset});side=next;
    }return out;
}
}
