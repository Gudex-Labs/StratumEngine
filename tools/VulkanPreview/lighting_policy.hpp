#pragma once
#include "scene.hpp"
#include <array>
namespace stratum::vkpreview {
// std140 layout: matrices and vec4s only. Vulkan clip depth is [0,1].
struct alignas(16) LightingUniform {
    Mat4 vp, inverseVp;
    std::array<Mat4,3> lightVp;
    std::array<Vec4,3> params;
    Vec4 eyeShadow, forwardSky, sunGrid, gridOptions, gridDisplay;
};
static_assert(sizeof(LightingUniform)==448 && offsetof(LightingUniform,gridDisplay)==432);
static_assert(offsetof(LightingUniform,lightVp)==128 && offsetof(LightingUniform,params)==320 && offsetof(LightingUniform,eyeShadow)==368 && offsetof(LightingUniform,sunGrid)==400 && offsetof(LightingUniform,gridOptions)==416);
inline Vec3 unproject(const Mat4& inv,float x,float y,float z){
    auto p=inv*Vec4{x,y,z,1};if(std::abs(p.w)<1e-9f)throw std::invalid_argument("Invalid frustum");return {p.x/p.w,p.y/p.w,p.z/p.w};
}
inline LightingUniform lightingUniform(Mat4 vp,Vec3 cameraEye,Vec3 light,unsigned size,bool sky,bool grid,unsigned plane=0,bool ortho=false){
    LightingUniform out{};out.vp=vp;if(!TryInverse(vp,out.inverseVp))throw std::invalid_argument("Singular camera VP");
    auto sun=TryNormalize(light).value();auto forward=TryNormalize(unproject(out.inverseVp,0,0,1)-cameraEye).value();
    out.eyeShadow={cameraEye.x,cameraEye.y,cameraEye.z,size?1.f:0.f};out.forwardSky={forward.x,forward.y,forward.z,sky?1.f:0.f};out.sunGrid={sun.x,sun.y,sun.z,grid?1.f:0.f};out.gridOptions={float(plane),ortho?1.f:0.f,1.f,0};out.gridDisplay={1,0,0,0};
    std::array<Vec3,4> nearC{},farC{};for(int i=0;i<4;++i){float x=(i&1)?1.f:-1.f,y=(i&2)?1.f:-1.f;nearC[i]=unproject(out.inverseVp,x,y,0);farC[i]=unproject(out.inverseVp,x,y,1);}
    const float n=Dot(nearC[0]-cameraEye,forward),f=Dot(farC[0]-cameraEye,forward);
    if(!IsFinite(n)||!IsFinite(f)||f<=n)throw std::invalid_argument("Invalid cascade depth");
    const auto right=TryNormalize(Cross(-sun,std::abs(sun.z)>.98f?Vec3{0,1,0}:Up)).value();const auto up=Cross(right,-sun);
    constexpr std::array<float,4> splits{0,.12f,.36f,1};
    for(unsigned c=0;c<3;++c){const float start=splits[c],end=splits[c+1],overlap=c?.12f*(start-splits[c-1]):0.f;std::array<Vec3,8> corners{};Vec3 center{};
        for(int i=0;i<4;++i){auto d=farC[i]-nearC[i];corners[i]=nearC[i]+d*(start-overlap);corners[i+4]=nearC[i]+d*end;center=center+corners[i]+corners[i+4];}center=center*.125f;
        float half=0;for(auto p:corners)half=std::max(half,Length(p-center));half=std::ceil(std::max(half,50.f)*1.03f/25.f)*25.f;
        const float texel=2*half/float(std::max(size,1u));if(size){center=center+right*(std::round(Dot(center,right)/texel)*texel-Dot(center,right));center=center+up*(std::round(Dot(center,up)/texel)*texel-Dot(center,up));}
        float zHalf=0;for(auto p:corners)zHalf=std::max(zHalf,std::abs(Dot(p-center,sun)));const float span=2*zHalf+9000;
        out.lightVp[c]=clipCorrection()*TryOrthographicRH_NO(-half,half,-half,half,1,span).value()*TryLookAtRH(center+sun*(zHalf+4500),center,up).value();
        out.params[c]={n+(f-n)*end,n+(f-n)*(end-.12f*(end-start)),texel,span-1};
    }return out;
}
inline uint64_t timestampDelta(uint64_t a,uint64_t b,unsigned bits){if(!bits||bits>64)return 0;return (b-a)&(bits==64?~uint64_t(0):(uint64_t(1)<<bits)-1);}
}
