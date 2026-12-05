#include "native_viewport.hpp"
#include <iostream>
#include <stdexcept>

using namespace stratum::editor;
using Json=nlohmann::json;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct TestInput {
    ViewportInputQueue queue;
    void relative(bool) noexcept {}
    void cancel() noexcept {queue.push({InputKind::cancel});}
    auto take() noexcept {return queue.take();}
};
struct TestSurface {
    TestInput events;
    uint32_t w=600,h=360,d=96;
    uint32_t width()const noexcept{return w;}
    uint32_t height()const noexcept{return h;}
    uint32_t dpi()const noexcept{return d;}
    bool usable()const noexcept{return true;}
    TestInput& input()noexcept{return events;}
};
int main(){try{
    NativeViewport view;TestSurface surface;
    Json settings={{"modal",false},{"popup",false},{"projection","perspective"},{"fov",51.f},
        {"selection",Json::array()},{"tool","select"},{"space","world"},{"snap",0.f},
        {"brushMode","object"},{"brushIndex",0u},{"speed",1.f},{"showStats",true},{"reset",0u},{"focusRequest",0u}};
    Json frame={{"width",600},{"height",360},{"viewport",Json::object()}};
    unsigned worldCalls=0;uint64_t picked=42;std::string rectangleMode;std::vector<uint64_t> outlined;unsigned outlineCalls=0,begins=0,updates=0,commits=0,cancels=0;Json lastBegin,lastUpdate;
    const auto world=[&](std::string_view cmd,const Json& args)->Json{
        ++worldCalls;
        if(cmd=="pick")return picked;
        if(cmd=="gizmo"&&args.at("tool")=="rotate")return {{"width",600},{"height",360},{"axes",Json::array({{{"axis",2},{"from",{300,180}},{"to",{370,180}},{"ring",{{370,180},{300,110},{230,180},{300,250},{370,180}}}}})}};
        if(cmd=="gizmoAngle")return 45.f;
        if(cmd=="gizmoFactor")return 1.25f;
        if(cmd=="gizmo"&&args.at("tool")=="scale")return {{"width",600},{"height",360},{"uniform",{300,180}},{"axes",Json::array({{{"axis",0},{"from",{300,180}},{"to",{366,180}},{"ring",Json::array()}}})}};
        if(cmd=="gizmo")return {{"width",600},{"height",360},{"axes",Json::array({{{"axis",0},{"from",{300,180}},{"to",{366,180}},{"ring",Json::array()}}})},{"planes",Json::array({{{"axis",3},{"points",{{320,160},{335,160},{335,145},{320,145}}}}})}};
        if(cmd=="gizmoBegin"){++begins;lastBegin=args;return true;}
        if(cmd=="gizmoUpdate"){++updates;lastUpdate=args;return true;}
        if(cmd=="gizmoCommit"){++commits;return Json::object();}
        if(cmd=="gizmoCancel"){++cancels;return Json::object();}
        if(cmd=="rectangleSelect"){rectangleMode=args.at("mode").get<std::string>();return Json::array({42,43});}
        if(cmd=="selectionOutlines"){
            ++outlineCalls;outlined=args.at("ids").get<std::vector<uint64_t>>();Json outlines=Json::array();
            for(auto id:outlined)outlines.push_back({{"id",id},{"edges",{{{200,200},{240,200}},{{240,200},{240,240}}}}});
            return {{"outlines",outlines},{"limited",false}};
        }
        if(cmd=="focusBounds")return {{"min",{-100,-100,-100}},{"max",{100,100,100}}};
        return nullptr;
    };
    view.configure(settings,surface,600.f/360.f,world);view.updateView(frame);
    const auto tick=[&](){return view.handle(surface,.016f,world);};
    auto& queue=surface.events.queue;
    // Model synthesized WM_MOUSEMOVE after each presentation. The old loop
    // invalidated every frame and could not settle while paused.
    unsigned frames=1;
    for(int i=0;i<120;++i){queue.push({InputKind::move,MouseButton::none,100+i,100});if(tick())++frames;}
    check(frames==1,"Idle pointer events must not schedule extra frames");
    queue.push({InputKind::leave});queue.push({InputKind::cancel});queue.push({InputKind::keyUp,MouseButton::none,0,0,'W'});
    check(!tick()&&worldCalls==0,"Idle leave/cancel/key-up do not redraw or query World");
    queue.push({InputKind::press,MouseButton::right,100,100});check(tick(),"Look drag begins");
    queue.push({InputKind::relative,MouseButton::none,20,-10});check(tick(),"Relative look redraws");
    queue.push({InputKind::keyDown,MouseButton::none,0,0,'W'});check(tick()&&tick(),"Held fly key redraws without new events");
    queue.push({InputKind::release,MouseButton::right,100,100});check(tick()&&!tick(),"Release ends continuous redraw");
    queue.push({InputKind::wheel,MouseButton::none,100,100,120});check(tick()&&!tick(),"Wheel redraws once");
    view.updateView(frame);
    queue.push({InputKind::press,MouseButton::left,100,100});queue.push({InputKind::release,MouseButton::left,100,100});
    check(tick()&&!tick(),"Click selection redraws once");
    auto events=view.takeEvents();check(events.size()==1&&events[0].at("value")==Json::array({42}),"Selection delivered");
    view.cancelInteraction(surface,world);tick();
    check(view.selection()==std::vector<uint64_t>{42}&&view.takeEvents().empty(),"Focus loss preserves selection and generates no deselect event");
    picked=44;
    queue.push({InputKind::press,MouseButton::left,110,110});queue.push({InputKind::release,MouseButton::left,110,110});
    check(tick()&&view.selection()==std::vector<uint64_t>{44},"Next click works after focus loss");view.takeEvents();
    picked=0;
    queue.push({InputKind::press,MouseButton::left,100,100});queue.push({InputKind::move,MouseButton::none,140,140});queue.push({InputKind::release,MouseButton::left,140,140});
    check(tick()&&!tick(),"Marquee completed within a single batch redraws once");
    events=view.takeEvents();check(events.size()==1&&events[0].at("value")==Json::array({42,43}),"Marquee delivered");
    check(rectangleMode=="contain","Left-to-right marquee contains geometry");
    queue.push({InputKind::press,MouseButton::left,140,140});queue.push({InputKind::move,MouseButton::none,100,100});queue.push({InputKind::release,MouseButton::left,100,100});
    check(tick()&&!tick()&&rectangleMode=="touch","Right-to-left marquee crosses geometry");view.takeEvents();
    OverlayBatch batch;view.compose(batch,surface,Json::object(),60,world);
    check(outlined==std::vector<uint64_t>({42,43})&&outlineCalls==1,"All selections submitted in one outline query");
    const auto triangles=batch.triangleCount();view.compose(batch,surface,Json::object(),60,world);
    check(triangles==batch.triangleCount()&&outlineCalls==1,"Static contours cached");
    view.invalidateWorld();view.compose(batch,surface,Json::object(),60,world);check(outlineCalls==2,"World edit invalidates cached contours");
    queue.push({InputKind::keyDown,MouseButton::none,0,0,'F'});check(tick(),"Focus animation starts");
    unsigned animationFrames=1;for(int i=0;i<30;++i)if(tick())++animationFrames;
    check(animationFrames>=10&&!tick(),"Focus completes and becomes idle");
    queue.push({InputKind::keyDown,MouseButton::none,0,0,'W'});check(tick()&&!tick(),"Tool switch redraws once");
    struct InspectBatch:OverlayBatch{size_t yellow()const{size_t count=0;for(const auto& v:vertices_)if(v.rgba[0]==1&&v.rgba[1]==.84f&&v.rgba[2]==.20f)++count;return count;}} gizmoBatch;
    view.compose(gizmoBatch,surface,Json::object(),60,world);check(gizmoBatch.yellow()==0,"Initial gizmo not hovered");
    queue.push({InputKind::move,MouseButton::none,366,180});check(tick(),"Axis hover redraws once");view.compose(gizmoBatch,surface,Json::object(),60,world);check(gizmoBatch.yellow()>0,"Hover uses yellow axis highlight");
    for(int i=0;i<20;++i){queue.push({InputKind::move,MouseButton::none,365,180});check(!tick(),"Same hover target does not redraw");}
    queue.push({InputKind::leave});check(tick()&&!tick(),"Leave clears highlight once");view.compose(gizmoBatch,surface,Json::object(),60,world);check(gizmoBatch.yellow()==0,"Leave removes yellow");
    queue.push({InputKind::press,MouseButton::left,328,152});check(tick()&&begins==1&&lastBegin.at("axis")==3,"Plane hit starts planar gesture");
    queue.push({InputKind::move,MouseButton::none,348,162});check(tick()&&updates==1&&lastUpdate.at("delta")==Json::array({20,10}),"Plane movement cumulative delta");
    queue.push({InputKind::move,MouseButton::none,348,162});check(!tick()&&updates==1,"Identical motion skipped");
    queue.push({InputKind::release,MouseButton::left,348,162});check(tick()&&commits==1&&updates==1,"Release commits once without repeated update");
    view.compose(gizmoBatch,surface,Json::object(),60,world);
    queue.push({InputKind::press,MouseButton::left,366,180});check(tick()&&begins==2&&lastBegin.at("axis")==0,"Axis arrow hit");surface.w=601;check(tick()&&cancels==1,"Resize cancels fixed-camera gesture");
    surface.w=600;settings["tool"]="rotate";settings["selection"]={42,43};settings["snap"]=50.f;settings["rotationStep"]=30.f;
    view.configure(settings,surface,600.f/360.f,world);view.updateView(frame);tick();view.compose(gizmoBatch,surface,Json::object(),60,world);
    queue.push({InputKind::move,MouseButton::none,300,110});check(tick(),"Rotation ring hover redraws");view.compose(gizmoBatch,surface,Json::object(),60,world);check(gizmoBatch.yellow()>0,"Rotation ring yellow hover");
    queue.push({InputKind::move,MouseButton::none,301,110});check(!tick(),"Same rotation ring hover idle");
    queue.push({InputKind::press,MouseButton::left,300,110});check(tick()&&begins==3&&lastBegin.at("axis")==2&&lastBegin.at("snap")==30.f,"Rotation ring picks and uses degree step not cm");
    queue.push({InputKind::move,MouseButton::none,230,180});check(tick()&&updates==2,"Rotation drag updates World");view.compose(gizmoBatch,surface,Json::object(),60,world);check(gizmoBatch.yellow()>0,"Rotation sector and angle overlay");
    queue.push({InputKind::keyDown,MouseButton::none,0,0,0x1b});check(tick()&&cancels==2,"Escape cancels rotation");
    settings["tool"]="scale";settings["scaleStep"]=25.f;
    view.configure(settings,surface,600.f/360.f,world);view.updateView(frame);tick();view.compose(gizmoBatch,surface,Json::object(),60,world);
    queue.push({InputKind::move,MouseButton::none,300,180});check(tick(),"Uniform scale hover redraws");view.compose(gizmoBatch,surface,Json::object(),60,world);check(gizmoBatch.yellow()>0,"Uniform handle highlight");
    queue.push({InputKind::move,MouseButton::none,301,180});check(!tick(),"Same uniform hover idle");
    queue.push({InputKind::press,MouseButton::left,300,180});check(tick()&&begins==4&&lastBegin.at("axis")==3&&lastBegin.at("ids")==Json::array({42,43})&&std::abs(lastBegin.at("snap").get<float>()-.25f)<.001f,"Uniform scale forwards all selected IDs and percentage snap");
    queue.push({InputKind::move,MouseButton::none,320,180});check(tick()&&updates==3,"Uniform scale gesture updates World");view.compose(gizmoBatch,surface,Json::object(),60,world);
    queue.push({InputKind::release,MouseButton::left,320,180});check(tick()&&commits==2,"Group scale commits once");
    view.takeEvents();
    queue.push({InputKind::keyDown,MouseButton::none,0,0,'G'});tick();
    events=view.takeEvents();check(events.size()==1&&events[0].at("value")=="gameView","G emits game view command");
    settings["gameView"]=true;view.configure(settings,surface,600.f/360.f,world);view.updateView(frame);tick();
    view.compose(gizmoBatch,surface,Json::object(),60,world);check(gizmoBatch.triangleCount()==0,"Game View hides all editor overlays");
    const auto beforeGameClick=worldCalls;
    queue.push({InputKind::press,MouseButton::left,300,180});queue.push({InputKind::release,MouseButton::left,300,180});tick();
    check(worldCalls==beforeGameClick&&begins==4,"Game View prevents hidden editing");
    settings["gameView"]=false;view.configure(settings,surface,600.f/360.f,world);view.updateView(frame);tick();
    view.compose(gizmoBatch,surface,Json::object(),60,world);check(gizmoBatch.triangleCount()>0&&outlined==std::vector<uint64_t>({42,43}),"Game View restores selected overlays");
    std::cout<<"PASS idle input, camera, click/marquee, focus, hover, plane and axis drag, resize cancellation\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
