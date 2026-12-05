#pragma once

#include <stratum/math/math.hpp>
#include <cstdint>
#include <span>
#include <vector>

namespace stratum::brush {
using math::DVec3;
using math::Vec3;

inline constexpr double epsilon=0.002; // centimeters
enum class Primitive {box,wedge,cylinder,cone,sphere,staircase};
enum class Operation {unite,subtract,intersect};
enum class Element {face,edge,vertex};

struct Polygon {std::vector<DVec3> points; DVec3 normal{}; double offset{}; uint32_t owner{},sourceFace{};};
using Solid=std::vector<Polygon>;

struct Vertex {float position[3],normal[3],uv[2];};
static_assert(sizeof(Vertex)==32);
struct Mesh {std::vector<Vertex> vertices;std::vector<uint32_t> indices;};
struct Bounds {DVec3 min,max;};

Polygon make_face(std::vector<DVec3> points);
Solid make(Primitive primitive,DVec3 size,uint32_t segments=16);
Solid transformed(const Solid& solid,const math::Mat4& transform);
Solid combine(const Solid& a,const Solid& b,Operation operation);
Solid edit(const Solid& source,Element element,size_t index,DVec3 movement,double extrusion=0,double scale=1);
std::vector<DVec3> points(const Solid&);
std::vector<std::pair<size_t,size_t>> edges(const Solid&);
Bounds bounds(const Solid&);
double volume(const Solid&);
bool closed(const Solid&);
struct FaceSpan {uint32_t firstVertex,vertexCount,firstIndex,indexCount;};
Mesh tessellate(const Solid& solid,std::vector<FaceSpan>* spans=nullptr);
}
