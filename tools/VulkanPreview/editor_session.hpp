#pragma once
#include "provider.hpp"
#include "editor_policy.hpp"
#include "native_viewport.hpp"
namespace stratum::vkpreview {
using Json=stratum::world::Json;
template<class Surface> class BasicEditorSession {
    Gallery& gallery_;Surface surface_;stratum::editor::NativeViewport controller_;PreviewOverlay overlay_;
    Json settings_={{"modal",false},{"popup",false},{"projection","perspective"},{"fov",62.f},{"selection",Json::array()},{"tool","select"},{"space","world"},{"snap",0.f},{"brushMode","object"},{"brushIndex",0u},{"speed",1.f},{"showStats",false},{"reset",0u},{"focusRequest",0u}};
    Json frame_;bool geometryDirty_=false,configure_=true,overlays_=true;uint64_t configuration_=0;uint32_t w_=0,h_=0;
    auto world(){return [this](std::string_view command,const Json& args){auto result=gallery_.request(command,args);if(command=="gizmoUpdate"||command=="gizmoCancel"||command=="gizmoCommit"||command=="undo"||command=="redo")geometryDirty_=true;return result;};}
public:
    template<class... Args> explicit BasicEditorSession(Gallery& gallery,Args&&... args):gallery_(gallery),surface_(std::forward<Args>(args)...){controller_.seedCamera(galleryCamera());}
    ~BasicEditorSession(){try{controller_.cancelInteraction(surface_,world());}catch(...){}}
    Surface& surface()noexcept{return surface_;}
    void projection(size_t index){if(index<CameraViews::names.size()){settings_["projection"]=std::string(CameraViews::names[index]);configure_=true;}}
    void preset(bool lab){controller_.cancelInteraction(surface_,world());controller_.seedCamera(galleryCamera(lab));configure_=true;}
    void select(uint64_t id){settings_["selection"]=id?Json::array({id}):Json::array();configure_=true;}
    void selectMany(const std::vector<uint64_t>& ids){settings_["selection"]=ids;configure_=true;}
    void undo(){world()("undo",Json::object());controller_.invalidateWorld();}
    void focus(){settings_["focusRequest"]=settings_.at("focusRequest").get<unsigned>()+1;configure_=true;}
    void tool(std::string_view t){settings_["tool"]=std::string(t);configure_=true;}
    void showOverlay(bool enabled){overlays_=enabled;}
    void showStats(bool enabled){settings_["showStats"]=enabled;configure_=true;}
    bool orthographic()const{return settings_.at("projection")!="perspective";}
    unsigned plane()const{return gridPlane(settings_.at("projection").get<std::string>());}
    const Json& frame()const{return frame_;}
    const Json& cameraState()const{return controller_.cameraState();}
    const PreviewOverlay& overlay()const{return overlay_;}
    const Json& selection()const{return settings_.at("selection");}
    Json bounds(uint64_t id){return gallery_.request("focusBounds",{{"ids",Json::array({id})}});}
    Json transform(uint64_t id){const auto snapshot=gallery_.request("get",Json::object());for(const auto& e:snapshot.at("entities"))if(e.at("id")==id)return e.at("transform");throw std::runtime_error("Selected entity vanished");}
    Json axes(uint64_t id){
        const auto scale=std::clamp(frame_.at("height").get<float>()/std::max(1u,surface_.height())*
            surface_.dpi()/96.f,.125f,4.f);
        return gallery_.request("gizmo",{{"id",id},{"view",frame_},{"tool","translate"},
            {"space","world"},{"displayScale",scale}}).at("axes");
    }
    bool takeGeometryDirty(){return std::exchange(geometryDirty_,false);}
    uint64_t pick(float x,float y){return gallery_.request("pick",{{"view",frame_},{"pixel",{x,y}}}).get<uint64_t>();}
    void tick(float dt,uint32_t draws,unsigned fps){
        if(!surface_.usable()){if(w_||h_){controller_.cancelInteraction(surface_,world());w_=h_=0;configure_=true;}return;}
        const auto w=surface_.width(),h=surface_.height();if(w!=w_||h!=h_){controller_.cancelInteraction(surface_,world());w_=w;h_=h;configure_=true;}
        if(configure_){controller_.configure(settings_,surface_,float(w)/h,world());configure_=false;++configuration_;}
        controller_.handle(surface_,dt,world());
        for(const auto& e:controller_.takeEvents()){
            const auto kind=e.at("kind").get<std::string>();const auto& value=e.at("value");
            if(kind=="selection")settings_["selection"]=value;
            else if(kind=="tool")settings_["tool"]=value;
            else if(kind=="cameraSpeed")settings_["speed"]=value;
            else if(kind=="command"&&(value=="undo"||value=="redo")){world()(value.get<std::string>(),Json::object());controller_.invalidateWorld();}
            // No save/delete/duplicate/palette operations in this isolated diagnostic.
        }
        frame_={{"width",w},{"height",h},{"viewport",{{"fov",62.f}}}};controller_.updateView(frame_);
        if(overlays_){controller_.compose(overlay_,surface_,{{"draws",draws}},fps,world());const auto s=overlay_.scale();const auto x=std::max(9*s,overlay_.width()-150*s);overlay_.rect(x,9*s,141*s,15*s,{.055f,.065f,.08f,.83f});overlay_.text({x+4*s,13*s},"VULKAN EDITOR PREVIEW",{.89f,.9f,.93f,1});}
        else overlay_.begin(w,h,surface_.dpi());
    }
    void presented(uint64_t serial){controller_.markPresented(configuration_,serial);}
    StratumDemoFrame demoFrame(uint64_t tag)const{const auto w=frame_.at("width").get<uint32_t>(),h=frame_.at("height").get<uint32_t>();return {sizeof(StratumDemoFrame),w,h,w,h,STRATUM_LIT,orthographic()?1u:0u,0,tag};}
    StratumDemoViewport demoViewport()const{const auto& c=frame_.at("camera");const auto& v=frame_.at("viewport");auto e=c.at("eye").get<EditorCamera::Vec>(),t=c.at("target").get<EditorCamera::Vec>(),u=v.at("up").get<EditorCamera::Vec>();return {sizeof(StratumDemoViewport),{sizeof(StratumDemoCamera),{e[0],e[1],e[2]},{t[0],t[1],t[2]},c.at("orthoHalfHeight").get<float>()},{u[0],u[1],u[2]},v.at("fov").get<float>(),0};}
};
}
