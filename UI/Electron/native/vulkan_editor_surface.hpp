#pragma once
// Experimental embedded Vulkan bridge. The Core registry remains authoritative for World.
#include "native_swapchain.hpp"
#include "preview_device.hpp"
#include <stratum/core/module_manager.hpp>
#include <stratum/render_demo_viewport.h>
namespace stratum::editor {
class VulkanEditorSurface final : public NativeSwapchain {
    HWND child_{};
    std::unique_ptr<vkpreview::gpu::Preview> gpu_;
    std::unique_ptr<vkpreview::Gallery> scene_;
    bool invalid_=true;
    std::string mode_;
    uint32_t aa_{},shadow_{};float exposure_{};bool lighting_{},sky_{},ortho_{};
    static LRESULT CALLBACK windowProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l) noexcept {
        if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
        if(msg==WM_ERASEBKGND)return 1;
        return DefWindowProcW(hwnd,msg,w,l);
    }
    static constexpr auto className=L"Stratum.NativeViewport.Vulkan";
    static HWND createChild(HWND parent){
        const auto context=GetWindowDpiAwarenessContext(parent);
        const auto previous=SetThreadDpiAwarenessContext(context);
        if(!previous)throw std::runtime_error("Cannot match Vulkan child DPI");
        struct Restore{DPI_AWARENESS_CONTEXT value;~Restore(){SetThreadDpiAwarenessContext(value);}} restore{previous};
        WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=className;cls.lpfnWndProc=windowProc;cls.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
        if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("Cannot register Vulkan child window");
        auto child=CreateWindowExW(WS_EX_NOPARENTNOTIFY,className,L"Stratum Vulkan Viewport",WS_CHILD|WS_CLIPSIBLINGS|WS_CLIPCHILDREN,0,0,1,1,parent,nullptr,cls.hInstance,nullptr);
        if(!child)throw std::runtime_error("Cannot create Vulkan child window");return child;
    }
public:
    VulkanEditorSurface()=default;
    VulkanEditorSurface(const VulkanEditorSurface&)=delete;
    ~VulkanEditorSurface(){shutdown();}
    HWND initialize(HWND glChild,ModuleManager& manager,bool validation){
        if(!glChild||!GetParent(glChild))throw std::runtime_error("Missing trusted native parent");
        ShowWindow(glChild,SW_HIDE); // WGL window stays hidden, used only for existing thumbnails.
        child_=createChild(GetParent(glChild));
        gpu_=std::make_unique<vkpreview::gpu::Preview>(child_,false,validation);
        gpu_->initExternal();
        scene_=std::make_unique<vkpreview::Gallery>();
        scene_->attach([&manager](const char* id,uint32_t version,StratumService& out){return manager.query(id,version,out);});
        return child_;
    }
    void shutdown()noexcept{scene_.reset();gpu_.reset();if(child_&&IsWindow(child_))DestroyWindow(child_);child_=nullptr;UnregisterClassW(className,GetModuleHandleW(nullptr));}
    void invalidate()noexcept{invalid_=true;}
    void setEnvironment(const std::string& texture,float intensity,float yaw,uint32_t samples){
        if(scene_)scene_->setEnvironment(texture,intensity,yaw,samples);
        invalidate();
    }
    void resize(uint32_t,uint32_t)override{} // GPU queries actual physical client on each present.
    void setVsync(bool enabled)override{gpu_->externalVsync(enabled);}
    void swap()override{for(int i=0;i<3;++i)if(gpu_->frame()){if(gpu_->errors())throw std::runtime_error("Vulkan validation error in viewport");return;}throw std::runtime_error("Vulkan could not present current HWND frame");}
    int32_t interval()const noexcept override{return gpu_?gpu_->actualInterval():0;}
    bool doubleBuffered()const noexcept override{return gpu_!=nullptr;}
    uint64_t contextChanges()const noexcept override{return 0;}
    void prepare(const nlohmann::json& p,uint64_t tag,const vkpreview::PreviewOverlay& overlay){
        using namespace vkpreview;
        const auto mode=p.at("mode").get<std::string>();
        const auto w=p.at("width").get<uint32_t>(),h=p.at("height").get<uint32_t>();
        ortho_=p.at("ortho").get<bool>();const auto& c=p.at("camera");const auto& v=p.at("viewport");
        const auto eye=c.at("eye").get<EditorCamera::Vec>(),look=c.at("target").get<EditorCamera::Vec>(),up=v.at("up").get<EditorCamera::Vec>();
        const auto fov=v.at("fov").get<float>(),half=c.at("orthoHalfHeight").get<float>();
        const bool grid=v.at("showGrid").get<bool>();
        // Collect grid metadata even when grid visibility is off. It is a CPU descriptor, not a draw.
        const auto shade=mode=="lit"?STRATUM_LIT:mode=="unlit"?STRATUM_UNLIT:mode=="wireframe"?STRATUM_WIREFRAME:mode=="normals"?STRATUM_NORMALS:mode=="depth"?STRATUM_DEPTH:0;
        if(!shade)throw std::invalid_argument("Invalid Vulkan shading mode");
        std::optional<Batch> next;
        if(invalid_||mode!=mode_){
            const StratumDemoFrame f{sizeof(f),w,h,w,h,static_cast<uint32_t>(shade),ortho_?1u:0u,0,tag};
            const StratumDemoViewport dv{sizeof(dv),{sizeof(StratumDemoCamera),{eye[0],eye[1],eye[2]},{look[0],look[1],look[2]},half},{up[0],up[1],up[2]},fov,1};
            next=scene_->submit(f,dv);mode_=mode;invalid_=false;
        }
        const auto aa=p.value("aa",std::string("off"));aa_=aa=="msaa4"?4u:aa=="msaa2"?2u:aa=="fxaa"?1u:0u;
        exposure_=p.value("exposure",0.f);lighting_=mode=="lit"&&p.value("previewLighting",true);shadow_=lighting_?p.value("shadowSize",1024u):0u;sky_=lighting_&&!ortho_&&p.value("sky",true);
        unsigned plane=0;
        if(ortho_){const auto outward=TryNormalize(vec3(eye)-vec3(look)).value();if(std::abs(outward.x)>.9999f)plane=2;else if(std::abs(outward.y)>.9999f)plane=1;}
        gpu_->settings(aa_,exposure_);gpu_->lightingSettings(shadow_,sky_,grid);
        gpu_->externalFrame(std::move(next),editorVp(w,h,vec3(eye),vec3(look),vec3(up),half,fov,ortho_),vec3(eye),w,h,ortho_,mode=="wireframe",lighting_,grid,plane,overlay);
    }
    nlohmann::json stats(const char* version)const{
        const unsigned samples=gpu_->effectiveSamples(),active=samples>1?samples:gpu_->effectiveFxaa()?1u:0u;
        const uint32_t features=STRATUM_GRAPHICS_HDR|STRATUM_GRAPHICS_FXAA|STRATUM_GRAPHICS_SHADOWS|STRATUM_GRAPHICS_GRID|(gpu_->timerSupported()?STRATUM_GRAPHICS_TIMESTAMPS:0u);
        nlohmann::json result={{"version",version},{"protocol",1},{"gpu",gpu_->adapter()},{"vendor","Vulkan"},{"gl",gpu_->apiVersion()},{"graphicsApi","Vulkan"},{"graphicsContract",STRATUM_GRAPHICS_VERSION},{"graphicsFeatures",features},
          {"draws",gpu_->draws()},{"triangles",gpu_->triangles()},{"frames",gpu_->frames()},{"errors",gpu_->errors()},{"debugHigh",gpu_->errors()},{"storageBytes",gpu_->storageBytes()},{"storageEstimate",true},{"swapchainGenerations",gpu_->generations()},
          {"pipeline",{{"sceneColor","RGBA16F"},{"displayColor","SRGB8_ALPHA8"},{"requestedAA",aa_},{"activeAA",active},{"samples",samples},{"exposureEV",exposure_}}},
          {"lighting",{{"enabled",lighting_},{"shadowSize",shadow_},{"sky",sky_},{"shadowDraws",gpu_->shadowDraws()},{"cascadeCount",shadow_?3:0},{"gpuTimerIncludesShadows",gpu_->timerSupported()}}}};
        result["materialXScene"]={{"draws",gpu_->materialXSceneDraws()},{"failures",gpu_->materialXSceneFailures()},{"compiles",gpu_->materialXSceneCompiles()},{"pipelines",gpu_->materialXScenePipelines()}};
        if(gpu_->timerSupported())result["gpuMs"]=gpu_->gpuTime();return result;
    }
};
}
