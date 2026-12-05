#include <stratum/brush.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>
#include <stdexcept>

namespace stratum::brush {
namespace {
using math::Cross;
using math::Dot;
using math::Length;
using math::LengthSquared;
using math::TryNormalize;

void require(bool ok,const char* message) {
    if(!ok)throw std::invalid_argument(message);
}
bool same(DVec3 a,DVec3 b){return LengthSquared(a-b)<=epsilon*epsilon;}
void outward(Solid& solid,std::vector<DVec3> points,DVec3 interior={}) {
    auto polygon=make_face(std::move(points));
    if(Dot(polygon.normal,interior)>polygon.offset) {
        std::ranges::reverse(polygon.points);
        polygon.normal=-polygon.normal;
        polygon.offset=-polygon.offset;
    }
    solid.push_back(std::move(polygon));
}
Solid box(DVec3 half,DVec3 center={}) {
    const auto [x,y,z]=half;
    std::array<DVec3,8> v{{{-x,-y,-z},{x,-y,-z},{x,y,-z},{-x,y,-z},{-x,-y,z},{x,-y,z},{x,y,z},{-x,y,z}}};
    for(auto& p:v)p=p+center;
    Solid solid;
    for(const std::array<size_t,4> f: {std::array<size_t,4>{0,1,2,3},{4,5,6,7},{0,1,5,4},{1,2,6,5},{2,3,7,6},{3,0,4,7}})
        outward(solid,{v[f[0]],v[f[1]],v[f[2]],v[f[3]]},center);
    return solid;
}
Solid wedge(DVec3 half) {
    const auto [x,y,z]=half;
    const DVec3 a{-x,-y,-z},b{x,-y,-z},c{x,y,-z},d{-x,y,-z},e{x,-y,z},f{x,y,z};
    const DVec3 interior{x/3,0,-z/3};
    Solid s;
    outward(s,{a,b,c,d},interior);outward(s,{a,b,e},interior);outward(s,{d,c,f},interior);
    outward(s,{b,c,f,e},interior);outward(s,{a,d,f,e},interior);
    return s;
}
std::vector<DVec3> ring(DVec3 half,uint32_t segments,double radial,double z) {
    std::vector<DVec3> result;
    result.reserve(segments);
    for(uint32_t i=0;i<segments;++i) {
        const double angle=2*std::numbers::pi*i/segments;
        result.push_back({half.x*radial*std::cos(angle),half.y*radial*std::sin(angle),z});
    }
    return result;
}
Solid round(Primitive type,DVec3 half,uint32_t n) {
    Solid s;
    if(type==Primitive::sphere) {
        const uint32_t rings=n/2;
        std::vector<std::vector<DVec3>> middle;
        for(uint32_t i=1;i<rings;++i) {
            const double angle=std::numbers::pi*i/rings;
            middle.push_back(ring(half,n,std::sin(angle),half.z*std::cos(angle)));
        }
        for(uint32_t i=0;i<n;++i) {
            const auto j=(i+1)%n;
            outward(s,{{0,0,half.z},middle.front()[i],middle.front()[j]});
            for(size_t k=1;k<middle.size();++k)
                outward(s,{middle[k-1][i],middle[k][i],middle[k][j],middle[k-1][j]});
            outward(s,{{0,0,-half.z},middle.back()[j],middle.back()[i]});
        }
    }else{
        const auto bottom=ring(half,n,1,-half.z);
        outward(s,bottom);
        if(type==Primitive::cone) {
            for(uint32_t i=0;i<n;++i)outward(s,{bottom[i],bottom[(i+1)%n],{0,0,half.z}});
        }else{
            const auto top=ring(half,n,1,half.z);
            outward(s,top);
            for(uint32_t i=0;i<n;++i) {
                const auto j=(i+1)%n;
                outward(s,{bottom[i],bottom[j],top[j],top[i]});
            }
        }
    }
    return s;
}
size_t index(std::span<const DVec3> vertices,DVec3 v) {
    const auto found=std::ranges::find_if(vertices,[&](DVec3 p){return same(v,p);});
    if(found==vertices.end())throw std::logic_error("Brush point not in vertex list");
    return static_cast<size_t>(found-vertices.begin());
}
}

Polygon make_face(std::vector<DVec3> p) {
    require(p.size()>=3&&std::ranges::all_of(p,[](DVec3 v){return math::IsFinite(v);}),"Degenerate brush polygon");
    DVec3 n{};
    const auto o=p.front();
    for(size_t i=1;i+1<p.size();++i)n=n+Cross(p[i]-o,p[i+1]-o);
    const auto unit=TryNormalize(n);
    require(unit.has_value()&&LengthSquared(n)>epsilon*epsilon,"Zero polygon area");
    const auto offset=Dot(*unit,o);
    for(size_t i=0;i<p.size();++i) {
        const auto a=p[i],b=p[(i+1)%p.size()],c=p[(i+2)%p.size()];
        require(!same(a,b)&&std::abs(Dot(*unit,a)-offset)<=epsilon,"Nonplanar or degenerate brush polygon");
        require(Dot(Cross(b-a,c-b),*unit)>=-epsilon*std::max(1.,Length(b-a)+Length(c-b)),"Nonconvex or self-intersecting face");
    }
    return {std::move(p),*unit,offset};
}

Solid make(Primitive type,DVec3 size,uint32_t segments) {
    require(math::IsFinite(size)&&size.x>=1&&size.y>=1&&size.z>=1&&size.x<=50000&&size.y<=50000&&size.z<=50000,
            "Brush size must be 1–50000 cm per axis");
    require(segments>=4&&segments<=48,"Brush segments must be 4–48");
    const auto half=size*.5;
    switch(type){
    case Primitive::box: return box(half);
    case Primitive::wedge: return wedge(half);
    case Primitive::cylinder:
    case Primitive::cone:
    case Primitive::sphere: return round(type,half,segments);
    case Primitive::staircase: {
        const auto steps=std::min(segments,24u);
        const auto run=size.x/steps,rise=size.z/steps;
        require(run>=1&&rise>=1,"Stair runs and risers must span at least 1 cm");
        Solid s;
        for(uint32_t i=0;i<steps;++i){
            const auto h=rise*(i+1);
            auto step=box({run*.5,half.y,h*.5},{-half.x+run*(i+.5),0,-half.z+h*.5});
            s=combine(s,step,Operation::unite);
        }
        return s;
    }
    }
    throw std::invalid_argument("Unknown brush primitive");
}
Solid transformed(const Solid& solid,const math::Mat4& m) {
    require(math::IsAffine(m),"Invalid brush transform");
    const auto mirrored=math::Determinant(math::LinearPart(m))<0;
    Solid output;
    output.reserve(solid.size());
    for(const auto& p:solid) {
        auto vertices=p.points;
        const DVec3 x{m(0,0),m(1,0),m(2,0)},y{m(0,1),m(1,1),m(2,1)},z{m(0,2),m(1,2),m(2,2)},t{m(0,3),m(1,3),m(2,3)};
        for(auto& v:vertices)v=t+x*v.x+y*v.y+z*v.z;
        if(mirrored)std::ranges::reverse(vertices);
        auto face=make_face(std::move(vertices));face.owner=p.owner;face.sourceFace=p.sourceFace;
        output.push_back(std::move(face));
    }
    return output;
}
std::vector<DVec3> points(const Solid& s) {
    std::vector<DVec3> result;
    for(const auto& polygon:s)for(const auto v:polygon.points)
        if(std::ranges::none_of(result,[&](auto p){return same(p,v);}))result.push_back(v);
    return result;
}
std::vector<std::pair<size_t,size_t>> edges(const Solid& s) {
    const auto vertices=points(s);
    std::set<std::pair<size_t,size_t>> result;
    for(const auto& polygon:s)for(size_t i=0;i<polygon.points.size();++i) {
        const auto a=index(vertices,polygon.points[i]),b=index(vertices,polygon.points[(i+1)%polygon.points.size()]);
        result.emplace(std::min(a,b),std::max(a,b));
    }
    return {result.begin(),result.end()};
}
Solid edit(const Solid& source,Element element,size_t target,DVec3 delta,double extrusion,double scale) {
    require(math::IsFinite(delta)&&math::Length(delta)<=100000&&std::isfinite(extrusion)&&std::abs(extrusion)<=100000,"Invalid brush edit delta");
    const auto vertices=points(source);
    std::set<size_t> chosen;
    if(element==Element::face) {
        require(target<source.size(),"Invalid face index");
        for(auto point:source[target].points)chosen.insert(index(vertices,point));
        delta=delta+source[target].normal*extrusion;
    }else {
        require(extrusion==0,"Extrusion requires a face");
        if(element==Element::edge) {
            const auto edge=edges(source);
            require(target<edge.size(),"Invalid edge index");
            chosen={edge[target].first,edge[target].second};
        }else{
            require(target<vertices.size(),"Invalid vertex index");
            chosen={target};
        }
    }
    require(std::isfinite(scale)&&scale>=0.01&&scale<=100,"Invalid element scale");
    DVec3 center{};
    for(const auto id:chosen)center=center+vertices[id];
    center=center/static_cast<double>(chosen.size());
    Solid result;
    result.reserve(source.size());
    for(const auto& polygon:source) {
        auto p=polygon.points;
        for(auto& v:p)if(chosen.contains(index(vertices,v)))v=center+(v-center)*scale+delta;
        auto edited=make_face(std::move(p));
        require(Dot(edited.normal,polygon.normal)>0,"Brush edit flipped face orientation");
        result.push_back(std::move(edited));
    }
    require(volume(result)>epsilon&&closed(result),"Brush edit created an invalid volume");
    const auto updated=points(result);
    for(const auto& face:result)for(const auto point:updated)
        require(Dot(face.normal,point)-face.offset<=epsilon,"Brush edit requires a convex source");
    return result;
}
Bounds bounds(const Solid& solid) {
    require(!solid.empty(),"Empty brush bounds");
    auto min=solid.front().points.front(),max=min;
    for(const auto& polygon:solid)for(const auto p:polygon.points) {
        min={std::min(min.x,p.x),std::min(min.y,p.y),std::min(min.z,p.z)};
        max={std::max(max.x,p.x),std::max(max.y,p.y),std::max(max.z,p.z)};
    }
    return {min,max};
}
double volume(const Solid& solid) {
    if(solid.empty())return 0;
    const auto origin=solid.front().points.front();
    double result=0;
    for(const auto& face:solid) {
        const auto a=face.points.front()-origin;
        for(size_t i=1;i+1<face.points.size();++i)
            result+=Dot(a,Cross(face.points[i]-origin,face.points[i+1]-origin))/6.;
    }
    return result;
}
}
