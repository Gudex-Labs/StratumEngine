#pragma once
#include <stratum/math/math.hpp>
#include <stratum/world_preview_geometry.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string_view>
#include <vector>

// Editor geometry queries use the same primitive topology as RenderDemo.
// Clip in homogeneous coordinates before division; screen depth is canonical NO -> [0,1].
namespace stratum::world::selection {
using namespace math;
inline const preview_geometry::Geometry& primitive(std::string_view name) {
    static const auto cube=preview_geometry::cube(),plane=preview_geometry::plane(),sphere=preview_geometry::sphere();
    return name=="plane"?plane:name=="sphere"?sphere:cube;
}
inline HitResult hitPrimitive(const Ray& ray,std::string_view name) {
    if(name=="sphere"&&Intersect(ray,Sphere{{},50}).status!=QueryStatus::hit)return {};
    if(name=="cube"&&Intersect(ray,Aabb{{-50,-50,-50},{50,50,50}}).status!=QueryStatus::hit)return {};
    const auto& mesh=primitive(name);HitResult best;
    for(size_t i=0;i<mesh.indices.size();i+=3) {
        const auto hit=Intersect(ray,Triangle{mesh.vertices[mesh.indices[i]].position,mesh.vertices[mesh.indices[i+1]].position,mesh.vertices[mesh.indices[i+2]].position},FaceCull::back);
        if(hit.status==QueryStatus::hit&&(best.status!=QueryStatus::hit||hit.t<best.t))best=hit;
    }
    return best;
}
using Clip=std::array<double,4>;
struct Point {double x{},y{},z{};};
struct Edge {Point a,b;};
struct Triangle2 {Point a,b,c;double minX,maxX,minY,maxY;};
inline Clip clipPoint(const Mat4& vp,Vec3 p) noexcept {
    Clip out{};for(size_t i=0;i<4;++i)out[i]=double(vp(i,0))*p.x+double(vp(i,1))*p.y+double(vp(i,2))*p.z+vp(i,3);return out;
}
inline double plane(const Clip& p,unsigned i) noexcept {return p[3]+(i%2?-p[i/2]:p[i/2]);}
inline Clip mix(const Clip& a,const Clip& b,double t) noexcept {Clip p{};for(size_t i=0;i<4;++i)p[i]=a[i]+(b[i]-a[i])*t;return p;}
inline Point mix(Point a,Point b,double t) noexcept {return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t};}
inline Point screen(const Clip& p,double w,double h) noexcept {
    return {(p[0]/p[3]+1)*w*.5,(1-p[1]/p[3])*h*.5,(p[2]/p[3]+1)*.5};
}
inline double cross(Point a,Point b,Point p) noexcept {return (b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x);}
inline std::vector<Point> project(const std::array<Clip,3>& input,double w,double h) {
    // Most faces are entirely in or out; clipping uses fixed stack storage.
    std::array<Clip,12> a{},b{};std::copy(input.begin(),input.end(),a.begin());size_t count=3;
    for(unsigned side=0;side<6&&count;++side){
        size_t n=0;auto prev=a[count-1];double pd=plane(prev,side);
        for(size_t i=0;i<count;++i){const auto& next=a[i];const double nd=plane(next,side);
            if((pd>=0)!=(nd>=0))b[n++]=mix(prev,next,pd/(pd-nd));
            if(nd>=0)b[n++]=next;
            prev=next;pd=nd;
        }
        a=b;count=n;
    }
    std::vector<Point> out;out.reserve(count);
    for(size_t i=0;i<count;++i){if(a[i][3]<=1e-9)return {};out.push_back(screen(a[i],w,h));}
    if(out.size()<3)return {};
    double area=0;for(size_t i=1;i+1<out.size();++i)area+=cross(out[0],out[i],out[i+1]);
    // Y down: CCW exterior faces have negative area.
    if(area>=-1e-8)return {};
    return out;
}
inline Triangle2 triangle(Point a,Point b,Point c) noexcept {return {a,b,c,std::min({a.x,b.x,c.x}),std::max({a.x,b.x,c.x}),std::min({a.y,b.y,c.y}),std::max({a.y,b.y,c.y})};}
using Key=std::array<int64_t,3>;
inline Key key(Point p) noexcept {return {std::llround(p.x*1000),std::llround(p.y*1000),std::llround(p.z*10000000)};}
using Edges=std::map<std::pair<Key,Key>,Edge>;
inline void toggle(Edges& edges,Point a,Point b) {
    auto ka=key(a),kb=key(b);if(ka==kb)return;if(kb<ka){std::swap(ka,kb);std::swap(a,b);}
    const auto k=std::pair{ka,kb};if(auto it=edges.find(k);it!=edges.end())edges.erase(it);else edges.emplace(k,Edge{a,b});
}
inline bool interval(double v0,double v1,double& lo,double& hi) noexcept {
    // Clip a parametric segment to v(t)>=0.
    if(v0>=0&&v1>=0)return true;
    if(v0<0&&v1<0)return false;
    const auto t=v0/(v0-v1);if(v0<0)lo=std::max(lo,t);else hi=std::min(hi,t);return lo<hi;
}
inline bool covers(const Triangle2& t,const Edge& e,double& lo,double& hi) noexcept {
    const double area=cross(t.a,t.b,t.c);if(area>=-1e-8)return false;
    if(std::max(e.a.x,e.b.x)<t.minX||std::min(e.a.x,e.b.x)>t.maxX||std::max(e.a.y,e.b.y)<t.minY||std::min(e.a.y,e.b.y)>t.maxY)return false;
    const auto weights=[&](Point p){return std::array<double,3>{cross(t.b,t.c,p)/area,cross(t.c,t.a,p)/area,cross(t.a,t.b,p)/area};};
    const auto a=weights(e.a),b=weights(e.b);
    lo=0;hi=1;for(size_t i=0;i<3;++i)if(!interval(a[i]+1e-8,b[i]+1e-8,lo,hi))return false;
    // Compare screen-linear depth (the same interpolation as hardware depth).
    const auto delta=[&](Point p,const auto& v){return p.z-(v[0]*t.a.z+v[1]*t.b.z+v[2]*t.c.z)-2e-7;};
    return interval(delta(e.a,a),delta(e.b,b),lo,hi);
}
inline bool touches(const Triangle2& t,double l,double top,double r,double bottom) noexcept {
    if(t.maxX<l||t.minX>r||t.maxY<top||t.minY>bottom)return false;
    // Separating axes: box axes covered above, then the three triangle edges.
    const Point corners[]{{l,top,0},{r,top,0},{r,bottom,0},{l,bottom,0}};
    const Point p[]{t.a,t.b,t.c};
    for(unsigned i=0;i<3;++i){bool outside=true;for(auto q:corners)if(cross(p[i],p[(i+1)%3],q)<=0){outside=false;break;}if(outside)return false;}
    return true;
}
// Conservative bounded screen-space occlusion acceleration. No GPU readback,
// no per-pixel rasterizer. A budget overflow hides outlines rather than showing
// false x-ray edges. Picking is independent of this budget.
class Occlusion {
    static constexpr size_t columns=32,rows=24,maxTriangles=100000,maxRefs=1500000,maxTests=3000000;
    double width_,height_;size_t refs_{},tests_{};bool limited_{};
    std::vector<Triangle2> triangles_;std::array<std::vector<uint32_t>,columns*rows> bins_;
    std::vector<uint32_t> seen_;uint32_t stamp_{};
    size_t x(double v)const noexcept{return static_cast<size_t>(std::clamp(v/width_*columns,0.,double(columns-1)));}
    size_t y(double v)const noexcept{return static_cast<size_t>(std::clamp(v/height_*rows,0.,double(rows-1)));}
public:
    Occlusion(double width,double height):width_(width),height_(height){}
    bool limited()const noexcept{return limited_;}
    void limit()noexcept{limited_=true;}
    void add(const Triangle2& t){
        if(limited_||cross(t.a,t.b,t.c)>=-1e-8)return;
        const auto l=x(t.minX),r=x(t.maxX),top=y(t.minY),bottom=y(t.maxY);
        const auto count=(r-l+1)*(bottom-top+1);
        if(triangles_.size()>=maxTriangles||refs_+count>maxRefs){limit();return;}
        const auto id=static_cast<uint32_t>(triangles_.size());triangles_.push_back(t);refs_+=count;
        for(size_t j=top;j<=bottom;++j)for(size_t i=l;i<=r;++i)bins_[j*columns+i].push_back(id);
    }
    std::vector<Edge> visible(const Edge& e){
        if(limited_)return {};
        if(seen_.size()!=triangles_.size())seen_.resize(triangles_.size());
        ++stamp_;
        std::vector<std::pair<double,double>> hidden;
        for(size_t j=y(std::min(e.a.y,e.b.y));j<=y(std::max(e.a.y,e.b.y));++j)for(size_t i=x(std::min(e.a.x,e.b.x));i<=x(std::max(e.a.x,e.b.x));++i)for(auto id:bins_[j*columns+i]){
            if(seen_[id]==stamp_)continue;
            seen_[id]=stamp_;
            if(++tests_>maxTests){limit();return {};}
            double lo,hi;if(covers(triangles_[id],e,lo,hi)){if(lo<=0&&hi>=1)return {};hidden.emplace_back(lo,hi);}
        }
        std::sort(hidden.begin(),hidden.end());double start=0;std::vector<Edge> out;
        const auto append=[&](double end){if(end-start>1e-6){auto a=mix(e.a,e.b,start),b=mix(e.a,e.b,end);if(std::hypot(a.x-b.x,a.y-b.y)>.05)out.push_back({a,b});}};
        for(auto [lo,hi]:hidden){append(lo);start=std::max(start,hi);if(start>=1)break;}
        append(1);return out;
    }
};
}
