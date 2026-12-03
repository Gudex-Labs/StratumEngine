#include <stratum/core/module_manager.hpp>
#include <stratum/render_demo_inspect.h>
#include <stratum/render_demo_camera.h>
#include <stratum/render_demo_viewport.h>
#include <stratum/world.h>
#include <stratum/assets.h>
#include <stratum/render_demo_preview.h>
#include <cmath>
#include <chrono>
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
using namespace stratum;
using Json = nlohmann::json;
namespace {
constexpr auto version = "0.1.0-editor.p6";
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
constexpr std::array<const char*,4> shaders={"scene.vert","scene.frag","present.vert","present.frag"};
fs::path shader_path(const std::string& name) {
    if(std::find_if(shaders.begin(),shaders.end(),[&](const char* s){return name==s;})==shaders.end()) throw std::runtime_error("Unknown built-in shader");
    auto p=executable_directory()/"assets"/"renderer"/name;
    if(fs::is_symlink(fs::symlink_status(p))||!fs::is_regular_file(p)||fs::file_size(p)>1024*1024) throw std::runtime_error("Shader unavailable");
    return p;
}
Json stats(ModuleManager& m) {
    auto r=get<StratumRendererFunctions>(m,STRATUM_RENDERER_ID);
    StratumGpuInfo info{};info.size=sizeof(info);require(r.api->info(r.ctx,&info),"GPU info");
    StratumRenderStats s{};s.size=sizeof(s);require(r.api->stats(r.ctx,&s),"GPU stats");
    return {{"version",version},{"protocol",1},{"gpu",info.renderer},{"vendor",info.vendor},{"gl",info.version},{"draws",s.draws},{"triangles",s.triangles},{"frames",s.submitted_frames},{"errors",s.gl_errors},{"debugHigh",s.debug_high},{"storageBytes",s.storage_bytes}};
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
Json thumbnail(ModuleManager& m,const Json& args,uint64_t tag) {
    const auto type=args.at("primitive").get<std::string>();
    if(type!="cube"&&type!="sphere"&&type!="plane")throw std::invalid_argument("Unknown preview primitive");
    const uint32_t primitive=type=="cube"?STRATUM_WORLD_CUBE:type=="sphere"?STRATUM_WORLD_SPHERE:STRATUM_WORLD_PLANE;
    const auto preview=get<StratumDemoPreviewFunctions>(m,STRATUM_DEMO_PREVIEW_ID);
    StratumRenderHandle target{};
    require(preview.api->render(preview.ctx,primitive,tag,&target),"Render asset preview");
    const auto r=get<StratumRendererFunctions>(m,STRATUM_RENDERER_ID);
    constexpr uint32_t size=96,header=54;
    std::vector<uint8_t> rgba(size*size*4),bmp(header+size*size*3);
    require(r.api->read(r.ctx,target,rgba.data(),rgba.size()),"Read asset preview");
    const auto encode=[&](size_t at,uint32_t value){
        for(size_t i=0;i<4;++i)bmp[at+i]=static_cast<uint8_t>(value>>(i*8));
    };
    bmp[0]='B';bmp[1]='M';encode(2,static_cast<uint32_t>(bmp.size()));encode(10,header);
    encode(14,40);encode(18,size);encode(22,size);bmp[26]=1;bmp[28]=24;
    for(size_t i=0;i<rgba.size()/4;++i) {
        bmp[header+i*3]=rgba[i*4+2];bmp[header+i*3+1]=rgba[i*4+1];bmp[header+i*3+2]=rgba[i*4];
    }
    return {{"url","data:image/bmp;base64,"+base64(bmp)}};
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
Pixels render(ModuleManager& m,const Json& p,uint64_t tag,bool live) {
    const auto mode=p.at("mode").get<std::string>();const auto ortho=p.at("ortho").get<bool>();
    uint32_t value=mode=="lit"?STRATUM_LIT:mode=="unlit"?STRATUM_UNLIT:mode=="wireframe"?STRATUM_WIREFRAME:0;
    if(!value)throw std::runtime_error("Invalid shading mode");
    const uint32_t w=live?extent(p,"width",1280):800,h=live?extent(p,"height",960):450;
    if(uint64_t(w)*h>518400) throw std::runtime_error("Frame pixel budget exceeded");
    auto r=get<StratumRendererFunctions>(m,STRATUM_RENDERER_ID);
    StratumGpuTime time{};for(int i=0;i<64&&r.api->gpu_time(r.ctx,&time)==STRATUM_OK;++i){}
    const auto begin=std::chrono::steady_clock::now();
    StratumDemoFrame f{sizeof(f),w,h,0,0,value,ortho?1u:0u,0,tag};StratumRenderHandle target{};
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
    const auto submitted=std::chrono::steady_clock::now();
    std::vector<uint8_t> data(size_t(w)*h*4);require(r.api->read(r.ctx,target,data.data(),data.size()),"Read GPU target");
    const size_t stride=size_t(w)*4;for(size_t y=0;y<h/2;++y)std::swap_ranges(data.begin()+y*stride,data.begin()+(y+1)*stride,data.begin()+(h-1-y)*stride);
    const auto pixels_ready=std::chrono::steady_clock::now();
    auto metrics=stats(m);
    metrics["submitMs"]=std::chrono::duration<double,std::milli>(submitted-begin).count();
    metrics["readbackMs"]=std::chrono::duration<double,std::milli>(pixels_ready-submitted).count();
    return {w,h,std::move(data),std::move(metrics)};
}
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
}
int wmain(int argc,wchar_t** argv) {
    if(argc==2 && std::wstring_view(argv[1])==L"--version"){std::cout<<version<<'\n';return 0;}
    if(argc!=1){std::cerr<<"Unsupported arguments\n";return 2;}
    try {
#ifdef _WIN32
        if(_setmode(_fileno(stdout),_O_BINARY)==-1) throw std::runtime_error("Cannot enable binary stdout");
#endif
        Settings s; s.profile=Profile::editor;s.module_dir=executable_directory()/"modules";s.log_dir=user_directory()/"logs";s.validate();
        Logger log(s.log_dir,Level::info);SteadyClock clock;bool stop=false;ModuleManager m(log,s.workers,[&]{stop=true;},clock);
        m.start(s.module_dir,Profile::editor);uint64_t tag=0;std::string line;log.flush();reply(0,true,stats(m));
        while(!stop && std::getline(std::cin,line)) {
            uint64_t id=0;try {
                if(line.size()>STRATUM_WORLD_MAX_JSON+256u)throw std::runtime_error("Request too large");
                const auto q=Json::parse(line);id=q.at("id").get<uint64_t>();if(!id)throw std::runtime_error("Invalid request id");
                const auto method=q.at("method").get<std::string>();const auto p=q.value("params",Json::object());
                auto w=get<StratumWindowFunctions>(m,STRATUM_WINDOW_ID);require(w.api->pump(w.ctx),"Pump native window");
                Json result;
                if(method=="status")result=stats(m);
                else if(method=="objects"){
                    auto world=world_request(m,{{"command","get"}});
                    result=world.is_null()?objects(m):std::move(world.at("entities"));
                }
                else if(method=="world")result=world_request(m,p);
                else if(method=="assets")result=service_request<StratumAssetsFunctions>(m,STRATUM_ASSETS_ID,p);
                else if(method=="thumbnail")result=thumbnail(m,p,++tag);
                else if(method=="capture")result=capture(m,p,++tag);
                else if(method=="frame"){const auto pixels=render(m,p,++tag,true);log.flush();binary_reply(id,pixels);continue;}
                else if(method=="shaders"){result=Json::array();for(auto name:shaders){try{auto path=shader_path(name);result.push_back({{"name",name},{"bytes",fs::file_size(path)}});}catch(const std::exception&){}}}
                else if(method=="shader"){auto path=shader_path(p.at("name").get<std::string>());result={{"name",p.at("name")},{"source",read_text(path)}};}
                else if(method=="shutdown"){result={{"stopping",true}};stop=true;}
                else throw std::runtime_error("Unknown method");
                log.flush();reply(id,true,result);
            }catch(const std::exception& e){reply(id,false,e.what());}
        }
        m.stop();log.flush();return 0;
    }catch(const std::exception& e){std::cerr<<"StratumEditorBridge: "<<e.what()<<'\n';return 1;}
}
