#pragma once

#include "overlay_batch.hpp"
#include "viewport_input_queue.hpp"
#include <json.hpp>
#include "editor_camera.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace stratum::editor {
class NativeViewport {
    using Json=nlohmann::json;
    using Vec=std::array<float,3>;
    // Input queue uses stable Win32-compatible key codes, independent of the window host.
    static constexpr int keyShift=0x10,keyEscape=0x1b,keyDelete=0x2e;
    enum class Drag {none,look,orbit,pan,dolly,gizmo,marquee};
    EditorCamera camera_;
    CameraViews cameras_;
    CameraFocus focusMotion_;
    float focusNotice_{};

    std::string projection_="perspective",tool_="select",space_="world",brushMode_="object";
    std::vector<uint64_t> selection_,lastUiSelection_;
    Json view_,gizmo_,brushOutline_,bounds_,overlayKey_,rotationRings_;
    Json presentedCamera_; // Immutable snapshot of the last successful swap.
    Json events_=Json::array();
    std::array<bool,256> keys_{};
    ScreenPoint absolute_{},start_{},marqueeEnd_{};
    MouseButton held_{};
    Drag drag_{};
    float fov_=51,speed_=1,uiSpeed_=1,snap_=0,rotationStep_=15,rotationAngle_=0,scaleStep_=.1f,scaleFactor_=1.f;
    bool rotationBlocked_=false;
    unsigned brushIndex_{},refresh_{},focusRequest_{};
    uint64_t worldVersion_{};
    int activeAxis_=-1,hoverAxis_=-1;
    bool pointerInside_=false;
    ScreenPoint dragRatio_{1,1},dragOrigin_{},lastDelta_{};
    uint32_t dragWidth_{},dragHeight_{},dragDpi_{};
    bool gameView_=false,showStats_=true,modal_=false,popup_=false,marqueeAdd_=false;

    Vec outward() const noexcept {return camera_.outward();}
    Vec right() const noexcept {return camera_.right();}
    Vec up() const noexcept {return camera_.up();}
    bool ortho() const noexcept {return projection_!="perspective";}
    bool axial() const noexcept {return ortho()&&projection_!="ortho";}
    uint64_t selected() const noexcept {return selection_.empty()?0:selection_.back();}
    std::string_view effectiveSpace() const noexcept {return tool_=="scale"?std::string_view{"local"}:std::string_view{space_};}

    float aspect(const auto& surface) const noexcept {
        if(!surface.width()||!surface.height())return 1.f;
        return static_cast<float>(surface.width())/surface.height();
    }
    float renderedAspect(const auto& surface) const {
        return view_.is_null()?aspect(surface):view_.at("width").get<float>()/view_.at("height").get<float>();
    }
    template<class World> void focusSelected(const auto& surface,float frameAspect,World&& world) {
        if(selection_.empty()||!surface.width()||!surface.height())return;
        focusMotion_.cancel();focusNotice_=0;
        try {
            const auto bounds=world("focusBounds",{{"ids",selection_}});
            if(!bounds.is_null())if(const auto next=camera_.framed(bounds.at("min").template get<Vec>(),bounds.at("max").template get<Vec>(),frameAspect,fov_,ortho())) {
                focusMotion_.begin(camera_,*next);return;
            }
        } catch(const std::exception&) { /* stale selection or closed world */ }
        focusNotice_=3;
    }
    void motion(float x,float y,float height) noexcept {
        if(drag_==Drag::pan)camera_.pan(x,y,height,ortho(),fov_);
        else if(drag_==Drag::dolly)camera_.dolly((y-x)*2,ortho());
        else if(drag_==Drag::orbit||drag_==Drag::look)camera_.rotate(x,y,drag_==Drag::orbit);
    }
    bool fly(float dt) noexcept {
        if(drag_!=Drag::look&&!(axial()&&drag_==Drag::pan&&held_==MouseButton::right))return false;
        const auto sign=[&](int a,int b){return static_cast<float>(keys_[a])-static_cast<float>(keys_[b]);};
        return camera_.fly(sign('W','S'),sign('D','A'),sign('E','Q'),dt,(keys_[keyShift]?1000.f:300.f)*speed_,axial());
    }
    void adjustSpeed(int delta) {
        constexpr std::array<float,5> speeds{.25f,.5f,1,2,4};
        const auto current=std::ranges::find(speeds,speed_);
        const auto index=std::clamp(static_cast<int>(current-speeds.begin())+(delta>0?1:-1),0,4);
        const auto next=speeds[static_cast<size_t>(index)];
        if(next!=speed_){speed_=next;event("cameraSpeed",speed_);}
    }
    void event(std::string_view kind,Json value=nullptr) {
        if(events_.size()<64)events_.push_back({{"kind",kind},{"value",std::move(value)}});
    }
    ScreenPoint pixel(ScreenPoint point,const auto& surface) const {
        return {point[0]*view_.at("width").get<float>()/surface.width(),
                point[1]*view_.at("height").get<float>()/surface.height()};
    }
    static float segmentDistance(ScreenPoint p,ScreenPoint a,ScreenPoint b) noexcept {
        const auto x=b[0]-a[0],y=b[1]-a[1];
        const auto length=x*x+y*y;
        const auto t=length>0?std::clamp(((p[0]-a[0])*x+(p[1]-a[1])*y)/length,0.f,1.f):0.f;
        return std::hypot(p[0]-a[0]-t*x,p[1]-a[1]-t*y);
    }
    float gizmoScale(const auto& surface) const {
        return std::clamp(view_.at("height").get<float>()/std::max(1u,surface.height())*surface.dpi()/96.f,.125f,4.f);
    }
    static bool insideQuad(ScreenPoint p,const std::array<ScreenPoint,4>& points) noexcept {
        bool positive=false,negative=false;
        for(size_t i=0;i<4;++i){const auto& a=points[i];const auto& b=points[(i+1)%4];
            const float c=(b[0]-a[0])*(p[1]-a[1])-(b[1]-a[1])*(p[0]-a[0]);positive|=c>0;negative|=c<0;}
        return !(positive&&negative);
    }
    int hitAxis(ScreenPoint point,const auto& surface) const {
        if(gizmo_.is_null())return -1;
        const auto map=[&](const Json& value){
            auto p=value.get<ScreenPoint>();
            return ScreenPoint{p[0]*surface.width()/gizmo_.at("width").get<float>(),
                               p[1]*surface.height()/gizmo_.at("height").get<float>()};
        };
        const float dpi=surface.dpi()/96.f;
        if(tool_=="scale"&&gizmo_.contains("uniform")&&!gizmo_.at("uniform").is_null()){
            const auto center=map(gizmo_.at("uniform"));
            if(std::abs(point[0]-center[0])<=7*dpi&&std::abs(point[1]-center[1])<=7*dpi)return 3;
        }
        // Planar handles have priority only inside their visible polygon.
        if(tool_=="translate"&&gizmo_.contains("planes"))for(const auto& item:gizmo_.at("planes")){
            std::array<ScreenPoint,4> points{};
            for(size_t i=0;i<4;++i)points[i]=map(item.at("points").at(i));
            if(insideQuad(point,points))return item.at("axis").get<int>();
        }
        float nearest=(tool_=="translate"?6.f:8.f)*dpi;
        int axis=-1;
        for(const auto& item:gizmo_.at("axes")) {
            const auto segment=[&](const Json& a,const Json& b){
                const auto distance=segmentDistance(point,map(a),map(b));
                if(distance<nearest){nearest=distance;axis=item.at("axis").get<int>();}
            };
            const auto& ring=item.at("ring");
            if(ring.empty()) {
                const auto end=map(item.at("to"));
                const auto distance=std::hypot(point[0]-end[0],point[1]-end[1]);
                if(distance<nearest){nearest=distance;axis=item.at("axis").get<int>();}
                if(tool_=="translate"||tool_=="scale"){
                    const auto from=map(item.at("from"));
                    const float dx=end[0]-from[0],dy=end[1]-from[1],length=std::hypot(dx,dy);
                    if(length>8*dpi){const float f=std::min(.4f,8*dpi/length);const ScreenPoint begin{from[0]+f*dx,from[1]+f*dy};
                        const auto d=segmentDistance(point,begin,end);if(d<nearest){nearest=d;axis=item.at("axis").get<int>();}}
                }else if(distance>8*dpi)segment(item.at("from"),item.at("to"));
            } else for(size_t i=1;i<ring.size();++i)segment(ring[i-1],ring[i]);
        }
        return axis;
    }
    template<class World> void finish(bool cancel,auto& input,World&& world) {
        const auto before=std::exchange(drag_,Drag::none);
        held_=MouseButton::none;activeAxis_=-1;hoverAxis_=-1;rotationRings_=nullptr;rotationAngle_=0;scaleFactor_=1.f;rotationBlocked_=false;
        keys_.fill(false);input.relative(false);
        if(before==Drag::gizmo){++worldVersion_;event("level",world(cancel?"gizmoCancel":"gizmoCommit",Json::object()));}
        if(before==Drag::marquee&&!cancel) {
            const auto& a=start_;const auto& b=marqueeEnd_;
            if(std::hypot(a[0]-b[0],a[1]-b[1])>=5) {
                try {
                    const auto ids=world("rectangleSelect",{{"view",view_},{"mode",a[0]<=b[0]?"contain":"touch"},{"box",{
                        std::min(a[0],b[0]),std::min(a[1],b[1]),std::max(a[0],b[0]),std::max(a[1],b[1])}}});
                    if(!marqueeAdd_)selection_.clear();
                    for(const uint64_t id:ids)if(std::ranges::find(selection_,id)==selection_.end())selection_.push_back(id);
                } catch(const std::exception&) { /* Preserve selection on a rejected/budget-limited query. */ }
            } else if(!marqueeAdd_)selection_.clear();
            event("selection",selection_);gizmo_=nullptr;
        }
    }

    template<class World> void updateDragPoint(ScreenPoint point,const auto& surface,World&& world) {
        if(!surface.width()||!surface.height()||view_.is_null())return;
        if(drag_==Drag::gizmo) {
            const ScreenPoint delta{(point[0]-dragOrigin_[0])*dragRatio_[0],(point[1]-dragOrigin_[1])*dragRatio_[1]};
            if(delta==lastDelta_)return;
            lastDelta_=delta;
            const auto result=world("gizmoUpdate",{{"delta",delta}});
            if(result!=false)++worldVersion_;
            if(tool_=="rotate"||tool_=="scale"){
                const bool blocked=result==false;
                if(rotationBlocked_!=blocked){rotationBlocked_=blocked;++worldVersion_;}
                if(!blocked){const auto value=world(tool_=="rotate"?"gizmoAngle":"gizmoFactor",Json::object());if(value.is_number()){if(tool_=="rotate")rotationAngle_=value.template get<float>();else scaleFactor_=value.template get<float>();}}
            }
        } else if(drag_==Drag::marquee) {
            const auto at=pixel(point,surface);
            marqueeEnd_={std::clamp(at[0],0.f,view_.at("width").get<float>()),
                         std::clamp(at[1],0.f,view_.at("height").get<float>())};
        }
    }
public:
    // Shared controller can be seeded by an isolated backend diagnostic before first input.
    void seedCamera(const EditorCamera& camera) noexcept {camera_=camera;cameras_=CameraViews{};CameraViews::align(camera_,projection_);focusMotion_.cancel();}
    template<class World> void cancelInteraction(auto& surface,World&& world) {
        focusMotion_.cancel();pointerInside_=false;gizmo_=nullptr;overlayKey_=nullptr;
        finish(true,surface.input(),world);
        surface.input().cancel();
    }
    template<class World> void configure(const Json& settings,auto& surface,float frameAspect,World&& world) {
        const bool nextModal=settings.at("modal").get<bool>(),nextPopup=settings.at("popup").get<bool>();
        if((nextModal&&!modal_)||(nextPopup&&!popup_))cancelInteraction(surface,world);
        const bool nextGameView=settings.value("gameView",false);
        if(nextGameView!=gameView_){cancelInteraction(surface,world);hoverAxis_=-1;gameView_=nextGameView;}
        const auto nextFov=settings.at("fov").get<float>();
        if(nextFov!=fov_)cancelInteraction(surface,world);
        fov_=nextFov;
        const auto next=settings.at("projection").get<std::string>();
        if(next!=projection_) {
            cancelInteraction(surface,world);
            cameras_.change(camera_,projection_,next,fov_);
            projection_=next;
        }
        const auto ui=settings.at("selection").get<std::vector<uint64_t>>();
        const auto tool=settings.at("tool").get<std::string>();
        if(ui!=lastUiSelection_) {
            if(ui!=selection_)cancelInteraction(surface,world);
            lastUiSelection_=ui;selection_=ui;
        }
        const float requestedRotation=settings.value("rotationStep",15.f);
        const float nextRotation=std::isfinite(requestedRotation)?std::clamp(requestedRotation,1.f,90.f):15.f;
        const float requestedScale=settings.value("scaleStep",10.f);
        const float nextScale=std::isfinite(requestedScale)?std::clamp(requestedScale,1.f,100.f)/100.f:.1f;
        if(tool!=tool_||settings.at("space").get<std::string>()!=space_||settings.at("snap").get<float>()!=snap_||nextRotation!=rotationStep_||nextScale!=scaleStep_)cancelInteraction(surface,world);
        tool_=tool;space_=settings.at("space").get<std::string>();snap_=settings.at("snap").get<float>();rotationStep_=nextRotation;scaleStep_=nextScale;
        brushMode_=settings.at("brushMode").get<std::string>();brushIndex_=settings.at("brushIndex").get<unsigned>();
        const auto nextSpeed=settings.at("speed").get<float>();
        if(nextSpeed!=uiSpeed_){uiSpeed_=nextSpeed;speed_=nextSpeed;}
        showStats_=settings.at("showStats").get<bool>();
        if(const auto refresh=settings.at("reset").get<unsigned>();refresh!=refresh_){
            cancelInteraction(surface,world);
            refresh_=refresh;camera_=EditorCamera{};CameraViews::align(camera_,projection_);
        }
        const auto focusRequest=settings.at("focusRequest").get<unsigned>();
        if(focusRequest!=focusRequest_&&!nextModal&&!nextPopup){
            cancelInteraction(surface,world);focusSelected(surface,frameAspect,world);
        }
        focusRequest_=focusRequest;
        modal_=nextModal;popup_=nextPopup;
    }

    void updateView(Json& frame) {
        frame["camera"]={{"eye",camera_.position},
                         {"target",camera_.target()},{"orthoHalfHeight",camera_.orthoHalfHeight}};
        frame["viewport"]["up"]=up();frame["ortho"]=ortho();view_=frame;
    }

    template<class World> bool handle(auto& surface,float dt,World&& world) {
        // A window message is not necessarily a visual change. In particular,
        // Win32 may synthesize WM_MOUSEMOVE after a resize or presentation.
        // Invalidating on every such message can keep a paused viewport busy.
        const auto beforeCamera=camera_;
        const auto beforeDrag=drag_;
        const auto beforeAxis=activeAxis_,beforeHover=hoverAxis_;
        const auto beforeWorld=worldVersion_;
        const auto beforeMarquee=marqueeEnd_;
        const auto beforeBrush=brushIndex_;
        const auto beforeFocus=focusMotion_.active;
        const bool beforeNotice=focusNotice_>0;
        bool changed=false;
        auto& input=surface.input();
        if(drag_==Drag::gizmo&&(dragWidth_!=surface.width()||dragHeight_!=surface.height()||dragDpi_!=surface.dpi()))finish(true,input,world);
        const auto pending=input.take();
        const std::vector<ViewportEvent> events(pending.begin(),pending.end());
        for(const auto& e:events) {
            if(e.kind==InputKind::cancel){pointerInside_=false;finish(true,input,world);continue;}
            if(e.kind==InputKind::leave){pointerInside_=false;hoverAxis_=-1;continue;}
            if(e.kind==InputKind::keyUp){keys_.at(e.value)=false;continue;}
            if(e.kind==InputKind::keyDown) {
                if(modal_||popup_){if(e.value==keyEscape)event("command","escape");continue;}
                keys_.at(e.value)=true;
                if(e.value==keyEscape){focusMotion_.cancel();finish(true,input,world);input.cancel();event("command","escape");}
                else if(e.ctrl&&drag_==Drag::none) {
                    if(e.value=='Z')event("command",e.shift?"redo":"undo");
                    if(e.value=='Y')event("command","redo");
                    if(e.value=='K')event("command","palette");
                    if(e.value=='S'&&!e.shift)event("command","save");
                    if(e.value=='D')event("command","duplicate");
                } else if(drag_==Drag::none) {
                    if(e.value=='G'){event("command","gameView");continue;}
                    if(e.value=='F')focusSelected(surface,renderedAspect(surface),world);
                    if(gameView_)continue;
                    if(e.value==keyDelete)event("command","delete");
                    const char* tool=e.value=='Q'?"select":e.value=='W'?"translate":e.value=='E'?"rotate":e.value=='R'?"scale":nullptr;
                    if(tool){if(tool_!=tool){changed=true;gizmo_=nullptr;hoverAxis_=-1;}tool_=tool;event("tool",tool_);}
                }
                continue;
            }
            if(e.kind==InputKind::release){
                if(e.button==held_){
                    changed=changed||drag_==Drag::marquee;
                    if(drag_==Drag::gizmo||drag_==Drag::marquee)
                        updateDragPoint({static_cast<float>(e.x),static_cast<float>(e.y)},surface,world);
                    finish(false,input,world);
                }
                continue;
            }
            if(!surface.usable()||view_.is_null()||!surface.width()||!surface.height())continue;
            const ScreenPoint point{static_cast<float>(e.x),static_cast<float>(e.y)};
            if(e.kind==InputKind::press&&drag_==Drag::none) {
                if(modal_||popup_){event("command","dismissPopup");continue;}
                focusMotion_.cancel();
                absolute_=point;pointerInside_=true;hoverAxis_=-1;
                if(e.alt&&e.button==MouseButton::right)drag_=Drag::dolly;
                else if(e.button==MouseButton::middle||(axial()&&(e.button==MouseButton::right||e.alt)))drag_=Drag::pan;
                else if(e.button==MouseButton::right)drag_=Drag::look;
                else if(e.button==MouseButton::left&&e.alt)drag_=Drag::orbit;
                if(drag_!=Drag::none) {
                    held_=e.button;
                    input.relative(drag_!=Drag::pan);
                    continue;
                }
                if(e.button!=MouseButton::left||gameView_)continue;
                const auto at=pixel(point,surface);
                if(at[0]<0||at[1]<0||at[0]>=view_.at("width").get<float>()||at[1]>=view_.at("height").get<float>())continue;
                const auto axis=tool_=="select"?-1:hitAxis(point,surface);
                if(axis>=0&&selected()) {
                    try {world("gizmoBegin",{{"id",selected()},{"ids",selection_},{"axis",axis},{"tool",tool_},{"space",std::string(effectiveSpace())},
                         {"view",view_},{"start",at},{"displayScale",gizmoScale(surface)},{"snap",snap_>0?(tool_=="rotate"?rotationStep_:tool_=="scale"?scaleStep_:snap_):0.f}});}
                    catch(const std::exception&){gizmo_=nullptr;overlayKey_=nullptr;changed=true;continue;}
                    drag_=Drag::gizmo;held_=e.button;start_=at;activeAxis_=axis;lastDelta_={};dragOrigin_=point;
                    if(tool_=="rotate"){rotationRings_=gizmo_;rotationAngle_=0;scaleFactor_=1.f;rotationBlocked_=false;}
                    dragWidth_=surface.width();dragHeight_=surface.height();dragDpi_=surface.dpi();
                    dragRatio_={view_.at("width").get<float>()/dragWidth_,view_.at("height").get<float>()/dragHeight_};
                    continue;
                }
                if(selected()&&brushMode_!="object") {
                    auto brush=world("brushPick",{{"id",selected()},{"mode",brushMode_},{"view",view_},{"pixel",at}});
                    if(brush.is_number_unsigned()){brushIndex_=brush.template get<unsigned>();event("brush",brushIndex_);continue;}
                }
                const auto id=world("pick",{{"view",view_},{"pixel",at}}).template get<uint64_t>();
                if(!id) {
                    drag_=Drag::marquee;held_=e.button;start_=marqueeEnd_=at;marqueeAdd_=e.ctrl||e.shift;
                    continue;
                }
                if((e.ctrl||e.shift)&&id) {
                    if(const auto it=std::ranges::find(selection_,id);it!=selection_.end())selection_.erase(it);
                    else selection_.push_back(id);
                } else {selection_.clear();if(id)selection_.push_back(id);}
                event("selection",selection_);gizmo_=nullptr;hoverAxis_=-1;changed=true;
            } else if(e.kind==InputKind::relative)motion(point[0],point[1],static_cast<float>(surface.height()));
            else if(e.kind==InputKind::move) {
                if(drag_==Drag::gizmo||drag_==Drag::marquee)updateDragPoint(point,surface,world);
                else motion(point[0]-absolute_[0],point[1]-absolute_[1],static_cast<float>(surface.height()));
                absolute_=point;pointerInside_=true;
                if(drag_==Drag::none&&!gameView_&&!modal_&&!popup_&&(tool_=="translate"||tool_=="rotate"||tool_=="scale"))hoverAxis_=hitAxis(point,surface);
            } else if(e.kind==InputKind::wheel&&!modal_&&!popup_&&drag_!=Drag::gizmo&&drag_!=Drag::marquee) {
                focusMotion_.cancel();
                if(drag_==Drag::look&&!ortho())adjustSpeed(e.value);
                else if(ortho())camera_.zoomAt(static_cast<float>(e.value),
                    std::clamp(2*point[0]/surface.width()-1,-1.f,1.f),
                    std::clamp(1-2*point[1]/surface.height(),-1.f,1.f),renderedAspect(surface));
                else camera_.wheel(static_cast<float>(e.value),speed_,false);
            }
        }
        const bool moving=fly(dt);
        if(moving)focusMotion_.cancel();
        const bool animating=focusMotion_.tick(camera_,dt);
        focusNotice_=std::max(0.f,focusNotice_-std::clamp(dt,0.f,.1f));
        const bool cameraChanged=beforeCamera.position!=camera_.position||beforeCamera.yaw!=camera_.yaw||
            beforeCamera.pitch!=camera_.pitch||beforeCamera.distance!=camera_.distance||
            beforeCamera.orthoHalfHeight!=camera_.orthoHalfHeight;
        // Mark final focus/drag transitions too, so the published snapshot
        // and overlays never lag behind the controller. Only hover target
        // transitions, not repeated pointer motion, cause an idle redraw.
        return changed||moving||animating||cameraChanged||beforeDrag!=drag_||beforeAxis!=activeAxis_||beforeHover!=hoverAxis_||
            beforeWorld!=worldVersion_||beforeBrush!=brushIndex_||beforeFocus!=focusMotion_.active||
            beforeNotice!=(focusNotice_>0)||(drag_==Drag::marquee&&beforeMarquee!=marqueeEnd_);
    }

    // The main loop calls this only after render() and SwapBuffers succeed.
    // Do not mix live controller state (which can change between frames)
    // with the camera matrices of a previously rendered frame.
    void markPresented(uint64_t configuration,uint64_t presented) {
        presentedCamera_={{"projection",projection_},{"frame",view_.at("camera")},
                          {"up",view_.at("viewport").at("up")},{"focusing",focusMotion_.active},
                          {"configuration",configuration},{"presented",presented}};
    }
    const Json& cameraState() const noexcept {return presentedCamera_;}
    Json takeEvents(){return std::exchange(events_,Json::array());}
    void invalidateWorld() noexcept {++worldVersion_;}
    const auto& selection() const noexcept {return selection_;}
    bool acceptsAssetDrop() const noexcept {return !modal_&&!popup_&&!gameView_&&!view_.is_null()&&drag_==Drag::none;}
    Json placement(const auto& point,const auto& surface) const {
        return {{"view",view_},{"pixel",pixel({static_cast<float>(point.x),static_cast<float>(point.y)},surface)}};
    }

    template<class World> void compose(OverlayBatch& pass,const auto& surface,
                                       const Json& previous,unsigned fps,World&& world) {
        pass.begin(surface.width(),surface.height(),surface.dpi());
        constexpr OverlayColor white{.89f,.9f,.93f,1},accent{1,.73f,.38f,1};
        const auto s=pass.scale();
        if(gameView_){if(modal_)pass.rect(0,0,pass.width(),pass.height(),{0,0,0,.52f});return;}
        Json key={worldVersion_,selection_,tool_,std::string(effectiveSpace()),brushMode_,brushIndex_,view_,surface.width(),surface.height(),surface.dpi()};
        if(overlayKey_!=key) {
            overlayKey_=std::move(key);gizmo_=brushOutline_=bounds_=nullptr;
            if(selected()) {
                const Json args={{"id",selected()},{"view",view_},{"tool",tool_},{"space",std::string(effectiveSpace())},{"displayScale",gizmoScale(surface)}};
                try { bounds_=world("selectionOutlines",{{"ids",selection_},{"view",view_}}); }
                catch(const std::exception&) { bounds_=nullptr; }
                try {
                    if(tool_!="select")gizmo_=world("gizmo",args);
                    if(brushMode_!="object")brushOutline_=world("brushOutline",{{"id",selected()},{"view",view_},
                        {"mode",brushMode_},{"index",brushIndex_}});
                } catch(const std::runtime_error&) {
                    // The selection can precede a concurrent editor command that removes its entity.
                    gizmo_=brushOutline_=nullptr;
                }
            }
        }
        const auto toScreen=[&](const Json& value){
            const auto p=value.get<ScreenPoint>();
            return ScreenPoint{p[0]*pass.width()/view_.at("width").get<float>(),p[1]*pass.height()/view_.at("height").get<float>()};
        };
        if(bounds_.is_object()&&!bounds_.value("limited",false)){
            // All selected entities get a contour. The last selection retains the
            // brighter primary accent and the single active transform handle.
            for(const auto& item:bounds_.at("outlines")){
                const bool primary=item.at("id")==selected();
                if(primary&&brushMode_!="object"&&!brushOutline_.is_null())continue;
                for(const auto& edge:item.at("edges")){
                    const auto a=toScreen(edge[0]),b=toScreen(edge[1]);
                    pass.line(a,b,(primary?2.8f:2.4f)*s,{.12f,.07f,.02f,.8f});
                    pass.line(a,b,(primary?1.7f:1.3f)*s,primary?OverlayColor{1,.60f,.16f,1}:OverlayColor{1,.73f,.35f,.92f});
                }
            }
        }
        if(!brushOutline_.is_null()) {
            for(const auto& edge:brushOutline_.at("edges"))pass.line(toScreen(edge[0]),toScreen(edge[1]),s,{1,.66f,.38f,.65f});
            const auto& points=brushOutline_.at("selected");
            if(points.size()==1)pass.dot(toScreen(points[0]),5*s,accent);
            if(points.size()==2)pass.line(toScreen(points[0]),toScreen(points[1]),2*s,accent);
            if(points.size()>2)for(size_t i=0;i<points.size();++i) {
                pass.line(toScreen(points[i]),toScreen(points[(i+1)%points.size()]),2*s,accent);
                if(i>=2)pass.triangle(toScreen(points[0]),toScreen(points[i-1]),toScreen(points[i]),{1,.65f,.31f,.32f});
            }
        }
        if((tool_=="translate"||tool_=="rotate"||tool_=="scale")&&drag_==Drag::none)hoverAxis_=pointerInside_&&!modal_&&!popup_?hitAxis(absolute_,surface):-1;
        const auto& drawnGizmo=tool_=="rotate"&&drag_==Drag::gizmo&&!rotationRings_.is_null()?rotationRings_:gizmo_;
        if(!drawnGizmo.is_null()){
            constexpr OverlayColor highlight{1,.84f,.20f,1},dark{.035f,.045f,.055f,.90f};
            const auto highlighted=[&](int i){return i==activeAxis_||(activeAxis_<0&&i==hoverAxis_);};
            if(tool_=="translate"&&gizmo_.contains("planes"))for(const auto& plane:gizmo_.at("planes")){
                const auto i=plane.at("axis").get<int>();
                std::array<ScreenPoint,4> p{};for(size_t k=0;k<4;++k)p[k]=toScreen(plane.at("points").at(k));
                const auto color=highlighted(i)?highlight:OverlayBatch::axisColors.at(i==3?2:i==4?1:0);
                auto fill=color;fill[3]=highlighted(i)?.56f:.22f;
                pass.triangle(p[0],p[1],p[2],fill);pass.triangle(p[0],p[2],p[3],fill);
                for(size_t k=0;k<4;++k)pass.line(p[k],p[(k+1)%4],1.25f*s,color);
            }
            for(const auto& axis:drawnGizmo.at("axes")){
                const auto i=axis.at("axis").get<unsigned>();
                auto color=(tool_=="translate"||tool_=="rotate"||tool_=="scale")&&highlighted(static_cast<int>(i))?highlight:static_cast<int>(i)==activeAxis_?white:OverlayBatch::axisColors.at(i);
                if(tool_=="rotate"&&activeAxis_>=0&&!highlighted(static_cast<int>(i)))color[3]=.28f;
                const auto& ring=axis.at("ring");
                if(ring.empty()) {
                    const auto from=toScreen(axis.at("from")),end=toScreen(axis.at("to"));
                    if(tool_=="translate"){
                        const float dx=end[0]-from[0],dy=end[1]-from[1],len=std::hypot(dx,dy);
                        if(len<5*s)continue;
                        const float ux=dx/len,uy=dy/len,head=std::min(13*s,len*.38f),half=std::min(5.5f*s,head*.55f);
                        const ScreenPoint base{end[0]-ux*head,end[1]-uy*head},a{base[0]-uy*half,base[1]+ux*half},b{base[0]+uy*half,base[1]-ux*half};
                        pass.line(from,base,4.8f*s,dark);pass.line(from,base,2.8f*s,color);
                        pass.triangle(end,a,b,color);
                        pass.line(end,a,s,dark);pass.line(a,b,s,dark);pass.line(b,end,s,dark);
                    }else if(tool_=="scale"){
                        pass.line(from,end,4.8f*s,dark);pass.line(from,end,2.8f*s,color);
                        pass.rect(end[0]-6*s,end[1]-6*s,12*s,12*s,dark);
                        pass.rect(end[0]-4.5f*s,end[1]-4.5f*s,9*s,9*s,color);
                    }else {pass.line(from,end,2.3f*s,color);pass.dot(end,6*s,color);}
                    pass.text({end[0]+7*s,end[1]-6*s},std::string_view("XYZ").substr(i,1),color);
                } else {
                    const bool active=static_cast<int>(i)==activeAxis_;
                    const auto center=toScreen(axis.at("from"));
                    // Ring, hit testing, and angle feedback all use the same projection.
                    if(active&&tool_=="rotate"&&ring.size()>2){
                        const int count=static_cast<int>(ring.size()-1);
                        const auto start=toScreen(start_);int index=0;float nearest=1e20f;
                        for(int k=0;k<count;++k){const auto p=toScreen(ring[k]);const float d=std::hypot(p[0]-start[0],p[1]-start[1]);if(d<nearest){nearest=d;index=k;}}
                        const float arc=std::clamp(rotationAngle_,-360.f,360.f)*count/360.f;
                        const int dir=arc<0?-1:1,segments=static_cast<int>(std::abs(arc));
                        const auto point=[&](int k){return toScreen(ring[(index+k%count+count)%count]);};
                        const auto first=point(0);auto prev=first;
                        for(int k=1;k<=segments;++k){const auto next=point(dir*k);pass.triangle(center,prev,next,{1,.84f,.20f,.13f});prev=next;}
                        const auto next=point(dir*(segments+1));const float f=std::abs(arc)-segments;
                        const ScreenPoint end{prev[0]+f*(next[0]-prev[0]),prev[1]+f*(next[1]-prev[1])};
                        pass.triangle(center,prev,end,{1,.84f,.20f,.13f});
                        pass.line(center,first,1.2f*s,{1,.84f,.20f,.55f});pass.line(center,end,2*s,highlight);
                    }
                    for(size_t p=1;p<ring.size();++p){const auto a=toScreen(ring[p-1]),b=toScreen(ring[p]);auto rim=dark;rim[3]*=color[3];pass.line(a,b,4.8f*s,rim);pass.line(a,b,(highlighted(static_cast<int>(i))?3.f:2.2f)*s,color);}
                }
            }
        }
        if(tool_=="scale"&&!drawnGizmo.is_null()&&drawnGizmo.contains("uniform")&&!drawnGizmo.at("uniform").is_null()){
            const auto center=toScreen(drawnGizmo.at("uniform"));
            const OverlayColor color=activeAxis_==3||hoverAxis_==3?OverlayColor{1,.84f,.20f,1}:white;
            pass.rect(center[0]-7*s,center[1]-7*s,14*s,14*s,{.035f,.045f,.055f,1});
            pass.rect(center[0]-5*s,center[1]-5*s,10*s,10*s,color);
        }
        if(drag_==Drag::marquee) {
            const auto a=toScreen(start_),b=toScreen(marqueeEnd_);
            const float l=std::min(a[0],b[0]),t=std::min(a[1],b[1]),r=std::max(a[0],b[0]),bott=std::max(a[1],b[1]);
            const bool crossing=b[0]<a[0];
            const OverlayColor rim=crossing?OverlayColor{.44f,.83f,.55f,1}:OverlayColor{.44f,.69f,1,1};
            pass.rect(l,t,r-l,bott-t,crossing?OverlayColor{.21f,.65f,.32f,.16f}:OverlayColor{.21f,.5f,.89f,.18f});
            pass.line({l,t},{r,t},s,rim);pass.line({r,t},{r,bott},s,rim);
            pass.line({r,bott},{l,bott},s,rim);pass.line({l,bott},{l,t},s,rim);
        }
        const auto side=right(),vertical=up();
        const Vec outward{side[1]*vertical[2]-side[2]*vertical[1],side[2]*vertical[0]-side[0]*vertical[2],side[0]*vertical[1]-side[1]*vertical[0]};
        const ScreenPoint origin{37*s,pass.height()-45*s};
        std::array<unsigned,3> order{0,1,2};
        std::sort(order.begin(),order.end(),[&](unsigned a,unsigned b){return outward[a]<outward[b];});
        for(unsigned i:order) {
            const auto color=OverlayBatch::axisColors[i];
            const ScreenPoint end{origin[0]+side[i]*24*s,origin[1]-vertical[i]*24*s};
            pass.line(origin,end,2*s,color);pass.dot(end,2.3f*s,color);
            pass.text({end[0]+3*s,end[1]-9*s},std::string_view("XYZ").substr(i,1),color);
        }
        pass.dot(origin,2*s,white);
        if(tool_!="select"){
            const auto label=tool_=="translate"?"TRANSLATE":tool_=="rotate"?"ROTATE":"SCALE LOCAL";
            pass.rect(9*s,9*s,static_cast<float>(std::char_traits<char>::length(label))*6*s+8*s,15*s,{.055f,.065f,.08f,.83f});
            pass.text({13*s,13*s},label,white);
        }
        if(tool_=="rotate"&&drag_==Drag::gizmo){
            char angle[80]{};std::snprintf(angle,sizeof(angle),"%c %.1f DEG%s", "XYZ"[activeAxis_],rotationAngle_,rotationBlocked_?" - BLOCKED":"");
            const float width=static_cast<float>(std::char_traits<char>::length(angle))*6*s+8*s;
            pass.rect(9*s,28*s,width,15*s,{.055f,.065f,.08f,.9f});pass.text({13*s,32*s},angle,{1,.84f,.20f,1});
        }
        if(tool_=="scale"&&drag_==Drag::gizmo){
            char factor[80]{};std::snprintf(factor,sizeof(factor),"%s %.1f%%%s",activeAxis_==3?"XYZ":activeAxis_==0?"X":activeAxis_==1?"Y":"Z",scaleFactor_*100.f,rotationBlocked_?" - BLOCKED":"");
            const float width=static_cast<float>(std::char_traits<char>::length(factor))*6*s+8*s;
            pass.rect(9*s,28*s,width,15*s,{.055f,.065f,.08f,.9f});pass.text({13*s,32*s},factor,{1,.84f,.20f,1});
        }
        if(showStats_) {
            char text[110]{};
            std::snprintf(text,sizeof(text),"%u FPS - %uX%u - %u DRAWS - HWND",fps,surface.width(),surface.height(),previous.value("draws",0u));
            const float len=static_cast<float>(std::char_traits<char>::length(text))*6*s;
            const float x=std::max(3*s,pass.width()-len-11*s),y=pass.height()-23*s;
            pass.rect(x-4*s,y-4*s,len+8*s,15*s,{.055f,.065f,.08f,.83f});pass.text({x,y},text,white);
        }
        if(focusNotice_>0)pass.text({13*s,30*s},"CANNOT FRAME SELECTION",accent);
        if(bounds_.is_object()&&bounds_.value("limited",false))pass.text({13*s,45*s},"OUTLINE LIMIT",accent);
        if(modal_)pass.rect(0,0,pass.width(),pass.height(),{0,0,0,.52f});
    }
};
}
