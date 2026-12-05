#include "lighting_policy.hpp"
#include <iostream>
using namespace stratum::vkpreview;
void check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
int main(){try{
    for(auto size:{1024u,2048u})for(auto width:{600u,960u,1920u}){
        for(auto cameraEye:{eye,Vec3{-1750,-1700,1200},Vec3{600,-700,420}}){
            const auto vp=clipCorrection()*TryPerspectiveRH_NO(62*Pi<float>/180,float(width)/600,5,8500).value()*TryLookAtRH(cameraEye,target,Up).value();
            auto u=lightingUniform(vp,cameraEye,{-.4f,-.32f,1},size,true,true);
            check(u.eyeShadow.w==1&&u.forwardSky.w==1&&u.sunGrid.w==1,"flags");
            check(u.params[0].x<u.params[1].x&&u.params[1].x<u.params[2].x,"ordered cascade boundaries");
            check(std::abs(u.params[2].x-8500)<10,"far plane");
            constexpr float split[]{0,.12f,.36f,1};
            for(unsigned c=0;c<3;++c){check(u.params[c].y<u.params[c].x&&u.params[c].z>0&&u.params[c].w>0,"cascade metadata");
                for(float x:{-1.f,1.f})for(float y:{-1.f,1.f}){auto n=unproject(u.inverseVp,x,y,0),f=unproject(u.inverseVp,x,y,1);float overlap=c?.12f*(split[c]-split[c-1]):0;
                    for(float t:{split[c]-overlap,split[c+1]}){auto p=n+(f-n)*t;auto q=u.lightVp[c]*Vec4{p.x,p.y,p.z,1};check(std::abs(q.x/q.w)<=1.001f&&std::abs(q.y/q.w)<=1.001f&&q.z/q.w>=0&&q.z/q.w<=1,"cascade does not enclose receiver frustum");}}
            }
        }
    }
    auto off=lightingUniform(camera(960,600),eye,{-.4f,-.32f,1},0,false,false);check(off.eyeShadow.w==0&&off.forwardSky.w==0&&off.sunGrid.w==0,"disabled flags");
    check(timestampDelta(10,25,64)==15&&timestampDelta(250,5,8)==11&&timestampDelta(~uint64_t(0)-2,3,64)==6&&timestampDelta(1,2,0)==0,"timestamp wrap");
    std::cout<<"PASS Vulkan CSM coverage, camera aspect, overlap, flags, timestamp wrap\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
