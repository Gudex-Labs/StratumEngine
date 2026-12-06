#pragma once
#include <stratum/materialx_environment.hpp>
#include <stratum/texture_asset.h>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace stratum::demo {
struct HdriMaps {
    uint32_t width{},height{};
    std::vector<uint16_t> radiance,irradiance;
};

// Read the project texture's linear RGB. Discard invalid light values and alpha.
inline float hdrChannel(const uint8_t* source) noexcept {
    uint16_t bits;
    std::memcpy(&bits,source,sizeof(bits));
    const int exponent=(bits>>10)&31;
    if((bits&0x8000)||exponent==31)return 0;
    const int mantissa=bits&1023;
    return exponent?std::ldexp(float(mantissa+1024),exponent-25):std::ldexp(float(mantissa),-24);
}

inline uint16_t hdrHalf(float value) noexcept {
    value=std::clamp(value,0.f,65504.f);
    if(value<0x1p-14f)return static_cast<uint16_t>(std::lround(std::ldexp(value,24)));
    return mxenv::half(value);
}

inline std::array<float,9> hdriBasis(uint32_t x,uint32_t y,uint32_t w,uint32_t h,float areaLatitude) noexcept {
    const float lon=2*mxenv::pi*((float(x)+.5f)/w-.5f);
    const float latitude=mxenv::pi*(.5f-(float(y)+.5f)/h);
    const float vx=areaLatitude*std::sin(lon),vy=std::sin(latitude),vz=-areaLatitude*std::cos(lon);
    return {.2820948f,.4886025f*vy,.4886025f*vz,.4886025f*vx,
        1.0925484f*vx*vy,1.0925484f*vy*vz,.3153916f*(3*vz*vz-1),
        1.0925484f*vx*vz,.5462742f*(vx*vx-vy*vy)};
}

inline HdriMaps bakeHdri(const StratumTextureImage& image) {
    if(image.format!=STRATUM_TEXTURE_LINEAR_RGBA16F||!image.pixels||
        !image.height||image.width>8192||image.width!=2ull*image.height||
        image.byte_count!=8ull*image.width*image.height)
        throw std::invalid_argument("HDRI requires a linear 2:1 latitude-longitude HDR texture");
    HdriMaps result;
    // Integrate on at least a 64×32 grid so even a tiny, flat panorama stays uniform.
    result.width=std::clamp(image.width,mxenv::width,1024u);
    result.height=result.width/2;
    result.radiance.resize(size_t(result.width)*result.height*4);
    std::array<std::array<double,3>,9> sh{};
    double totalArea=0;
    for(uint32_t y=0;y<result.height;++y){
        const auto y0=y*image.height/result.height;
        const auto y1=std::max(y0+1,(y+1)*image.height/result.height);
        const double area=std::cos(mxenv::pi*(.5-(double(y)+.5)/result.height));
        for(uint32_t x=0;x<result.width;++x){
            const auto x0=x*image.width/result.width;
            const auto x1=std::max(x0+1,(x+1)*image.width/result.width);
            std::array<double,3> rgb{};
            // Texture assets store the bottom row first. MaterialX projects +Y to v=0.
            for(auto srcY=y0;srcY<y1;++srcY){
                const auto* row=image.pixels+size_t(image.height-1-srcY)*image.width*8;
                for(auto srcX=x0;srcX<x1;++srcX)
                    for(size_t c=0;c<3;++c)rgb[c]+=hdrChannel(row+size_t(srcX)*8+c*2);
            }
            const auto basis=hdriBasis(x,y,result.width,result.height,static_cast<float>(area));
            const auto at=(size_t(y)*result.width+x)*4;
            for(size_t c=0;c<3;++c){
                rgb[c]/=double((x1-x0)*(y1-y0));
                result.radiance[at+c]=hdrHalf(static_cast<float>(rgb[c]));
                for(size_t i=0;i<basis.size();++i)sh[i][c]+=rgb[c]*basis[i]*area;
            }
            result.radiance[at+3]=0x3c00;
            totalArea+=area;
        }
    }
    // Cosine-normalized diffuse convolution in the first three SH bands.
    for(size_t i=0;i<sh.size();++i){
        const double band=i==0?1.0:i<4?2.0/3.0:1.0/4.0;
        for(auto& c:sh[i])c*=band*4*mxenv::pi/totalArea;
    }
    result.irradiance.reserve(mxenv::width*mxenv::height*4);
    for(uint32_t y=0;y<mxenv::height;++y){
        const auto latitude=mxenv::pi*(.5f-(float(y)+.5f)/mxenv::height);
        for(uint32_t x=0;x<mxenv::width;++x){
            const auto basis=hdriBasis(x,y,mxenv::width,mxenv::height,std::cos(latitude));
            for(size_t c=0;c<3;++c){
                double light=0;
                for(size_t i=0;i<basis.size();++i)light+=basis[i]*sh[i][c];
                result.irradiance.push_back(hdrHalf(static_cast<float>(light)));
            }
            result.irradiance.push_back(0x3c00);
        }
    }
    return result;
}
}
