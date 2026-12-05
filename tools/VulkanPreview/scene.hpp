#pragma once
#include "primitives.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <cmath>

namespace stratum::vkpreview {
using namespace stratum::math;
using stratum::demo::Geometry;
using stratum::demo::Vertex;
inline constexpr Vec3 eye{-620,-780,480}, target{0,0,75};

// Canonical GL-style clip space from Stratum -> Vulkan positive viewport height.
// NDC Y is inverted and depth changes from [-1,1] to [0,1].
inline Mat4 clipCorrection() {
    auto m=Mat4::Identity(); m(1,1)=-1; m(2,2)=.5f; m(2,3)=.5f; return m;
}
inline Mat4 camera(uint32_t w,uint32_t h) {
    if(!w||!h) throw std::invalid_argument("Zero camera extent");
    return clipCorrection()*TryPerspectiveRH_NO(55*Pi<float>/180,float(w)/float(h),5,5000).value()
        *TryLookAtRH(eye,target,Up).value();
}
inline void append(Geometry& dest,Geometry source,Vec3 center,Vec3 scale,Vec4 tint) {
    const auto base=static_cast<uint32_t>(dest.vertices.size());
    for(auto& v:source.vertices) {
        v.position={v.position.x*scale.x+center.x,v.position.y*scale.y+center.y,v.position.z*scale.z+center.z};
        v.normal=TryNormalize(Vec3{v.normal.x/scale.x,v.normal.y/scale.y,v.normal.z/scale.z}).value();
        v.color=tint; dest.vertices.push_back(v);
    }
    for(auto i:source.indices) dest.indices.push_back(base+i);
}
inline Geometry scene(bool depthProbe=false) {
    Geometry g;
    append(g,demo::plane(),{0,0,0},{1,1,1},{.25f,.27f,.28f,1});
    append(g,demo::cube(),{-135,0,85},{1.3f,1.3f,1.7f},{.55f,.34f,.20f,1});
    append(g,demo::sphere(),{105,15,65},{1.3f,1.3f,1.3f},{.30f,.48f,.57f,1});
    append(g,demo::cube(),{25,220,55},{4.0f,.22f,1.1f},{.65f,.68f,.65f,1});
    if(depthProbe) {
        // Near green quad, then far red quad. They overlap at image center.
        // The latter is submitted last; only real depth testing keeps green visible.
        const auto f=TryNormalize(target-eye).value();
        const auto r=TryNormalize(Cross(f,Up)).value(); const auto u=Cross(r,f);
        auto quad=[&](float d,Vec4 color) {
            Geometry q; demo::face(q,eye+f*d,r*(d*.11f),u*(d*.11f),-f);
            append(g,std::move(q),{}, {1,1,1},color);
        };
        quad(200,{.02f,.85f,.02f,1}); quad(300,{.85f,.02f,.02f,1});
    }
    return g;
}
inline bool greenCenter(const uint8_t* pixels,uint32_t width,uint32_t height,bool bgra) {
    if(!pixels||width<16||height<16) return false;
    unsigned green=0;
    for(int y=-4;y<=4;++y) for(int x=-4;x<=4;++x) {
        const auto* p=pixels+(size_t(int(height/2)+y)*width+size_t(int(width/2)+x))*4;
        if(p[1]>70&&p[1]>p[bgra?2:0]+35&&p[1]>p[bgra?0:2]+35) ++green;
    }
    return green>=75;
}
inline bool visibleScene(const uint8_t* pixels,uint32_t width,uint32_t height) {
    if(!pixels||width<16||height<16) return false;
    const auto total=size_t(width)*height;
    size_t changed=0;
    // Corner is clear sky; require substantial composed geometry elsewhere.
    for(size_t i=0;i<total;++i) {
        const auto* p=pixels+i*4;
        if(std::abs(int(p[0])-int(pixels[0]))+std::abs(int(p[1])-int(pixels[1]))+std::abs(int(p[2])-int(pixels[2]))>25) ++changed;
    }
    return changed>total/20&&changed<total*99/100;
}
}
