#include "editor_policy.hpp"
#include "lighting_policy.hpp"
#include <iostream>
using namespace stratum::vkpreview;
void check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
int main(){try{
    auto c=galleryCamera();const auto initial=c;CameraViews views;
    for(size_t i=1;i<CameraViews::names.size();++i){
        views.change(c,"perspective",CameraViews::names[i],62);
        auto vp=clipCorrection()*editorVp(960,640,vec3(c.position),vec3(c.target()),vec3(c.up()),c.orthoHalfHeight,62,true);
        auto p=vp*Vec4{c.target()[0],c.target()[1],c.target()[2],1};check(std::abs(p.x/p.w)<1e-5f&&std::abs(p.y/p.w)<1e-5f&&p.z/p.w>0&&p.z/p.w<1,"axial target at center");
        const auto u=lightingUniform(vp,vec3(c.position),{-.4f,-.32f,1},1024,false,true,gridPlane(CameraViews::names[i]),true);check(u.gridOptions.x==float(gridPlane(CameraViews::names[i]))&&u.gridOptions.y==1&&u.forwardSky.w==0,"orthographic lighting flags");
        auto p2=vp*Vec4{c.target()[0]+c.up()[0]*10,c.target()[1]+c.up()[1]*10,c.target()[2]+c.up()[2]*10,1};check(p2.y/p2.w<p.y/p.w,"Vulkan positive viewport Y matches editor");
        views.change(c,CameraViews::names[i],"perspective",62);check(c.position==initial.position&&c.yaw==initial.yaw&&c.pitch==initial.pitch&&c.distance==initial.distance,"perspective exact restore");
    }
    check(gridPlane("top")==0&&gridPlane("left")==1&&gridPlane("front")==2,"grid planes");
    PreviewOverlay overlay;overlay.begin(800,600,96);overlay.rect(0,0,40,30,{1,0,0,1});check(overlay.data().size()==6&&overlay.data()[0].xy==stratum::editor::ScreenPoint{-1,1},"canonical overlay top left");check(overlay.data()[0].rgba==stratum::editor::OverlayColor{1,0,0,1},"overlay color");overlay.line({10,10},{20,20},2,{1,1,1,1});overlay.text({12,12},"VULKAN",{1,1,1,1});check(overlay.triangleCount()>4,"shared overlay geometry");overlay.begin(960,640,144);check(overlay.data().empty()&&overlay.scale()==1.5f,"overlay frame reset and DPI");
    std::cout<<"PASS Vulkan editor projection, eight camera states, grid plane, overlay geometry/DPI\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
