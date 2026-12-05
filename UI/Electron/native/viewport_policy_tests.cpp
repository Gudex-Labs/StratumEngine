#include "viewport_extent.hpp"
#include "overlay_batch.hpp"
#include "editor_camera.hpp"
#include "viewport_input_queue.hpp"
#include <iostream>
#include <stdexcept>
#include <limits>

using namespace stratum::editor;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
int main(){try{
    struct TestBatch : OverlayBatch {using OverlayBatch::vertices_;};
    TestBatch batch;batch.begin(800,600,144);
    check(batch.scale()==1.5f&&batch.width()==800&&batch.height()==600,"Overlay extent/DPI");
    batch.triangle({0,0},{800,0},{0,600},{1,0,0,1});
    check(batch.triangleCount()==1&&batch.vertices_[0].xy==ScreenPoint{-1,1}&&batch.vertices_[2].xy==ScreenPoint{-1,-1},"Canonical overlay clip coordinates");
    batch.rect(0,0,10,10,{1,1,1,1});batch.line({0,0},{30,0},2,{1,1,1,1});
    check(batch.triangleCount()==5,"Overlay geometry independent of GL");
    batch.begin(100,100,96);check(batch.triangleCount()==0,"Overlay frame reset");

    check(nativeExtent(1920,1080,1)==std::array<std::uint32_t,2>{1920,1080},"Full HD at native scale");
    check(nativeExtent(3840,2160,1)==std::array<std::uint32_t,2>{3840,2160},"UHD at native scale");
    check(nativeExtent(928,480,.5)==std::array<std::uint32_t,2>{464,240},"Half scale");
    check(nativeExtent(1920,1080,.75)==std::array<std::uint32_t,2>{1440,810},"75 percent scale");
    const auto capped=nativeExtent(4096,4096,1);
    check(std::uint64_t(capped[0])*capped[1]<=nativeMaxPixels&&capped[0]==capped[1],"Large viewport budget and aspect");
    check(nativeExtent(0,100,1)==std::array<std::uint32_t,2>{},"Zero extent");
    check(nativeExtent(100,100,.9)==std::array<std::uint32_t,2>{},"Reject invalid scale");
    ViewportInputQueue queue;
    queue.push({InputKind::press,MouseButton::right});
    for(int i=0;i<1000;++i)check(queue.push({InputKind::relative,MouseButton::none,2,-1}),"Coalesced raw deltas");
    queue.push({InputKind::release,MouseButton::right,50,60});
    auto events=queue.take();
    check(events.size()==3&&events[0].kind==InputKind::press&&events[1].x==2000&&events[1].y==-1000&&events[2].kind==InputKind::release,"Ordered input with exact relative sum");
    queue.push({InputKind::move,MouseButton::none,1,2});queue.push({InputKind::move,MouseButton::none,3,4});
    queue.push({InputKind::keyDown,MouseButton::none,0,0,65});queue.push({InputKind::move,MouseButton::none,5,6});
    events=queue.take();check(events.size()==3&&events[0].x==3&&events[2].x==5,"Absolute motion coalescing preserves keyboard boundary");
    queue.push({InputKind::relative,MouseButton::none,std::numeric_limits<int>::max(),std::numeric_limits<int>::min()});
    queue.push({InputKind::relative,MouseButton::none,1,-1});events=queue.take();
    check(events[0].x==std::numeric_limits<int>::max()&&events[0].y==std::numeric_limits<int>::min(),"No signed overflow");
    for(int i=0;i<256;++i)check(queue.push({InputKind::keyDown,MouseButton::none,0,0,i}),"Fill queue");
    check(!queue.push({InputKind::release,MouseButton::left}),"Overflow fails closed");
    check(!queue.push({InputKind::press,MouseButton::left}),"Discard ambiguous remainder");
    events=queue.take();check(events.size()==1&&events[0].kind==InputKind::cancel&&queue.overflows()==1,"Cancellation survives overflow");
    check(queue.push({InputKind::press,MouseButton::left})&&queue.take().size()==1,"Recovery next batch");
    queue.push({InputKind::press,MouseButton::left,10,10});
    queue.push({InputKind::keyDown,MouseButton::none,0,0,'W'});
    queue.cancelPending();
    queue.push({InputKind::press,MouseButton::left,20,20});
    events=queue.take();check(events.size()==2&&events[0].kind==InputKind::cancel&&events[1].x==20,"Focus loss discards old press, preserves new click");
    const auto close=[](EditorCamera::Vec a,EditorCamera::Vec b,float eps=.03f){
        return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2])<eps;
    };
    EditorCamera camera;
    const auto originalEye=camera.position;
    camera.rotate(150,-90,false);
    check(camera.position==originalEye,"Free look preserves the eye exactly");
    const auto pivot=camera.target();const auto distance=camera.distance;
    for(int i=0;i<100;++i)camera.rotate(19,-7,true);
    check(close(camera.target(),pivot)&&camera.distance==distance,"Orbit preserves pivot and radius");
    check(std::abs(camera.pitch)<=EditorCamera::maxPitch,"Pitch limit");
    camera.dolly(-120,false);check(close(camera.target(),pivot)&&camera.distance<distance,"Dolly preserves pivot");
    camera=EditorCamera{};const auto fovEye=camera.position;
    camera.wheel(120,2,false);check(std::abs(std::hypot(camera.position[0]-fovEye[0],camera.position[1]-fovEye[1],camera.position[2]-fovEye[2])-150)<.01f,"Wheel flies forward in perspective");
    const auto orthoEye=camera.position;const auto half=camera.orthoHalfHeight;
    camera.wheel(120,1,true);check(camera.position==orthoEye&&camera.orthoHalfHeight<half,"Ortho wheel changes scale only");
    EditorCamera at30,at60,at120;
    for(int i=0;i<30;++i)at30.fly(1,1,0,1.f/30,300,false);
    for(int i=0;i<60;++i)at60.fly(1,1,0,1.f/60,300,false);
    for(int i=0;i<120;++i)at120.fly(1,1,0,1.f/120,300,false);
    check(close(at30.position,at60.position)&&close(at60.position,at120.position),"FPS-independent flight");
    check(std::abs(std::hypot(at30.position[0]-originalEye[0],at30.position[1]-originalEye[1],at30.position[2]-originalEye[2])-300)<.03f,"Normalized diagonal input");
    const auto center=at60.target();at60.axis(EditorCamera::pi,EditorCamera::pi/2);
    const auto right=at60.right(),up=at60.up(),out=at60.outward();
    const auto dot=[](auto a,auto b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
    check(close(at60.target(),center)&&std::abs(dot(right,up))<1e-5&&std::abs(dot(up,out))<1e-5,"Axial basis and pivot");
    CameraViews views;EditorCamera active;
    const auto perspective=active;
    const std::array<EditorCamera::Vec,6> outwardAxes{{{0,0,1},{0,0,-1},{-1,0,0},{1,0,0},{0,1,0},{0,-1,0}}};
    std::string_view current="perspective";
    for(size_t i=0;i<outwardAxes.size();++i){
        const auto next=CameraViews::names[i+2];views.change(active,current,next,51);
        check(active.outward()==outwardAxes[i],"Exact cardinal axes");
        check(dot(active.right(),active.up())==0&&dot(active.outward(),active.up())==0,"Orthonormal cardinal axes");
        current=next;
    }
    views.change(active,current,"top",51);
    active.pan(30,-15,720,true,51);active.zoomAt(120,.65f,-.4f,16.f/9);
    const auto top=active;
    views.change(active,"top","perspective",51);
    check(active.position==perspective.position&&active.distance==perspective.distance&&active.yaw==perspective.yaw&&active.pitch==perspective.pitch,"Perspective restores exact state");
    views.change(active,"perspective","top",51);
    check(active.position==top.position&&active.orthoHalfHeight==top.orthoHalfHeight,"Each axial view remembers pan and zoom");
    const auto atCursor=[](const EditorCamera& c,float x,float y,float aspect){
        return EditorCamera::add(EditorCamera::add(c.target(),c.right(),x*aspect*c.orthoHalfHeight),c.up(),y*c.orthoHalfHeight);
    };
    for(const auto name:CameraViews::names){
        if(name=="perspective")continue;
        EditorCamera c;CameraViews::align(c,name);
        const auto anchor=atCursor(c,.7f,-.55f,1.7f);
        for(int i=0;i<60;++i){check(c.zoomAt(120,.7f,-.55f,1.7f),"Cursor zoom in");check(close(anchor,atCursor(c,.7f,-.55f,1.7f)),"Anchor survives zoom in and minimum clamp");}
        for(int i=0;i<60;++i){check(c.zoomAt(-120,.7f,-.55f,1.7f),"Cursor zoom out");check(close(anchor,atCursor(c,.7f,-.55f,1.7f)),"Anchor survives zoom out and maximum clamp");}
        check(c.orthoHalfHeight==5000,"Maximum ortho zoom");
    }
    const EditorCamera::Vec lo{-200,-20,20},hi{600,180,500},mid{200,80,260};
    for(const bool ortho:{false,true})for(const float aspect:{.5f,1.f,2.f})for(const float fov:{25.f,51.f,100.f}){
        EditorCamera c;if(ortho)CameraViews::align(c,"front");
        const auto fit=c.framed(lo,hi,aspect,fov,ortho);check(fit.has_value(),"Valid focus fit");
        check(close(fit->target(),mid)&&fit->outward()==c.outward(),"Frame center without changing orientation");
        for(unsigned i=0;i<8;++i){
            const EditorCamera::Vec v{i&1?hi[0]:lo[0],i&2?hi[1]:lo[1],i&4?hi[2]:lo[2]};
            const auto rel=EditorCamera::add(v,fit->position,-1);
            const float depth=-dot(rel,fit->outward()),half=ortho?fit->orthoHalfHeight:depth*std::tan(fov*EditorCamera::pi/360);
            check(depth>=5&&depth<=(ortho?7000:8500),"Bounds inside clip planes");
            check(std::abs(dot(rel,fit->right()))<=half*aspect&&std::abs(dot(rel,fit->up()))<=half,"All 8 bounds corners fit");
        }
    }
    check(!active.framed({-90000,-90000,-90000},{90000,90000,90000},1,51,true),"Reject unsupported focus rather than clip silently");
    check(!active.framed(hi,lo,1,51,false),"Reject inverted bounds");
    CameraFocus animation;EditorCamera c;auto destination=*c.framed(lo,hi,1.7f,51,false);
    animation.begin(c,destination);check(animation.tick(c,.1f)&&animation.active&&c.position!=destination.position,"Animated midpoint");
    animation.tick(c,.1f);check(!animation.active&&c.position==destination.position,"Exact animation endpoint");
    animation.begin(c,perspective);animation.tick(c,.05f);animation.cancel();const auto cancelled=c.position;
    check(!animation.tick(c,.1f)&&c.position==cancelled,"Manual interruption preserves position");
    std::cout<<"PASS viewport extent, input queue and native camera\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
