#pragma once
#include <stratum/math/math.hpp>

#include <array>
#include <vector>

namespace stratum::preview_geometry {
using namespace stratum::math;
struct Vertex { Vec3 position,normal; Vec2 uv; Vec4 color{1,1,1,1}; };
static_assert(sizeof(Vertex)==48);
struct Geometry { std::vector<Vertex> vertices; std::vector<uint32_t> indices; };

inline void face(Geometry& mesh,Vec3 center,Vec3 u,Vec3 v,Vec3 normal,float repeat=1) {
    const auto base=static_cast<uint32_t>(mesh.vertices.size());
    mesh.vertices.insert(mesh.vertices.end(),{
        {center-u-v,normal,{0,0}}, {center+u-v,normal,{repeat,0}},
        {center+u+v,normal,{repeat,repeat}}, {center-u+v,normal,{0,repeat}}
    });
    mesh.indices.insert(mesh.indices.end(),{base,base+1,base+2,base,base+2,base+3});
}
inline Geometry cube() {
    Geometry m;
    face(m,50*Forward,50*Left,50*Up,Forward);
    face(m,-50*Forward,50*Right,50*Up,-Forward);
    face(m,50*Left,-50*Forward,50*Up,Left);
    face(m,50*Right,50*Forward,50*Up,Right);
    face(m,50*Up,50*Forward,50*Left,Up);
    face(m,-50*Up,50*Forward,50*Right,-Up);
    return m;
}
inline Geometry plane() {
    Geometry m;
    face(m,{0,0,-0.4f},500*Forward,500*Left,Up,10);
    return m;
}
inline Mat4 materialStageTransform(bool flat) {
    return Translation({0,0,flat?-1.f:-50.f})*Scale({.22f,.22f,1.f});
}
inline constexpr Vec4 materialStageColor{.11f,.11f,.11f,1.f};
inline Geometry sphere() {
    constexpr uint32_t rings=24,sectors=40,stride=sectors+1;
    Geometry m;
    for(uint32_t row=0;row<=rings;++row){
        const float t=static_cast<float>(row)/rings;
        const float z=row==0?1.0f:row==rings?-1.0f:std::cos(Pi<float>*t);
        const float radial=row==0||row==rings?0.0f:std::sin(Pi<float>*t);
        for(uint32_t col=0;col<=sectors;++col){
            const float u=static_cast<float>(col)/sectors;
            const float phi=col==sectors?0.0f:Tau<float>*u;
            const Vec3 n{radial*std::cos(phi),radial*std::sin(phi),z};
            m.vertices.push_back({50*n,n,{u,1-t}});
        }
    }
    for(uint32_t row=0;row<rings;++row) for(uint32_t col=0;col<sectors;++col){
        const uint32_t a=row*stride+col,b=a+stride;
        if(row!=0) m.indices.insert(m.indices.end(),{a,b,a+1});
        if(row+1!=rings) m.indices.insert(m.indices.end(),{a+1,b,b+1});
    }
    return m;
}
}
