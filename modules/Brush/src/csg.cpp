#include <stratum/brush.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>

namespace stratum::brush {
namespace {
using namespace math;
constexpr size_t maxFaces=4096;
constexpr size_t maxPoints=8192;
enum Side : unsigned {on=0,front=1,back=2,spanning=3};
struct SplitPlane {DVec3 normal;double offset;};

Side classify(const SplitPlane& p,DVec3 v) {
    const auto t=Dot(p.normal,v)-p.offset;
    return t>epsilon?front:t<-epsilon?back:on;
}
Side classify(const SplitPlane& p,const Polygon& polygon) {
    unsigned side=on;
    for(const auto v:polygon.points)side|=classify(p,v);
    return static_cast<Side>(side);
}
void append(Solid& output,Polygon polygon) {
    if(output.size()==maxFaces)throw std::length_error("Brush CSG face budget exceeded");
    output.push_back(std::move(polygon));
}
void fragment(Solid& output,std::vector<DVec3> points,const Polygon& source) {
    for(size_t i=0;i<points.size()&&points.size()>=3;) {
        const size_t next=(i+1)%points.size();
        if(LengthSquared(points[i]-points[next])<=epsilon*epsilon)points.erase(points.begin()+next);
        else ++i;
    }
    if(points.size()<3)return;
    DVec3 area{};
    for(size_t i=1;i+1<points.size();++i)area=area+Cross(points[i]-points[0],points[i+1]-points[0]);
    if(Dot(area,source.normal)<=epsilon*epsilon)return;
    append(output,{std::move(points),source.normal,source.offset,source.owner,source.sourceFace});
}
void split(const SplitPlane& p,Polygon polygon,Solid& coplanarFront,Solid& coplanarBack,Solid& positive,Solid& negative) {
    switch(classify(p,polygon)) {
    case on: append(Dot(p.normal,polygon.normal)>0?coplanarFront:coplanarBack,std::move(polygon));return;
    case front: append(positive,std::move(polygon));return;
    case back: append(negative,std::move(polygon));return;
    case spanning: break;
    }
    std::vector<DVec3> a,b;
    for(size_t i=0;i<polygon.points.size();++i) {
        const auto v=polygon.points[i],w=polygon.points[(i+1)%polygon.points.size()];
        const auto vs=classify(p,v),ws=classify(p,w);
        if(vs!=back)a.push_back(v);
        if(vs!=front)b.push_back(v);
        if((vs|ws)==spanning) {
            const auto delta=w-v;
            const auto t=(p.offset-Dot(p.normal,v))/Dot(p.normal,delta);
            const auto crossing=v+delta*t;
            a.push_back(crossing);
            b.push_back(crossing);
        }
    }
    fragment(positive,std::move(a),polygon);
    fragment(negative,std::move(b),polygon);
}

class Bsp {
public:
    void build(Solid list,size_t depth=0) {
        if(list.empty())return;
        if(depth>=1024||list.size()>maxFaces)throw std::length_error("Brush CSG complexity limit reached");
        if(!plane_) {
            size_t best=list.size()*16,selected{};
            const auto candidates=std::min(size_t{12},list.size());
            for(size_t i=0;i<candidates;++i) {
                const auto index=i*list.size()/candidates;
                const SplitPlane plane{list[index].normal,list[index].offset};
                int positive=0,negative=0;
                size_t splits=0;
                for(const auto& polygon:list) {
                    const auto side=classify(plane,polygon);
                    if(side==front)++positive;
                    else if(side==back)++negative;
                    else if(side==spanning)++splits;
                }
                const auto score=splits*8+static_cast<size_t>(std::abs(positive-negative));
                if(score<best){best=score;selected=index;}
            }
            plane_=SplitPlane{list[selected].normal,list[selected].offset};
        }
        Solid positive,negative;
        for(auto& polygon:list)split(*plane_,std::move(polygon),faces_,faces_,positive,negative);
        if(!positive.empty()) {
            if(!positive_)positive_=std::make_unique<Bsp>();
            positive_->build(std::move(positive),depth+1);
        }
        if(!negative.empty()) {
            if(!negative_)negative_=std::make_unique<Bsp>();
            negative_->build(std::move(negative),depth+1);
        }
    }
    void invert() {
        for(auto& f:faces_) {std::ranges::reverse(f.points);f.normal=-f.normal;f.offset=-f.offset;}
        if(plane_) {plane_->normal=-plane_->normal;plane_->offset=-plane_->offset;}
        if(positive_)positive_->invert();
        if(negative_)negative_->invert();
        std::swap(positive_,negative_);
    }
    Solid clip(Solid faces) const {
        if(!plane_)return faces;
        Solid positive,negative;
        for(auto& polygon:faces)split(*plane_,std::move(polygon),positive,negative,positive,negative);
        if(positive_)positive=positive_->clip(std::move(positive));
        if(negative_)negative=negative_->clip(std::move(negative));
        else negative.clear();
        for(auto& polygon:negative)append(positive,std::move(polygon));
        return positive;
    }
    void clip_to(const Bsp& other) {
        faces_=other.clip(std::move(faces_));
        if(positive_)positive_->clip_to(other);
        if(negative_)negative_->clip_to(other);
    }
    Solid flatten() {
        auto result=std::move(faces_);
        if(positive_)for(auto& polygon:positive_->flatten())append(result,std::move(polygon));
        if(negative_)for(auto& polygon:negative_->flatten())append(result,std::move(polygon));
        return result;
    }
private:
    std::optional<SplitPlane> plane_;
    Solid faces_;
    std::unique_ptr<Bsp> positive_,negative_;
};

struct Boundary {
    std::vector<DVec3> vertices;
    std::vector<std::vector<size_t>> faces;
};
Boundary boundaries(const Solid& solid) {
    Boundary result{points(solid),{}};
    if(result.vertices.size()>maxPoints)throw std::length_error("Brush vertex budget exceeded");
    result.faces.reserve(solid.size());
    for(const auto& f:solid) {
        std::vector<size_t> ids;
        for(size_t i=0;i<f.points.size();++i) {
            const auto a=f.points[i],b=f.points[(i+1)%f.points.size()],edge=b-a;
            const auto squared=LengthSquared(edge);
            if(squared<=epsilon*epsilon)continue;
            std::vector<std::pair<double,size_t>> hits;
            for(size_t k=0;k<result.vertices.size();++k) {
                const auto p=result.vertices[k];
                const auto t=Dot(p-a,edge)/squared;
                if(LengthSquared(p-a)<=epsilon*epsilon)hits.emplace_back(0,k);
                else if(t>0&&t<1&&LengthSquared(p-b)>epsilon*epsilon&&
                        LengthSquared((p-a)-edge*t)<=epsilon*epsilon)hits.emplace_back(t,k);
            }
            std::ranges::sort(hits);
            for(const auto& [_,id]:hits)if(ids.empty()||ids.back()!=id)ids.push_back(id);
        }
        if(ids.size()>2&&ids.front()==ids.back())ids.pop_back();
        if(ids.size()<3)throw std::runtime_error("Brush boundary collapsed after welding");
        result.faces.push_back(std::move(ids));
    }
    return result;
}
bool manifold(const Boundary& input) {
    struct Uses {unsigned forward{},back{};};
    std::map<std::pair<size_t,size_t>,Uses> pairs;
    for(const auto& face:input.faces)for(size_t i=0;i<face.size();++i) {
        const auto a=face[i],b=face[(i+1)%face.size()];
        if(a==b)return false;
        auto& use=pairs[{std::min(a,b),std::max(a,b)}];
        if(a<b)++use.forward;else ++use.back;
    }
    return std::ranges::all_of(pairs,[](const auto& pair){return pair.second.forward==1&&pair.second.back==1;});
}
}

Solid combine(const Solid& a,const Solid& b,Operation op) {
    if(a.empty()||b.empty()) {
        if(op==Operation::intersect)return {};
        if(op==Operation::subtract)return a;
        return a.empty()?b:a;
    }
    Bsp left,right;
    left.build(a);
    right.build(b);
    if(op==Operation::unite) {
        left.clip_to(right);right.clip_to(left);right.invert();right.clip_to(left);right.invert();
        left.build(right.flatten());
    }else if(op==Operation::subtract) {
        left.invert();left.clip_to(right);right.clip_to(left);right.invert();right.clip_to(left);right.invert();
        left.build(right.flatten());left.invert();
    }else {
        left.invert();right.clip_to(left);right.invert();left.clip_to(right);right.clip_to(left);
        left.build(right.flatten());left.invert();
    }
    auto result=left.flatten();
    if(std::abs(volume(result))<=epsilon*epsilon*epsilon)return {};
    return result;
}
bool closed(const Solid& solid) {return manifold(boundaries(solid));}
Mesh tessellate(const Solid& solid,std::vector<FaceSpan>* spans) {
    if(spans)spans->clear();
    const auto input=boundaries(solid);
    if(!manifold(input))throw std::runtime_error("Brush CSG produced a non-manifold surface");
    Mesh output;
    for(size_t i=0;i<input.faces.size();++i) {
        const auto& face=input.faces[i];
        const auto& polygon=solid[i];
        const auto axis=TryNormalize(Cross(polygon.normal,std::abs(polygon.normal.z)<0.9?DVec3{0,0,1}:DVec3{1,0,0}));
        if(!axis)throw std::runtime_error("Invalid brush surface basis");
        const auto v=Cross(polygon.normal,*axis);
        const auto push=[&](DVec3 p) {
            const auto point=TryToFloat(p),normal=TryToFloat(polygon.normal);
            if(!point||!normal)throw std::runtime_error("Brush exceeds renderer float range");
            output.vertices.push_back({{point->x,point->y,point->z},{normal->x,normal->y,normal->z},
                {static_cast<float>(Dot(*axis,p)/100),static_cast<float>(Dot(v,p)/100)}});
        };
        const auto base=static_cast<uint32_t>(output.vertices.size());
        const auto firstIndex=static_cast<uint32_t>(output.indices.size());
        DVec3 center{};
        for(const auto id:face){const auto point=input.vertices[id];center=center+point;push(point);}
        center=center/static_cast<double>(face.size());
        const auto centerIndex=static_cast<uint32_t>(output.vertices.size());
        push(center);
        for(uint32_t j=0;j<face.size();++j) {
            const auto next=(j+1)%static_cast<uint32_t>(face.size());
            const auto area=Dot(Cross(input.vertices[face[j]]-center,input.vertices[face[next]]-center),polygon.normal);
            if(area<=epsilon*epsilon)throw std::runtime_error("Invalid brush triangulation");
            output.indices.insert(output.indices.end(),{centerIndex,base+j,base+next});
        }
        if(spans)spans->push_back({base,static_cast<uint32_t>(output.vertices.size())-base,firstIndex,static_cast<uint32_t>(output.indices.size())-firstIndex});
    }
    return output;
}
}
