#include <stratum/brush.hpp>

#include <cmath>
#include <iostream>
#include <string_view>

namespace {
using namespace stratum::brush;
using namespace stratum::math;
void check(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
void near(double actual,double expected){
    if(std::abs(actual-expected)>1e-3){
        std::cerr<<"Actual "<<actual<<", expected "<<expected<<'\n';
        throw std::runtime_error("Volume differs");
    }
}
Solid square(float x,float y=0,float z=0) {
    return transformed(make(Primitive::box,{10,10,10}),Translation({x,y,z}));
}
void verify(const Solid& solid) {
    check(!solid.empty()&&closed(solid)&&volume(solid)>0,"Closed outward volume required");
    const auto mesh=tessellate(solid);
    check(!mesh.vertices.empty()&&!mesh.indices.empty()&&mesh.indices.size()%3==0,"Missing indexed mesh");
    for(const auto id:mesh.indices)check(id<mesh.vertices.size(),"Index outside vertex range");
    for(const auto& v:mesh.vertices) {
        const Vec3 n{v.normal[0],v.normal[1],v.normal[2]};
        check(std::abs(Dot(n,n)-1)<1e-5f&&std::isfinite(v.uv[0])&&std::isfinite(v.uv[1]),"Mesh normal or UV invalid");
    }
}
void primitives() {
    for(const auto type:{Primitive::box,Primitive::wedge,Primitive::cylinder,Primitive::cone,Primitive::sphere,Primitive::staircase})
        verify(make(type,{100,80,60},12));
    near(volume(make(Primitive::box,{10,10,10})),1000);
    near(volume(make(Primitive::wedge,{10,10,10})),500);
    near(volume(make(Primitive::staircase,{20,10,20},4)),2500);
    const auto b=bounds(make(Primitive::box,{20,40,60}));
    check(b.min==DVec3{-10,-20,-30}&&b.max==DVec3{10,20,30},"Brush AABB incorrect");
}
void boolean_ops() {
    const auto a=square(0),b=square(5);
    for(const auto [op,expected]:{std::pair{Operation::unite,1500.},std::pair{Operation::subtract,500.},
                                  std::pair{Operation::intersect,500.}}){
        const auto result=combine(a,b,op);verify(result);near(volume(result),expected);
    }
    const auto separated=combine(a,square(20),Operation::unite);
    verify(separated);near(volume(separated),2000);
    check(combine(a,square(20),Operation::intersect).empty(),"Disjoint intersection is empty");
    const auto hole=combine(a,make(Primitive::box,{4,4,4}),Operation::subtract);
    verify(hole);near(volume(hole),936);
    const auto cut=combine(a,make(Primitive::box,{2,2,20}),Operation::subtract);
    verify(cut);near(volume(cut),960);
}
void topology() {
    const auto a=square(0);
    const auto touching=combine(a,square(10),Operation::unite);
    verify(touching);near(volume(touching),2000);
    check(combine(a,square(10),Operation::intersect).empty(),"Face contact adds no volume");
    check(combine(a,a,Operation::subtract).empty(),"Identical subtraction is empty");
    near(volume(combine(a,a,Operation::intersect)),1000);
    auto reflected=transformed(a,Scale({-2,1,1}));
    verify(reflected);near(volume(reflected),2000);
    bool bad=false;try{(void)make_face({{0,0,0},{1,0,0},{2,0,0}});}catch(...){bad=true;}
    check(bad,"Reject degenerate face");
    for(int i=0;i<20;++i)verify(combine(a,square(2,3),Operation::subtract));
}
void editing() {
    const auto a=square(0);
    const auto thicker=edit(a,Element::face,1,{},5);
    verify(thicker);near(volume(thicker),1500);
    bool bad=false;
    try{(void)edit(a,Element::face,1,{},-10);}catch(...){bad=true;}
    check(bad,"Reject collapsed brush");
    const auto cone=make(Primitive::cone,{12,12,12},8);
    const auto v=points(cone);
    size_t tip=0;
    while(v.at(tip).z<5)++tip;
    const auto edited=edit(cone,Element::vertex,tip,{1,0,1});
    verify(edited);
    check(volume(edited)>volume(cone),"Moving cone tip changes volume");
}
}

int main(int argc,char** argv) {
    try {
        if(argc!=2)return 2;
        const std::string_view mode(argv[1]);
        if(mode=="primitives")primitives();
        else if(mode=="boolean")boolean_ops();
        else if(mode=="topology")topology();
        else if(mode=="editing")editing();
        else return 2;
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
