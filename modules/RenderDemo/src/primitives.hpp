#pragma once
#include "../../World/include/stratum/world_preview_geometry.hpp"

namespace stratum::demo {
using namespace stratum::math;
using preview_geometry::Vertex;
using preview_geometry::Geometry;
using preview_geometry::face;
using preview_geometry::cube;
using preview_geometry::plane;
using preview_geometry::sphere;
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
