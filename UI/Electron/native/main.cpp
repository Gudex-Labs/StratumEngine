#include <stratum/core/module_manager.hpp>
#include <stratum/render_demo_inspect.h>
#include <stratum/graphics.h>
#include <stratum/render_demo_camera.h>
#include <stratum/render_demo_viewport.h>
#include <stratum/world.h>
#include <stratum/assets.h>
#include <stratum/render_demo_preview.h>
#include <cmath>
#include <chrono>
#include <stratum/editor_window.h>
#include "presentation.hpp"
#include "gl_swapchain.hpp"
#ifdef STRATUM_VULKAN_EDITOR
#include "vulkan_editor_surface.hpp"
#include "vulkan_material_preview.hpp"
#endif
#include "editor_overlay.hpp"
#include "request_pipe.hpp"
#include "native_viewport.hpp"
#include "viewport_extent.hpp"
#include "viewport_drop.hpp"
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#include <cstdio>
#endif
#include <stratum/window.h>
#include <json.hpp>
#include <algorithm>
#include <array>
#include <fstream>
#include <iostream>
#include <syncstream>
#include <stdexcept>
#include <string_view>
using namespace stratum;
using Json = nlohmann::json;
namespace {
#ifdef STRATUM_VULKAN_EDITOR
constexpr auto version = "0.1.0-editor.hwnd.8-vulkan.1";
#else
constexpr auto version = "0.1.0-editor.hwnd.8";
#endif
void require(StratumResult r, const char* what) { if(r!=STRATUM_OK) throw std::runtime_error(std::string(what)+" code="+std::to_string(r)); }
template<class T> struct Service { void* ctx; const T* api; };
template<class T> Service<T> get(ModuleManager& m,const char* id) {
    StratumService s{}; s.size=sizeof(s); require(m.query(id,1,s),id);
    if(s.functions_size!=sizeof(T)||!s.functions) throw std::runtime_error("Service ABI mismatch");
    return {s.context,static_cast<const T*>(s.functions)};
}
void reply(uint64_t id,bool ok,const Json& value) {
    Json r={{"id",id},{"ok",ok}}; r[ok?"result":"error"]=value;
    std::osyncstream(std::cout)<<"STRATUM_RPC "<<r.dump(-1,' ',false,Json::error_handler_t::replace)<<'\n'<<std::flush_emit;
}
std::string base64(const std::vector<uint8_t>& bytes) {
    constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out; out.reserve((bytes.size()+2)/3*4);
    for(size_t i=0;i<bytes.size();i+=3) {
        uint32_t n=uint32_t(bytes[i])<<16;
        if(i+1<bytes.size()) n|=uint32_t(bytes[i+1])<<8;
        if(i+2<bytes.size()) n|=bytes[i+2];
        out+=alphabet[(n>>18)&63];out+=alphabet[(n>>12)&63];out+=i+1<bytes.size()?alphabet[(n>>6)&63]:'=';out+=i+2<bytes.size()?alphabet[n&63]:'=';
    } return out;
}
constexpr std::array<const char*,10> shaders={"scene.vert","scene.frag","present.vert","present.frag","grid.vert","grid.frag","resolve.frag","shadow.vert","shadow.frag","sky.frag"};
fs::path shader_path(const std::string& name) {
    if(std::find_if(shaders.begin(),shaders.end(),[&](const char* s){return name==s;})==shaders.end()) throw std::runtime_error("Unknown built-in shader");
    auto p=executable_directory()/"assets"/"renderer"/name;
    if(fs::is_symlink(fs::symlink_status(p))||!fs::is_regular_file(p)||fs::file_size(p)>1024*1024) throw std::runtime_error("Shader unavailable");
    return p;
}
Json stats(ModuleManager& m) {
    auto r=get<StratumGraphicsFunctions>(m,STRATUM_GRAPHICS_ID);
    StratumGraphicsCaps info{};info.size=sizeof(info);require(r.api->capabilities(r.ctx,&info),"Graphics capabilities");
    StratumGraphicsStats s{};s.size=sizeof(s);require(r.api->stats(r.ctx,&s),"GPU stats");
    return {{"version",version},{"protocol",1},{"gpu",info.adapter},{"vendor",info.vendor},{"gl",info.version},{"graphicsApi",info.api==STRATUM_GRAPHICS_OPENGL?"OpenGL":info.api==STRATUM_GRAPHICS_VULKAN?"Vulkan":info.api==STRATUM_GRAPHICS_D3D11?"Direct3D 11":"Unknown"},{"graphicsContract",STRATUM_GRAPHICS_VERSION},{"graphicsFeatures",info.features},{"draws",s.draws},{"triangles",s.triangles},{"frames",s.submitted_frames},{"errors",s.errors},{"debugHigh",s.debug_high},{"storageBytes",s.storage_bytes},{"gpuDroppedQueries",s.gpu_dropped},{"resourceCount",uint64_t(s.buffers)+s.meshes+s.textures+s.programs+s.targets+s.queries}};
}
template<class T> Json service_request(ModuleManager& m,const char* name,const Json& params) {
    const auto service=get<T>(m,name);
    const auto command=params.dump();
    std::string response;
    const auto collect=[](void* output,const char* bytes,uint32_t size) noexcept -> StratumResult {
        try {static_cast<std::string*>(output)->assign(bytes,size);return STRATUM_OK;}
        catch(...) {return STRATUM_FAILED;}
    };
    if(command.size()>STRATUM_WORLD_MAX_JSON) throw std::runtime_error("World command is too large");
    require(service.api->request(service.ctx,command.data(),static_cast<uint32_t>(command.size()),collect,&response),name);
    auto reply=Json::parse(response);
    if(!reply.at("ok").get<bool>()) throw std::runtime_error(reply.at("error").get<std::string>());
    return std::move(reply.at("result"));
}
Json world_request(ModuleManager& m,const Json& params) {
    return service_request<StratumWorldFunctions>(m,STRATUM_WORLD_ID,params);
}
Json thumbnail(ModuleManager& m,const Json& args,uint64_t tag,bool materialPreview=false
#ifdef STRATUM_VULKAN_EDITOR
    ,editor::VulkanMaterialPreview* vkPreview=nullptr
#endif
) {
    const auto type=args.at("primitive").get<std::string>();
    if(type!="cube"&&type!="sphere"&&type!="plane")throw std::invalid_argument("Unknown preview primitive");
    const uint32_t primitive=type=="cube"?STRATUM_WORLD_CUBE:type=="sphere"?STRATUM_WORLD_SPHERE:STRATUM_WORLD_PLANE;
    StratumRenderHandle target{};
    uint32_t size=materialPreview?STRATUM_DEMO_MATERIAL_PREVIEW_SIZE:96u;
    const char* backend="OpenGL";const char* execution="descriptor";std::vector<uint8_t> rgba;
    uint32_t mxCompiled{};
    if(materialPreview&&args.contains("materialx")){
        if(!args.is_object()||args.size()!=2u+args.contains("camera")+args.contains("xml")+args.contains("stage"))
            throw std::invalid_argument("Expected MaterialX asset ID, preview primitive, optional camera and draft");
        const auto id=args.at("materialx").get<std::string>();if(id.empty()||id.size()>63)throw std::invalid_argument("Invalid MaterialX ID");
        std::optional<StratumDemoMaterialStudioView> camera;
        const bool stage=args.value("stage",false);
        if(stage&&!args.contains("camera"))throw std::invalid_argument("Material stage requires a preview camera");
        if(args.contains("camera")){
            const auto& c=args.at("camera");if(!c.is_object()||c.size()!=7)throw std::invalid_argument("Invalid MaterialX camera");
            auto n=[&](const char* key){const auto& v=c.at(key);if(!v.is_number())throw std::invalid_argument("Invalid camera value");return v.get<float>();};
            camera=StratumDemoMaterialStudioView{{sizeof(StratumDemoMaterialStudioView),n("yaw"),n("pitch"),n("distance"),
                n("panX"),n("panY"),n("lightYaw"),n("background")},stage?1u:0u};
        }
        Json generation={{"id",id}};
        if(args.contains("xml")){
            if(!args.at("xml").is_string()||args.at("xml").get_ref<const std::string&>().size()>12000)
                throw std::invalid_argument("Invalid MaterialX preview draft");
            generation["xml"]=args.at("xml");
        }
        const auto report=service_request<StratumAssetsFunctions>(m,STRATUM_ASSETS_ID,{{"command","materialxGenerate"},{"args",generation}});
#ifdef STRATUM_VULKAN_EDITOR
        if(vkPreview){size=editor::VulkanMaterialPreview::side;backend="Vulkan";rgba=vkPreview->renderMaterialX(m,primitive,report,camera?&camera->base:nullptr,mxCompiled,stage);}
        else
#endif
        {
            const auto text=report.dump();const auto preview=get<StratumDemoMxPreviewFunctions>(m,STRATUM_DEMO_MX_PREVIEW_ID);
            require(preview.api->render(preview.ctx,primitive,text.data(),static_cast<uint32_t>(text.size()),camera?&camera->base:nullptr,tag,&target,&mxCompiled),"Render native MaterialX preview");
        }
        execution="materialx";
    }else if(materialPreview){
        if(args.contains("graph"))throw std::invalid_argument("Legacy graph authoring retired");
        const auto material=args.at("material");
        const auto preset=material.at("preset").get<std::string>();
        const std::array<std::string_view,6> presets{"none","concrete","brick","steel","asphalt","tile"};
        const auto found=std::ranges::find(presets,std::string_view(preset));
        if(found==presets.end())throw std::invalid_argument("Unknown material preset");
        const auto& rgb=material.at("tint");if(!rgb.is_array()||rgb.size()!=3)throw std::invalid_argument("Expected RGB tint");
        std::array<float,4> tint{0,0,0,1};for(size_t i=0;i<3;++i){if(!rgb[i].is_number())throw std::invalid_argument("Invalid tint");tint[i]=rgb[i].get<float>();}
        const auto texture=material.value("texture",std::string{});if(texture.size()>63||(!texture.empty()&&preset!="none"))throw std::invalid_argument("Invalid material texture");
        std::optional<StratumDemoMaterialView> camera;
        if(args.contains("camera")){
            const auto& c=args.at("camera");if(!c.is_object()||c.size()!=7)throw std::invalid_argument("Invalid material preview camera");
            auto number=[&](const char* key){const auto& v=c.at(key);if(!v.is_number())throw std::invalid_argument("Invalid preview camera number");return v.get<float>();};
            camera=StratumDemoMaterialView{sizeof(StratumDemoMaterialView),number("yaw"),number("pitch"),number("distance"),number("panX"),number("panY"),number("lightYaw"),number("background")};
        }
#ifdef STRATUM_VULKAN_EDITOR
        if(vkPreview){size=editor::VulkanMaterialPreview::side;backend="Vulkan";rgba=vkPreview->render(m,primitive,static_cast<uint32_t>(found-presets.begin()),tint,texture.c_str(),camera?&*camera:nullptr);}
        else
#endif
        if(camera){
            const auto preview=get<StratumDemoMaterialViewFunctions>(m,STRATUM_DEMO_MATERIAL_VIEW_ID);
            require(preview.api->render(preview.ctx,primitive,static_cast<uint32_t>(found-presets.begin()),tint.data(),texture.c_str(),&*camera,tag,&target),"Render material view");
        }else{
            const auto preview=get<StratumDemoMaterialPreviewFunctions>(m,STRATUM_DEMO_MATERIAL_PREVIEW_ID);
            require(preview.api->render(preview.ctx,primitive,static_cast<uint32_t>(found-presets.begin()),tint.data(),texture.c_str(),tag,&target),"Render material preview");
        }
    }else{
        const auto preview=get<StratumDemoPreviewFunctions>(m,STRATUM_DEMO_PREVIEW_ID);
        require(preview.api->render(preview.ctx,primitive,tag,&target),"Render asset preview");
    }
    const uint32_t header=54;
    if(rgba.empty()){const auto r=get<StratumGraphicsFunctions>(m,STRATUM_GRAPHICS_ID);rgba.resize(size*size*4);require(r.api->read_rgba8(r.ctx,target,rgba.data(),rgba.size()),"Read asset preview");}
    if(rgba.size()!=size_t(size)*size*4)throw std::runtime_error("Invalid preview pixel count");
    std::vector<uint8_t> bmp(header+size*size*3);
    const auto encode=[&](size_t at,uint32_t value){
        for(size_t i=0;i<4;++i)bmp[at+i]=static_cast<uint8_t>(value>>(i*8));
    };
    bmp[0]='B';bmp[1]='M';encode(2,static_cast<uint32_t>(bmp.size()));encode(10,header);
    encode(14,40);encode(18,size);encode(22,size);bmp[26]=1;bmp[28]=24;
    for(size_t i=0;i<rgba.size()/4;++i) {
        bmp[header+i*3]=rgba[i*4+2];bmp[header+i*3+1]=rgba[i*4+1];bmp[header+i*3+2]=rgba[i*4];
    }
    Json result={{"url","data:image/bmp;base64,"+base64(bmp)}};
    if(materialPreview){result["backend"]=backend;result["width"]=size;result["height"]=size;result["execution"]=execution;if(std::string_view(execution)=="materialx")result["compiled"]=mxCompiled;}return result;
}
Json objects(ModuleManager& m) {
    const auto a=get<StratumDemoInspectFunctions>(m,STRATUM_DEMO_INSPECT_ID);
    uint32_t n{};require(a.api->count(a.ctx,&n),"Object count");if(n>10000) throw std::runtime_error("Object count limit");
    Json out=Json::array();for(uint32_t i=0;i<n;++i){StratumDemoObjectInfo o{};o.size=sizeof(o);require(a.api->object(a.ctx,i,&o),"Object inspect");
        out.push_back({{"id",i},{"name",o.name},{"model",o.model},{"tint",o.tint},{"textured",o.textured!=0},{"grid",o.grid!=0}});}
    return out;
}
struct Pixels { uint32_t width,height; std::vector<uint8_t> data; Json metrics; };
uint32_t extent(const Json& p,const char* key,uint32_t max) {
    const auto& v=p.at(key);
    if(!v.is_number_integer() || v.get<double>()<16 || v.get<double>()>max) throw std::runtime_error("Invalid frame extent");
    return v.get<uint32_t>();
}
float bounded(const Json& v,float limit) {
    if(!v.is_number()) throw std::runtime_error("Invalid camera number");
    const double d=v.get<double>();
    if(!std::isfinite(d)||std::abs(d)>limit) throw std::runtime_error("Camera outside supported range");
    return static_cast<float>(d);
}
Pixels render(ModuleManager& m,const Json& p,uint64_t tag,bool live,editor::HwndPresentation* presentation=nullptr,
              editor::EditorOverlayPass* overlay=nullptr) {
    const auto mode=p.at("mode").get<std::string>();const auto ortho=p.at("ortho").get<bool>();
    uint32_t value=mode=="lit"?STRATUM_LIT:mode=="unlit"?STRATUM_UNLIT:mode=="wireframe"?STRATUM_WIREFRAME:mode=="normals"?STRATUM_NORMALS:mode=="depth"?STRATUM_DEPTH:0;
    if(!value)throw std::runtime_error("Invalid shading mode");
    const uint32_t w=live?extent(p,"width",presentation?editor::nativeMaxDimension:1280u):800,
                   h=live?extent(p,"height",presentation?editor::nativeMaxDimension:960u):450;
    if(uint64_t(w)*h>(presentation?editor::nativeMaxPixels:518400ull)) throw std::runtime_error("Frame pixel budget exceeded");
    auto r=get<StratumGraphicsFunctions>(m,STRATUM_GRAPHICS_ID);
    StratumGpuTime time{};
    std::optional<StratumGpuTime> available;
    for(int i=0;i<64&&r.api->gpu_time(r.ctx,&time)==STRATUM_OK;++i)available=time;
    const auto begin=std::chrono::steady_clock::now();
    const auto aaName=p.value("aa",std::string("off"));
    const uint32_t aa=aaName=="off"?STRATUM_AA_OFF:aaName=="fxaa"?STRATUM_AA_FXAA:aaName=="msaa2"?STRATUM_AA_MSAA2:aaName=="msaa4"?STRATUM_AA_MSAA4:UINT32_MAX;
    const StratumPipelineOptions settings{sizeof(settings),aa,p.value("exposure",0.f)};
    require(r.api->configure_pipeline(r.ctx,&settings),"Configure render pipeline");
    struct RestorePipeline {
        Service<StratumGraphicsFunctions> r;
        ~RestorePipeline(){const StratumPipelineOptions defaults{sizeof(defaults),STRATUM_AA_OFF,0};(void)r.api->configure_pipeline(r.ctx,&defaults);}
    } restore{r};
    const bool preview=mode=="lit"&&p.value("previewLighting",presentation!=nullptr);
    const auto shadows=p.value("shadowSize",1024u);
    const bool sky=p.value("sky",true);
    const StratumEditorLightingOptions lightSettings{sizeof(lightSettings),preview?1u:0u,preview?shadows:0u,preview&&sky?1u:0u};
    require(r.api->configure_lighting(r.ctx,&lightSettings),"Configure editor lighting");
    struct RestoreLighting {Service<StratumGraphicsFunctions> r;~RestoreLighting(){const StratumEditorLightingOptions defaults{sizeof(defaults),0,0,0};(void)r.api->configure_lighting(r.ctx,&defaults);}} restoreLighting{r};
    StratumDemoFrame f{sizeof(f),w,h,presentation?presentation->width():0u,presentation?presentation->height():0u,value,ortho?1u:0u,0,tag};StratumRenderHandle target{};
    if(live){
        const auto& c=p.at("camera");StratumDemoCamera cam{};cam.size=sizeof(cam);
        for(const auto* name:{"eye","target"}) {
            const auto& v=c.at(name);if(!v.is_array()||v.size()!=3) throw std::runtime_error("Invalid camera vector");
            auto* dest=std::string_view(name)=="eye"?cam.eye:cam.target;
            for(size_t i=0;i<3;++i)dest[i]=bounded(v.at(i),100000);
        }
        cam.ortho_half_height=bounded(c.at("orthoHalfHeight"),5000);
        if(p.contains("viewport")) {
            const auto& options=p.at("viewport");StratumDemoViewport v{};v.size=sizeof(v);v.camera=cam;
            const auto& up=options.at("up");if(!up.is_array()||up.size()!=3) throw std::runtime_error("Invalid camera up");
            for(size_t i=0;i<3;++i)v.up[i]=bounded(up.at(i),1.0f);
            v.fov_degrees=bounded(options.at("fov"),100.0f);
            v.show_grid=options.at("showGrid").get<bool>()?1u:0u;
            auto d=get<StratumDemoViewportFunctions>(m,STRATUM_DEMO_VIEWPORT_ID);
            require(d.api->frame(d.ctx,&f,&v,&target),"Advanced viewport render");
        }else{
            auto d=get<StratumDemoCameraFunctions>(m,STRATUM_DEMO_CAMERA_ID);
            require(d.api->frame(d.ctx,&f,&cam,&target),"Live viewport render");
        }
    }else{
        auto d=get<StratumRenderDemoFunctions>(m,STRATUM_RENDER_DEMO_ID);
        require(d.api->frame(d.ctx,&f,&target),"Offscreen render");
    }
    StratumPipelineInfo pipelineInfo{};pipelineInfo.size=sizeof(pipelineInfo);
    require(r.api->pipeline_info(r.ctx,&pipelineInfo),"Render pipeline diagnostics");
    StratumEditorLightingInfo lightInfo{};lightInfo.size=sizeof(lightInfo);
    require(r.api->lighting_info(r.ctx,&lightInfo),"Editor lighting diagnostics");
    const auto pipelineMetrics=[&](Json& metrics){
        metrics["lighting"]={{"enabled",lightInfo.enabled!=0},{"shadowSize",lightInfo.shadow_size},{"sky",lightInfo.sky!=0},{"shadowDraws",lightInfo.shadow_draws},{"cascadeCount",lightInfo.shadow_size?(ortho?1:3):0},{"gpuTimerIncludesShadows",true}};
        metrics["pipeline"]={{"sceneColor","RGBA16F"},{"displayColor","SRGB8_ALPHA8"},
            {"requestedAA",pipelineInfo.requested_aa},{"activeAA",pipelineInfo.active_aa},
            {"samples",pipelineInfo.samples},{"exposureEV",pipelineInfo.exposure_ev}};
    };
    const auto overlayTriangles=overlay?overlay->submit():0;
    const auto submitted=std::chrono::steady_clock::now();
    if(presentation) {
        const double swapMs=presentation->present();
        auto metrics=stats(m);pipelineMetrics(metrics);
        metrics.update(presentation->stats());
        metrics["submitMs"]=std::chrono::duration<double,std::milli>(submitted-begin).count();
        metrics["swapMs"]=swapMs;
        metrics["overlayTriangles"]=overlayTriangles;
        if(available) {
            metrics["gpuMs"]=static_cast<double>(available->elapsed_ns)/1e6;
            metrics["gpuTag"]=available->tag;
        }
        return {w,h,{},std::move(metrics)};
    }
#ifdef STRATUM_GPU_TEST_TOOL
    std::vector<uint8_t> data(size_t(w)*h*4);require(r.api->read_rgba8(r.ctx,target,data.data(),data.size()),"Read GPU target");
    const size_t stride=size_t(w)*4;for(size_t y=0;y<h/2;++y)std::swap_ranges(data.begin()+y*stride,data.begin()+(y+1)*stride,data.begin()+(h-1-y)*stride);
    const auto pixels_ready=std::chrono::steady_clock::now();
    auto metrics=stats(m);pipelineMetrics(metrics);
    if(live&&p.value("auditTiming",false)) {
        // Off by default. Read available queries only, after the existing synchronous readback.
        metrics["gpuMs"]=nullptr;
        for(int i=0;i<64&&r.api->gpu_time(r.ctx,&time)==STRATUM_OK;++i)
            if(time.tag==tag)metrics["gpuMs"]=static_cast<double>(time.elapsed_ns)/1e6;
    }
    metrics["submitMs"]=std::chrono::duration<double,std::milli>(submitted-begin).count();
    metrics["readbackMs"]=std::chrono::duration<double,std::milli>(pixels_ready-submitted).count();
    return {w,h,std::move(data),std::move(metrics)};
#else
    throw std::runtime_error("Native viewport display is missing");
#endif
}
#ifdef STRATUM_GPU_TEST_TOOL
Json capture(ModuleManager& m,const Json& p,uint64_t tag){
    const auto f=render(m,p,tag,false);
    return {{"width",f.width},{"height",f.height},{"rgba",base64(f.data)},{"stats",f.metrics}};
}
void binary_reply(uint64_t id,const Pixels& f){
    const Json header={{"id",id},{"width",f.width},{"height",f.height},{"stats",f.metrics}};
    // One synchronized stream emission prevents log lines interleaving with binary pixels.
    std::osyncstream out(std::cout);
    out<<"STRATUM_FRAME "<<header.dump()<<'\n';
    out.write(reinterpret_cast<const char*>(f.data.data()),static_cast<std::streamsize>(f.data.size()));
    out<<std::flush_emit;
}
#endif
}
int wmain(int argc,wchar_t** argv) {
    if(argc==2 && std::wstring_view(argv[1])==L"--version"){std::cout<<version<<'\n';return 0;}
    if(argc!=1){std::cerr<<"Unsupported arguments\n";return 2;}
#ifdef STRATUM_GPU_TEST_TOOL
    constexpr bool hwnd=false;
    SetEnvironmentVariableW(L"STRATUM_HWND_PARENT",nullptr);
#else
    constexpr bool hwnd=true;
    if(!GetEnvironmentVariableW(L"STRATUM_HWND_PARENT",nullptr,0)){
        std::cerr<<"StratumEditorBridge requires the trusted Electron HWND parent\n";return 2;
    }
#endif
    try {
#ifdef _WIN32
        if(_setmode(_fileno(stdout),_O_BINARY)==-1) throw std::runtime_error("Cannot enable binary stdout");
#endif
        Settings s; s.profile=Profile::editor;s.module_dir=executable_directory()/"modules";s.log_dir=user_directory()/"logs";s.validate();
        Logger log(s.log_dir,Level::info);SteadyClock clock;bool stop=false;ModuleManager m(log,s.workers,[&]{stop=true;},clock);
        m.start(s.module_dir,Profile::editor);
#ifdef STRATUM_VULKAN_EDITOR
        editor::VulkanEditorSurface swapchain;
        editor::VulkanMaterialPreview materialPreview;
        vkpreview::PreviewOverlay overlay;
#else
        editor::GlSwapchain swapchain;
        editor::EditorOverlayPass overlay;
#endif
        editor::HwndPresentation presentation;
        editor::NativeViewport viewport;
        editor::ViewportDropTarget drop;
        const auto world=[&](std::string_view command,const Json& args){
            auto result=world_request(m,{{"command",command},{"args",args}});
#ifdef STRATUM_VULKAN_EDITOR
            if(command=="gizmoUpdate"||command=="gizmoCancel"||command=="gizmoCommit")swapchain.invalidate();
#endif
            return result;
        };
        std::optional<editor::RequestPipe> input;
        if(hwnd) {
            input.emplace(STRATUM_WORLD_MAX_JSON+256u);
            const auto native=get<StratumEditorWindowFunctions>(m,STRATUM_EDITOR_WINDOW_ID);
            uintptr_t window{};
            require(native.api->native_handle(native.ctx,&window),"Get native child");
#ifdef STRATUM_VULKAN_EDITOR
            const auto child=swapchain.initialize(reinterpret_cast<HWND>(window),m,GetEnvironmentVariableW(L"STRATUM_VULKAN_VALIDATION",nullptr,0)>0);
            presentation.initialize(child,swapchain);
#else
            const auto device=get<StratumGlWindowFunctions>(m,STRATUM_GL_WINDOW_ID);
            const auto child=reinterpret_cast<HWND>(window);
            swapchain.initialize(*device.api,device.ctx);
            presentation.initialize(child,swapchain);
            overlay.initialize(*device.api,device.ctx);
#endif
            if(!drop.initialize(child))std::cerr<<"Native viewport drag/drop is unavailable\n";
        }
        uint64_t tag=0;
        std::string line;
        Json configured, latest, benchmark=Json::array();
        const bool recording=hwnd&&GetEnvironmentVariableW(L"STRATUM_HWND_BENCH_FILE",nullptr,0)>0;
        bool surfaceReady=false, dirty=false, paused=false, recorded=false;
        // Hover previews affect only World draw descriptors and the cached Vulkan batch.
        // No scene edits, selection changes or undo entries are performed by the OLE callbacks.
        const auto updateMaterialPreview=[&](const Json& args){
            const auto state=world("materialPreview",args);
            if(state.value("changed",false)){
                dirty=true;
#ifdef STRATUM_VULKAN_EDITOR
                swapchain.invalidate();
#endif
            }
            return state.value("accepted",false);
        };
        const auto clearMaterialPreview=[&](){(void)updateMaterialPreview(Json::object());};
        if(hwnd)drop.callbacks([&](POINT screen,const Json& material)->uint64_t {
            if(!surfaceReady||!presentation.usable()||!viewport.acceptsAssetDrop()){clearMaterialPreview();return 0;}
            const auto pos=presentation.clientPoint(screen);
            if(!pos){clearMaterialPreview();return 0;}
            const auto id=world("pick",viewport.placement(*pos,presentation)).get<uint64_t>();
            if(!id){clearMaterialPreview();return 0;}
            if(material.value("materialx",false)){clearMaterialPreview();return world("materialDropTarget",{{"id",id}}).get<bool>()?id:0;}
            const auto accepted=updateMaterialPreview({{"id",id},{"preset",material.at("preset")},{"tint",material.at("tint")},{"texture",material.value("texture",std::string{})}});
            return accepted?id:0;
        },clearMaterialPreview);
        unsigned fps=60;
        uint64_t updates=0,polls=0,targetExtentChanges=0;
        std::array<uint32_t,2> targetExtent{};
        using Clock=std::chrono::steady_clock;
        Clock::time_point deadline{},benchStart{},prior=Clock::now(),fpsStart=prior,orderCheck{};
        unsigned shownFps=0,displayed=0;
        const auto window=get<StratumWindowFunctions>(m,STRATUM_WINDOW_ID);
        const auto activeStats=[&](){
#ifdef STRATUM_VULKAN_EDITOR
            return swapchain.stats(version);
#else
            return stats(m);
#endif
        };
        auto ready=activeStats();
        latest=ready;
        ready["backend"]=hwnd?"hwnd":"binary";
        log.flush();reply(0,true,ready);
        while(!stop) {
            if(hwnd) {
                require(window.api->pump(window.ctx),"Pump native window");
                const auto now=Clock::now();
                if(!presentation.attached())break;
                if(surfaceReady&&!presentation.usable()){drop.cancel();presentation.suspend();surfaceReady=false;}
                drop.expire();
                if(surfaceReady&&now>=orderCheck){dirty=presentation.maintainOrder()||dirty;orderCheck=now+std::chrono::milliseconds(100);}
                try{dirty=viewport.handle(presentation,std::chrono::duration<float>(now-prior).count(),world)||dirty;}
                catch(const std::exception& e){presentation.input().cancel();std::cerr<<"Viewport input: "<<e.what()<<'\n';}
                prior=now;
                if(surfaceReady&&(dirty||!paused)&&now>=deadline) {
                    if(now-fpsStart>=std::chrono::seconds(1)) {
                        shownFps=static_cast<unsigned>(std::lround(displayed/std::chrono::duration<double>(now-fpsStart).count()));
                        fpsStart=now;displayed=0;
                    }
                    const auto frameStart=Clock::now();
                    viewport.updateView(configured);
                    viewport.compose(overlay,presentation,latest,shownFps,world);
                    const auto overlayBuildMs=std::chrono::duration<double,std::milli>(Clock::now()-frameStart).count();
#ifdef STRATUM_VULKAN_EDITOR
                    const auto submitStart=Clock::now();
                    swapchain.prepare(configured,++tag,overlay);
                    const auto submitted=Clock::now();
                    // Win32 Vulkan WSI needs a visible child before its first acquire.
                    presentation.resume();
                    const auto swapMs=presentation.present();
                    auto metrics=activeStats();metrics.update(presentation.stats());
                    metrics["submitMs"]=std::chrono::duration<double,std::milli>(submitted-submitStart).count();metrics["swapMs"]=swapMs;
                    metrics["overlayTriangles"]=overlay.triangleCount();
                    Pixels frame{configured.at("width").get<uint32_t>(),configured.at("height").get<uint32_t>(),{},std::move(metrics)};
#else
                    auto frame=render(m,configured,++tag,true,&presentation,&overlay);
#endif
                    const std::array extent{frame.width,frame.height};
                    if(targetExtent!=extent){targetExtent=extent;++targetExtentChanges;}
                    latest=std::move(frame.metrics);
                    latest["width"]=frame.width;latest["height"]=frame.height;
                    latest["overlayBuildMs"]=overlayBuildMs;
                    latest["fps"]=shownFps;latest["presentationWidth"]=presentation.width();latest["presentationHeight"]=presentation.height();
                    latest["mode"]=configured.at("mode");
                    viewport.markPresented(updates,latest.at("presented").get<uint64_t>());
                    ++displayed;
                    dirty=false;
                    const auto interval=fps?std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0/fps)):Clock::duration::zero();
                    deadline=std::max(now+interval,Clock::now());
                    if(recording&&!recorded&&latest.at("presented").get<uint64_t>()>120&&benchmark.size()<1000) {
                        if(benchmark.empty())benchStart=now;
                        auto sample=latest;
                        sample["atMs"]=std::chrono::duration<double,std::milli>(now-benchStart).count();
                        sample["frameMs"]=std::chrono::duration<double,std::milli>(Clock::now()-now).count();
                        benchmark.push_back(std::move(sample));
                    }
                }
                auto request=input->next();
                if(!request) {
                    if(input->ended())break;
                    const DWORD wait=surfaceReady&&(!paused||dirty)?(deadline<=Clock::now()?0:1):8;
                    if(wait)MsgWaitForMultipleObjectsEx(0,nullptr,wait,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                    continue;
                }
                line=std::move(*request);
            } else if(!std::getline(std::cin,line)) break;
            uint64_t id=0;try {
                if(line.size()>STRATUM_WORLD_MAX_JSON+256u)throw std::runtime_error("Request too large");
                const auto q=Json::parse(line);id=q.at("id").get<uint64_t>();if(!id)throw std::runtime_error("Invalid request id");
                const auto method=q.at("method").get<std::string>();const auto p=q.value("params",Json::object());
                if(!hwnd)require(window.api->pump(window.ctx),"Pump native window");
                Json result;
                if(method=="status"){result=activeStats();result["backend"]=hwnd?"hwnd":"binary";}
                else if(method=="objects"){
                    auto scene=world_request(m,{{"command","get"}});
                    result=scene.is_null()?objects(m):std::move(scene.at("entities"));
                }
                else if(method=="world"){
                    const auto command=p.value("command",std::string());
                    if(hwnd&&(command=="new"||command=="load"||command=="unload"))drop.cancel();
                    result=world_request(m,p);dirty=true;if(hwnd)viewport.invalidateWorld();
#ifdef STRATUM_VULKAN_EDITOR
                    if(p.value("command",std::string())!="get")swapchain.invalidate();
#endif
                }
                else if(method=="assets"){
                    result=service_request<StratumAssetsFunctions>(m,STRATUM_ASSETS_ID,p);
                    const auto command=p.value("command",std::string{});
                    if(command!="resolve"&&command!="textureThumbnail"&&command!="inspectTexture"&&command!="materialxCatalog"&&command!="materialxRead"&&command!="materialxGenerate"){
                        dirty=true;
#ifdef STRATUM_VULKAN_EDITOR
                        swapchain.invalidate();
#endif
                    }
                }
                else if(method=="environment"){
                    const auto texture=p.at("texture").get<std::string>();
                    const auto intensity=p.at("intensity").get<float>(),yaw=p.at("yaw").get<float>();
                    const auto& quality=p.at("samples");
                    if(texture.size()>128||texture.find('\0')!=std::string::npos||!quality.is_number_integer()||
                       (quality!=8&&quality!=16&&quality!=32))
                        throw std::invalid_argument("Invalid HDRI lighting settings");
                    const auto samples=quality.get<uint32_t>();
                    const auto env=get<StratumDemoEnvironmentFunctions>(m,STRATUM_DEMO_ENVIRONMENT_ID);
                    require(env.api->set(env.ctx,texture.c_str(),intensity,yaw,samples),"Set environment lighting");
#ifdef STRATUM_VULKAN_EDITOR
                    swapchain.setEnvironment(texture,intensity,yaw,samples);
                    materialPreview.setEnvironment(texture,intensity,yaw,samples);
#endif
                    dirty=true;result=true;
                }
                else if(method=="thumbnail")result=thumbnail(m,p,++tag);
                else if(method=="materialThumbnail")result=thumbnail(m,p,++tag,true
#ifdef STRATUM_VULKAN_EDITOR
                    ,&materialPreview
#endif
                );
                else if(method=="materialPreviewRelease"){
#ifdef STRATUM_VULKAN_EDITOR
                    materialPreview.reset();
#endif
                    result=true;
                }
#ifdef STRATUM_GPU_TEST_TOOL
                else if(method=="capture")result=capture(m,p,++tag);
#endif
                else if(method=="hwndYieldInput"&&hwnd){viewport.cancelInteraction(presentation,world);dirty=true;result=true;}
                else if(method=="hwndSuspend"&&hwnd){surfaceReady=false;presentation.suspend();drop.cancel();viewport.cancelInteraction(presentation,world);result=presentation.stats();}
                else if(method=="hwndConfigure"&&hwnd) {
                    auto next=p.at("frame");
                    const auto mode=next.at("mode").get<std::string>();
                    if(mode!="lit"&&mode!="unlit"&&mode!="wireframe"&&mode!="normals"&&mode!="depth")throw std::invalid_argument("Invalid shading mode");
                    if(p.at("editor").value("gameView",false))next["viewport"]["showGrid"]=false;
                    const auto aa=next.value("aa",std::string("off"));
                    const auto exposure=next.value("exposure",0.f);
                    if((aa!="off"&&aa!="fxaa"&&aa!="msaa2"&&aa!="msaa4")||!std::isfinite(exposure)||exposure<-4||exposure>4)
                        throw std::invalid_argument("Invalid render pipeline options");
                    if((next.contains("previewLighting")&&!next.at("previewLighting").is_boolean())||
                       (next.contains("sky")&&!next.at("sky").is_boolean()))throw std::invalid_argument("Invalid preview lighting options");
                    const auto shadowSize=next.value("shadowSize",1024u);
                    if(shadowSize!=0&&shadowSize!=1024&&shadowSize!=2048)throw std::invalid_argument("Invalid shadow size");
                    const auto rate=p.at("fps").get<unsigned>();
                    if(rate!=0&&rate!=15&&rate!=24&&rate!=30&&rate!=60)throw std::invalid_argument("Invalid native FPS limit");
                    presentation.setVsync(p.at("vsync").get<bool>());
                    const auto oldWidth=presentation.width(),oldHeight=presentation.height(),oldDpi=presentation.dpi();
                    surfaceReady=presentation.resize(p.at("surface"));
                    if(!surfaceReady||oldWidth!=presentation.width()||oldHeight!=presentation.height()||oldDpi!=presentation.dpi())
                        viewport.cancelInteraction(presentation,world);
                    if(surfaceReady) {
                        const auto quality=p.at("renderScale").get<double>();
                        if(quality!=.5&&quality!=.75&&quality!=1)throw std::invalid_argument("Invalid native render scale");
                        const auto size=editor::nativeExtent(presentation.width(),presentation.height(),quality);
                        if(!configured.is_null()&&(configured.value("width",0u)!=size[0]||configured.value("height",0u)!=size[1]))
                            viewport.cancelInteraction(presentation,world);
                        next["width"]=size[0];next["height"]=size[1];
                        surfaceReady=next["width"].get<uint32_t>()>=16&&next["height"].get<uint32_t>()>=16;
                        if(!surfaceReady)presentation.suspend();
                    }
                    if(!surfaceReady)drop.cancel();
                    else if(p.at("editor").value("modal",false)||p.at("editor").value("popup",false)||p.at("editor").value("gameView",false))drop.invalidatePreview();
                    viewport.configure(p.at("editor"),presentation,surfaceReady?next.at("width").get<float>()/next.at("height").get<float>():1.f,world);
                    configured=std::move(next);
                    fps=rate;paused=p.at("paused").get<bool>();dirty=true;++updates;
                    result={{"suspended",!surfaceReady},{"configuration",updates}};
                }
                else if(method=="hwndStatus"&&hwnd) {
                    result={{"stats",latest},{"surface",presentation.diagnostics()},
                            {"configures",updates},{"polls",++polls},{"targetExtentChanges",targetExtentChanges},
                            {"dropTarget",drop.supported()},{"selection",viewport.selection()},{"suspended",!surfaceReady},{"drag",drop.diagnostics()},{"events",viewport.takeEvents()},{"camera",viewport.cameraState()}};
                    if(const auto item=drop.take();item) {
                        const auto token=std::string(item->token.data(),item->token.size());
                        // A material was already ray-picked at release; never re-pick from a
                        // camera or screen rectangle that may have moved before this poll.
                        if(item->entity)result["drop"]={{"token",token},{"entity",item->entity}};
                        else if(surfaceReady)if(auto position=presentation.clientPoint(item->screen))
                            result["drop"]={{"token",token},{"placement",viewport.placement(*position,presentation)}};
                    }
                    if(benchmark.size()==1000){result["benchmark"]=std::move(benchmark);benchmark=nullptr;recorded=true;}
                }
                else if(method=="hwndFinishDrag"&&hwnd){drop.finish(p.at("token").get<std::string>());result=true;}
                else if(method=="hwndArmDrag"&&hwnd){
                    const auto token=p.at("token").get<std::string>();
                    Json material=nullptr;
                    if(p.value("materialx",false)){
                        if(p.contains("material"))throw std::invalid_argument("Conflicting material drop modes");
                        material={{"materialx",true}};
                    } else if(p.contains("material")) {
                        const auto& descriptor=p.at("material");
                        auto tint=descriptor.at("tint").get<std::array<float,3>>();
                        const auto preset=descriptor.at("preset").get<std::string>();
                        if(preset!="none"&&preset!="concrete"&&preset!="brick"&&preset!="steel"&&preset!="asphalt"&&preset!="tile")throw std::invalid_argument("Invalid drag material preset");
                        if(!std::ranges::all_of(tint,[](float v){return std::isfinite(v)&&v>=0&&v<=1;}))throw std::invalid_argument("Invalid drag material tint");
                        material={{"preset",preset},{"tint",{tint[0],tint[1],tint[2],1.f}},{"texture",descriptor.value("texture",std::string{})}};
                    }
                    if(!drop.arm(token,std::move(material)))throw std::runtime_error("Could not arm native asset drop target");
                    result=true;
                }
#ifdef STRATUM_GPU_TEST_TOOL
                else if(method=="frame"){const auto pixels=render(m,p,++tag,true);log.flush();binary_reply(id,pixels);continue;}
#else
                else if(method=="frame"||method=="capture")throw std::runtime_error("The editor viewport supports HWND presentation only");
#endif
                else if(method=="shaders"){result=Json::array();for(auto name:shaders){try{auto path=shader_path(name);result.push_back({{"name",name},{"bytes",fs::file_size(path)}});}catch(const std::exception&){}}}
                else if(method=="shader"){auto path=shader_path(p.at("name").get<std::string>());result={{"name",p.at("name")},{"source",read_text(path)}};}
                else if(method=="shutdown"){result={{"stopping",true}};stop=true;}
                else throw std::runtime_error("Unknown method");
                log.flush();reply(id,true,result);
            }catch(const std::exception& e){reply(id,false,e.what());}
        }
        drop.cancel();drop.shutdown();
#ifdef STRATUM_VULKAN_EDITOR
        materialPreview.reset();presentation.shutdown();swapchain.shutdown();
#else
        overlay.shutdown();presentation.shutdown();
#endif
        m.stop();log.flush();return 0;
    }catch(const std::exception& e){std::cerr<<"StratumEditorBridge: "<<e.what()<<'\n';return 1;}
}
