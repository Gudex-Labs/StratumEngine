#include "scene.hpp"
#include <iostream>
#include <vector>
using namespace stratum::vkpreview;
void check(bool value,const char* msg){if(!value) throw std::runtime_error(msg);}
int main(){try{
    auto m=clipCorrection();
    check(m*Vec4{1,1,-1,1}==Vec4{1,-1,0,1},"near clip");
    check(m*Vec4{1,-1,1,1}==Vec4{1,1,1,1},"far clip");
    auto vp=camera(960,600);
    auto p=vp*Vec4{target.x,target.y,target.z,1};
    check(std::abs(p.x/p.w)<1e-5f&&std::abs(p.y/p.w)<1e-5f&&p.z/p.w>0&&p.z/p.w<1,"camera projection");
    auto g=scene(true); check(g.vertices.size()>1000&&g.indices.size()>1000,"geometry");
    for(auto i:g.indices)check(i<g.vertices.size(),"index range");
    for(auto& v:g.vertices)check(std::abs(Length(v.normal)-1)<1e-4f,"unit normals");
    auto n=g.vertices[g.vertices.size()-8].position, f=g.vertices[g.vertices.size()-4].position;
    auto nearP=vp*Vec4{n.x,n.y,n.z,1},farP=vp*Vec4{f.x,f.y,f.z,1};
    check(nearP.z/nearP.w<farP.z/farP.w,"depth ordering");
    std::vector<uint8_t> px(64*64*4,40);
    check(!visibleScene(px.data(),64,64)&&!greenCenter(px.data(),64,64,false),"blank rejected");
    for(int y=20;y<44;++y)for(int x=20;x<44;++x){auto i=(y*64+x)*4;px[i]=20;px[i+1]=190;px[i+2]=30;}
    check(visibleScene(px.data(),64,64)&&greenCenter(px.data(),64,64,false)&&greenCenter(px.data(),64,64,true),"visible green depth probe");
    for(int y=20;y<44;++y)for(int x=20;x<44;++x){auto i=(y*64+x)*4;px[i]=190;px[i+1]=20;}
    check(!greenCenter(px.data(),64,64,false),"far red rejected");
    std::cout<<"PASS Vulkan preview clip, camera, geometry, depth/pixel policy\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
