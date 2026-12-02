#pragma once
#include <stratum/math/math.hpp>

#include <array>
#include <vector>

namespace stratum::demo {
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
inline Geometry triangle() {
    Geometry m;
    m.vertices={{{0,45,0},-Forward,{0,0},{0.85f,0.16f,0.06f,1}},
                {{0,-45,0},-Forward,{1,0},{0.22f,0.56f,0.09f,1}},
                {{0,0,95},-Forward,{0.5f,1},{0.92f,0.52f,0.12f,1}}};
    return m;
}
inline Geometry grid() {
    Geometry m;
    const auto line=[&](Vec3 first,Vec3 second,Vec4 color){
        m.vertices.push_back({first,Up,{},color});m.vertices.push_back({second,Up,{},color});
    };
    for(int i=-10;i<=10;++i){
        if(!i) continue;
        const float c=static_cast<float>(i)*50;
        const Vec4 color=i%2 ? Vec4{0.035f,0.045f,0.055f,1} : Vec4{0.073f,0.087f,0.11f,1};
        line({-500,c,0},{500,c,0},color);line({c,-500,0},{c,500,0},color);
    }
    line({-500,0,0},{500,0,0},{0.65f,0.075f,0.036f,1});
    line({0,-500,0},{0,500,0},{0.064f,0.46f,0.073f,1});
    line({0,0,0},{0,0,190},{0.048f,0.245f,0.83f,1});
    return m;
}
}
