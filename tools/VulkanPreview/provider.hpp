#pragma once
#include "scene.hpp"
#include <stratum/graphics.h>
#include <stratum/graph_program.h>
#include "graph_source.hpp"
#include <stratum/editor_grid_policy.hpp>
#include <stratum/render_demo_viewport.h>
#include <stratum/render_demo_preview.h>
#include <stratum/world.h>
#include <stratum/world_brush.h>
#include <stratum/texture_asset.h>
#include <stratum/world_texture.h>
#include <stratum/world_material_link.h>
#include <stratum/material_asset_service.h>
#include "world.hpp"
#include <map>
#include <functional>
#include <memory>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <limits>

// Isolated diagnostic implementation of the scene subset of Graphics v1.
// No OpenGL calls. CPU assembles transformed geometry once per loaded scene;
// rasterization and texture sampling take place in Vulkan.
namespace stratum::vkpreview {
struct ProviderVertex { Vertex v; float layer{},worldMapped{},unlit{},specular{.16f},shininess{36}; };
static_assert(sizeof(ProviderVertex)==68);
struct GraphRange {
    uint32_t first{},count{},program{}; // zero is the descriptor pipeline
    std::array<uint32_t,STRATUM_GRAPH_EXTRA_TEXTURES> extraLayers{};
};
struct Batch {
    std::vector<std::string> graphSources;
    std::vector<GraphRange> ranges;
    std::vector<ProviderVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<uint8_t> pixels=std::vector<uint8_t>(256*256*4,255);
    uint32_t layers=1,draws=0;
    float gridStep=1.f; unsigned gridPlane=0; bool grid=false;
    Mat4 vp=Mat4::Identity();
    Vec3 cameraEye=eye, sun{-.4f,-.32f,1};
    float clear[4]{.08f,.12f,.17f,1};
};
inline void appendPreview(Batch& out,const Geometry& g){
    for(const auto& v:g.vertices)out.vertices.push_back({v,0,0,0});
    out.indices=g.indices;
}
class Provider {
    struct Bytes { uint32_t kind{}; std::vector<uint8_t> data; };
    struct Texture { uint32_t w{},h{},format{}; std::vector<uint8_t> data; };
    std::map<uint64_t,Bytes> buffers;
    std::map<uint64_t,StratumMeshDesc> meshes;
    std::map<uint64_t,Texture> textures;
    std::map<uint64_t,std::pair<uint32_t,uint32_t>> targets;
    std::map<uint64_t,uint32_t> programs;
    struct GraphHandle {uint32_t index{},mapping{},extraTextures{};};
    std::map<uint64_t,GraphHandle> graphHandles;
    std::vector<std::string> graphSources;
    std::map<uint64_t,uint32_t> layers;
    uint64_t next=1; bool recording=false;
    std::thread::id owner=std::this_thread::get_id();
    template<class F> static StratumResult call(void* p,F f) noexcept {
        if(!p)return STRATUM_INVALID;auto& s=*static_cast<Provider*>(p);
        if(s.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
        try{return f(s);}catch(const std::exception& e){std::cerr<<"Vulkan provider: "<<e.what()<<'\n';return STRATUM_INVALID;}catch(...){return STRATUM_FAILED;}
    }
    static void check(bool b,const char* m){if(!b)throw std::invalid_argument(m);}
    template<class T> static T field(const Bytes& b,size_t base,uint32_t offset,T fallback){
        if(offset==STRATUM_NO_ATTRIBUTE)return fallback;
        check(base<=b.data.size()&&offset<=b.data.size()-base&&sizeof(T)<=b.data.size()-base-offset,"vertex attribute range");
        T v;std::memcpy(&v,b.data.data()+base+offset,sizeof(v));return v;
    }
    uint32_t layer(uint64_t h){
        if(!h)return 0;if(auto i=layers.find(h);i!=layers.end())return i->second;
        const auto& t=textures.at(h);check(batch.layers<16,"texture array layer limit");
        const auto n=batch.layers++;layers[h]=n;const auto base=batch.pixels.size();batch.pixels.resize(base+256*256*4);
        for(uint32_t y=0;y<256;++y)for(uint32_t x=0;x<256;++x){
            auto src=(size_t(y*t.h/256)*t.w+x*t.w/256)*4;auto dst=base+(size_t(y)*256+x)*4;
            std::copy_n(t.data.data()+src,4,batch.pixels.data()+dst);
            if(t.format==STRATUM_RGBA8)for(int c=0;c<3;++c){float a=batch.pixels[dst+c]/255.f;float b=a<=.0031308f?12.92f*a:1.055f*std::pow(a,1/2.4f)-.055f;batch.pixels[dst+c]=static_cast<uint8_t>(std::clamp(b,0.f,1.f)*255+.5f);}
        }return n;
    }
public:
    Batch batch;
    static StratumResult STRATUM_CALL buffer(void* p,const StratumBufferDesc* d,StratumRenderHandle* out) noexcept {return call(p,[&](Provider& s){check(d&&out&&d->size==sizeof(*d)&&d->bytes&&d->bytes<=128ull*1024*1024&&(d->kind==STRATUM_VERTEX_BUFFER||d->kind==STRATUM_INDEX_BUFFER),"buffer descriptor");Bytes b{d->kind,std::vector<uint8_t>(size_t(d->bytes))};if(d->data)std::memcpy(b.data.data(),d->data,b.data.size());*out=s.next++;s.buffers.emplace(*out,std::move(b));return STRATUM_OK;});}
    static StratumResult STRATUM_CALL update(void* p,StratumRenderHandle h,uint64_t offset,const void* data,uint64_t bytes) noexcept {return call(p,[&](Provider& s){auto& b=s.buffers.at(h).data;check(data&&offset<=b.size()&&bytes<=b.size()-offset,"buffer update");std::memcpy(b.data()+size_t(offset),data,size_t(bytes));return STRATUM_OK;});}
    static StratumResult STRATUM_CALL mesh(void* p,const StratumMeshDesc* d,StratumRenderHandle* out) noexcept {return call(p,[&](Provider& s){check(d&&out&&d->size==sizeof(*d)&&d->vertex_count&&d->stride>=12&&(d->topology==STRATUM_TRIANGLES||d->topology==STRATUM_LINES),"mesh descriptor");auto& v=s.buffers.at(d->vertices);check(v.kind==STRATUM_VERTEX_BUFFER&&uint64_t(d->stride)*d->vertex_count<=v.data.size(),"vertex buffer size");auto attr=[&](uint32_t off,uint32_t n){return off==STRATUM_NO_ATTRIBUTE||(off<=d->stride&&n<=d->stride-off);};check(d->position!=STRATUM_NO_ATTRIBUTE&&attr(d->position,12)&&attr(d->normal,12)&&attr(d->uv,8)&&attr(d->color,16),"attribute offsets");if(d->index_count){auto& i=s.buffers.at(d->indices);check(i.kind==STRATUM_INDEX_BUFFER&&uint64_t(d->index_count)*4<=i.data.size(),"index buffer size");}*out=s.next++;s.meshes.emplace(*out,*d);return STRATUM_OK;});}
    static StratumResult STRATUM_CALL texture(void* p,const StratumTextureDesc* d,StratumRenderHandle* out) noexcept {return call(p,[&](Provider& s){check(d&&out&&d->size==sizeof(*d)&&d->rgba&&d->width&&d->height&&d->width<=STRATUM_TEXTURE_MAX_SIDE&&d->height<=STRATUM_TEXTURE_MAX_SIDE&&d->stride>=d->width*4&&uint64_t(d->stride)*d->height<=d->bytes&&d->bytes<=256ull*1024*1024&&(d->format==STRATUM_RGBA8||d->format==STRATUM_SRGBA8),"preview texture descriptor");Texture t{d->width,d->height,d->format,std::vector<uint8_t>(size_t(d->width)*d->height*4)};for(uint32_t y=0;y<d->height;++y)std::memcpy(t.data.data()+size_t(y)*d->width*4,static_cast<const uint8_t*>(d->rgba)+size_t(y)*d->stride,d->width*4);*out=s.next++;s.textures.emplace(*out,std::move(t));return STRATUM_OK;});}
    static StratumResult STRATUM_CALL program(void* p,uint32_t kind,StratumRenderHandle* out) noexcept {return call(p,[&](Provider& s){check(out&&kind==STRATUM_BUILTIN_WORLD_ALBEDO,"builtin shader");*out=s.next++;s.programs[*out]=kind;return STRATUM_OK;});}
    static StratumResult STRATUM_CALL graphBegin(void* p) noexcept {return call(p,[](Provider& s){check(!s.recording,"graph batch during frame");s.graphHandles.clear();s.graphSources.clear();return STRATUM_OK;});}
    static StratumResult STRATUM_CALL graphGet(void* p,const char* bytes,uint32_t n,uint32_t mapping,StratumRenderHandle* out) noexcept {return call(p,[&](Provider& s){
        check(!s.recording&&bytes&&n&&n<=STRATUM_GRAPH_PROGRAM_MAX_JSON&&mapping<=1&&out,"graph program request");
        const auto program=materials::shader::lower(materials::Json::parse(bytes,bytes+n));
        auto code=graph::body(program);
        const auto extra=program.bindings.empty()?0u:static_cast<uint32_t>(program.bindings.size()-1);
        auto found=std::find(s.graphSources.begin(),s.graphSources.end(),code);
        if(found==s.graphSources.end()){if(s.graphSources.size()>=graph::capacity)return STRATUM_BUSY;s.graphSources.push_back(std::move(code));found=std::prev(s.graphSources.end());}
        const auto index=static_cast<uint32_t>(found-s.graphSources.begin())+1;
        for(const auto& [h,g]:s.graphHandles)if(g.index==index&&g.mapping==mapping){*out=h;return STRATUM_OK;}
        *out=s.next++;s.graphHandles.emplace(*out,GraphHandle{index,mapping,extra});return STRATUM_OK;
    });}
    // GPU stats are owned by Preview, not the CPU submission service.
    static StratumResult STRATUM_CALL graphStats(void*,StratumGraphProgramStats*) noexcept{return STRATUM_WRONG_STATE;}
    inline static const StratumGraphProgramFunctions graphApi{graphBegin,graphGet,graphStats};
    static StratumResult STRATUM_CALL target(void* p,uint32_t w,uint32_t h,StratumRenderHandle* out) noexcept {return call(p,[&](Provider& s){check(w&&h&&out,"target extent");*out=s.next++;s.targets[*out]={w,h};return STRATUM_OK;});}
    static StratumResult STRATUM_CALL resize(void* p,StratumRenderHandle h,uint32_t w,uint32_t y) noexcept {return call(p,[&](Provider& s){check(w&&y,"target extent");s.targets.at(h)={w,y};return STRATUM_OK;});}
    static StratumResult STRATUM_CALL destroy(void* p,StratumRenderHandle h) noexcept {return call(p,[&](Provider& s){for(auto& [id,m]:s.meshes){(void)id;if(m.vertices==h||m.indices==h)return STRATUM_CONFLICT;}return (s.buffers.erase(h)+s.meshes.erase(h)+s.textures.erase(h)+s.programs.erase(h)+s.targets.erase(h))?STRATUM_OK:STRATUM_NOT_FOUND;});}
    static StratumResult STRATUM_CALL begin(void* p,const StratumRenderFrame* f) noexcept {return call(p,[&](Provider& s){check(f&&f->size==sizeof(*f)&&s.targets.contains(f->target)&&!s.recording,"begin frame");s.batch=Batch{};s.batch.graphSources=s.graphSources;s.layers.clear();std::copy_n(f->view_projection,16,s.batch.vp.data());s.batch.cameraEye={f->eye[0],f->eye[1],f->eye[2]};s.batch.sun={f->light[0],f->light[1],f->light[2]};std::copy_n(f->clear,4,s.batch.clear);s.recording=true;return STRATUM_OK;});}
    static StratumResult STRATUM_CALL draw(void* p,const StratumDraw* d) noexcept {
        return drawGraphTextures(p,d,nullptr,0);
    }
    static StratumResult STRATUM_CALL drawGraphTextures(void* p,const StratumDraw* d,const StratumRenderHandle* textures,uint32_t extraCount) noexcept {return call(p,[&](Provider& s){check(d&&d->size==sizeof(*d)&&s.recording&&(d->mode==STRATUM_LIT||d->mode==STRATUM_UNLIT||d->mode==STRATUM_WIREFRAME||d->mode==STRATUM_NORMALS||d->mode==STRATUM_DEPTH),"only scene triangle submission supported");const auto& m=s.meshes.at(d->mesh);check(m.topology==STRATUM_TRIANGLES,"line rendering not implemented");const auto& b=s.buffers.at(m.vertices);const uint32_t count=m.index_count?m.index_count:m.vertex_count;check(count%3==0&&s.batch.vertices.size()+m.vertex_count<=2'000'000&&s.batch.indices.size()+count<=6'000'000,"triangle batch limit");Mat4 model;std::copy_n(d->model,16,model.data());auto normal=TryNormalMatrix(model);check(normal.has_value(),"singular model transform");const auto base=static_cast<uint32_t>(s.batch.vertices.size());const auto l=s.layer(d->texture);const auto graphHandle=s.graphHandles.find(d->program);const uint32_t graphIndex=graphHandle==s.graphHandles.end()?0u:graphHandle->second.index;const auto expected=graphIndex?graphHandle->second.extraTextures:0u;
        check(extraCount<=STRATUM_GRAPH_EXTRA_TEXTURES&&extraCount==expected&&(!extraCount||textures),"graph texture bindings");
        std::array<uint32_t,STRATUM_GRAPH_EXTRA_TEXTURES> extraLayers{};
        for(uint32_t slot=0;slot<extraCount;++slot){
            check(textures[slot]!=0,"missing graph texture binding");
            extraLayers[slot]=s.layer(textures[slot]);
        }
        const bool mapping=graphIndex?graphHandle->second.mapping!=0:d->program!=0;if(d->program&&!graphIndex)check(s.programs.contains(d->program),"unknown program");const auto first=static_cast<uint32_t>(s.batch.indices.size());for(uint32_t i=0;i<count;++i){uint32_t idx=i;if(m.index_count)std::memcpy(&idx,s.buffers.at(m.indices).data.data()+size_t(i)*4,4);check(idx<m.vertex_count,"index out of range");}for(uint32_t i=0;i<m.vertex_count;++i){const auto at=size_t(i)*m.stride;Vertex v;v.position=TransformPointAffine(model,field(b,at,m.position,Vec3{}));v.normal=TryNormalize(*normal*field(b,at,m.normal,Up)).value_or(Up);v.uv=field(b,at,m.uv,Vec2{});v.color=field(b,at,m.color,Vec4{1,1,1,1});for(size_t c=0;c<4;++c)v.color[c]*=d->tint[c];s.batch.vertices.push_back({v,float(l),mapping?1.f:0.f,d->mode==STRATUM_NORMALS?2.f:d->mode==STRATUM_DEPTH?3.f:d->mode!=STRATUM_LIT?1.f:0.f,d->specular,d->shininess});}for(uint32_t i=0;i<count;++i){uint32_t idx=i;if(m.index_count)std::memcpy(&idx,s.buffers.at(m.indices).data.data()+size_t(i)*4,4);s.batch.indices.push_back(base+idx);}if(!s.batch.ranges.empty()&&s.batch.ranges.back().program==graphIndex&&s.batch.ranges.back().extraLayers==extraLayers)s.batch.ranges.back().count+=count;else s.batch.ranges.push_back({first,count,graphIndex,extraLayers});++s.batch.draws;return STRATUM_OK;});}
    static StratumResult STRATUM_CALL end(void* p,uint32_t,uint32_t) noexcept {return call(p,[](Provider& s){check(s.recording,"end without begin");s.recording=false;s.graphSources.clear();s.graphHandles.clear();return STRATUM_OK;});}
    static StratumResult STRATUM_CALL prepare(void* p,const StratumRenderFrame*,const float*,uint32_t,const StratumDraw*,uint32_t) noexcept {return call(p,[](Provider&){return STRATUM_OK;});} // preview direct lighting only, no shadow pass
    static StratumResult STRATUM_CALL grid(void* p,const StratumEditorGridDesc* d) noexcept{return call(p,[&](Provider& s){check(s.recording&&stratum::grid::valid(d),"grid descriptor");s.batch.grid=true;s.batch.gridPlane=d->plane;s.batch.gridStep=d->base_step;return STRATUM_OK;});}
    static StratumResult STRATUM_CALL unsupportedPipeline(void*,const StratumPipelineOptions*) noexcept{return STRATUM_WRONG_STATE;}
    static StratumResult STRATUM_CALL unsupportedPipelineInfo(void*,StratumPipelineInfo*) noexcept{return STRATUM_WRONG_STATE;}
    static StratumResult STRATUM_CALL unsupportedLighting(void*,const StratumEditorLightingOptions*) noexcept{return STRATUM_WRONG_STATE;}
    static StratumResult STRATUM_CALL unsupportedLightingInfo(void*,StratumEditorLightingInfo*) noexcept{return STRATUM_WRONG_STATE;}
    static StratumResult STRATUM_CALL unsupportedRead(void*,StratumRenderHandle,uint8_t*,uint64_t) noexcept{return STRATUM_WRONG_STATE;}
    static StratumResult STRATUM_CALL unsupportedCaps(void*,StratumGraphicsCaps*) noexcept{return STRATUM_WRONG_STATE;}
    static StratumResult STRATUM_CALL unsupportedStats(void*,StratumGraphicsStats*) noexcept{return STRATUM_WRONG_STATE;}
    static StratumResult STRATUM_CALL unsupportedTime(void*,StratumGpuTime*) noexcept{return STRATUM_NOT_FOUND;}
    inline static const StratumGraphTextureDrawFunctions graphTextureApi{drawGraphTextures};
    inline static const StratumGraphicsFunctions api{buffer,update,mesh,texture,program,target,resize,destroy,unsupportedPipeline,unsupportedPipelineInfo,unsupportedLighting,prepare,unsupportedLightingInfo,begin,draw,grid,end,unsupportedRead,unsupportedCaps,unsupportedStats,unsupportedTime};
};
// RenderDemo's real module implementation is linked into this standalone tool;
// the registry is local to the tool, never the production Core service registry.
extern "C" STRATUM_EXPORT StratumResult STRATUM_CALL StratumQueryModule(uint32_t,StratumModuleApi*) noexcept;
class Gallery {
    std::unique_ptr<stratum::world::World> world;
    using Resolver=std::function<StratumResult(const char*,uint32_t,StratumService&)>;
    Resolver external;
    Provider provider;
    std::map<std::string,StratumService> services;
    StratumHostApi host{}; StratumModuleApi demo{};void* instance{}; bool started=false;
    static void check(StratumResult r,const char* msg){if(r!=STRATUM_OK)throw std::runtime_error(std::string(msg)+": "+std::to_string(r));}
    static StratumResult STRATUM_CALL visit(void* p,StratumWorldVisitor cb,void* out) noexcept {try{return static_cast<stratum::world::World*>(p)->visit(cb,out);}catch(...){return STRATUM_FAILED;}}
    static StratumResult STRATUM_CALL brush(void* p,StratumWorldBrushReply cb,void* out) noexcept {try{return static_cast<stratum::world::World*>(p)->brush_mesh(cb,out);}catch(...){return STRATUM_FAILED;}}
    static StratumResult STRATUM_CALL surfaces(void* p,StratumBrushSurfaceReply cb,void* out) noexcept {try{return static_cast<stratum::world::World*>(p)->brush_surface_batches(cb,out);}catch(...){return STRATUM_FAILED;}}
    static StratumResult STRATUM_CALL material(void* p,uint64_t id,uint32_t* out) noexcept {try{return static_cast<stratum::world::World*>(p)->preview_material(id,out);}catch(...){return STRATUM_FAILED;}}
    static StratumResult STRATUM_CALL meshTexture(void* p,uint64_t id,char* out,uint32_t n) noexcept {try{return static_cast<stratum::world::World*>(p)->mesh_texture(id,out,n);}catch(...){return STRATUM_FAILED;}}
    static StratumResult STRATUM_CALL surfaceTexture(void* p,uint64_t serial,uint32_t index,char* out,uint32_t n) noexcept {try{return static_cast<stratum::world::World*>(p)->surface_texture(serial,index,out,n);}catch(...){return STRATUM_FAILED;}}
    inline static const StratumWorldTextureFunctions textureRefs{meshTexture,surfaceTexture};
    static StratumResult STRATUM_CALL meshLink(void* p,uint64_t id,char* out,uint32_t n) noexcept {try{return static_cast<stratum::world::World*>(p)->mesh_material_link(id,out,n);}catch(...){return STRATUM_FAILED;}}
    static StratumResult STRATUM_CALL surfaceLink(void* p,uint64_t serial,uint32_t index,char* out,uint32_t n) noexcept {try{return static_cast<stratum::world::World*>(p)->surface_material_link(serial,index,out,n);}catch(...){return STRATUM_FAILED;}}
    inline static const StratumWorldMaterialLinkFunctions linkRefs{meshLink,surfaceLink};
    static StratumResult STRATUM_CALL reg(void* p,const char* id,const StratumService* svc,StratumToken* token) noexcept {try{auto& s=*static_cast<Gallery*>(p);if(!id||!svc||!token||s.services.contains(id))return STRATUM_INVALID;s.services.emplace(id,*svc);*token=s.services.size();return STRATUM_OK;}catch(...){return STRATUM_FAILED;}}
    static StratumResult STRATUM_CALL query(void* p,const char* id,uint32_t v,StratumService* out) noexcept {try{auto& s=*static_cast<Gallery*>(p);if(!id||!out||out->size!=sizeof(*out))return STRATUM_INVALID;auto i=s.services.find(id);if(i==s.services.end()){if(s.external&&(std::string_view(id)==STRATUM_WORLD_ID||std::string_view(id)==STRATUM_WORLD_BRUSH_ID||std::string_view(id)==STRATUM_WORLD_PREVIEW_MATERIAL_ID||std::string_view(id)==STRATUM_WORLD_BRUSH_SURFACE_ID||std::string_view(id)==STRATUM_WORLD_TEXTURE_ID||std::string_view(id)==STRATUM_TEXTURE_ASSET_ID||std::string_view(id)==STRATUM_WORLD_MATERIAL_LINK_ID||std::string_view(id)==STRATUM_MATERIAL_ASSET_SERVICE_ID||std::string_view(id)==STRATUM_MATERIAL_GRAPH_ASSET_ID))return s.external(id,v,*out);return STRATUM_NOT_FOUND;}if(i->second.version!=v)return STRATUM_NOT_FOUND;*out=i->second;return STRATUM_OK;}catch(...){return STRATUM_FAILED;}}
    static void STRATUM_CALL log(void*,uint32_t,const char* text){std::cerr<<"RenderDemo: "<<text<<'\n';}
    inline static const StratumWorldFunctions worldApi{nullptr,visit};
    inline static const StratumWorldBrushFunctions brushApi{brush};
    inline static const StratumBrushSurfaceFunctions surfaceApi{surfaces};
    inline static const StratumWorldPreviewMaterialFunctions materialApi{material};
    template<class T> void add(const char* id,const T& api,void* ctx){services.emplace(id,StratumService{sizeof(StratumService),1,&api,ctx,sizeof(T)});}
    static stratum::world::Json read(const std::filesystem::path& path){std::ifstream f(path,std::ios::binary);if(!f)throw std::runtime_error("Cannot open gallery file");return stratum::world::Json::parse(f);}
public:
    Gallery(){host.size=sizeof(host);host.abi_version=STRATUM_ABI_VERSION;host.context=this;host.log=log;host.register_service=reg;host.query_service=query;add(STRATUM_GRAPHICS_ID,Provider::api,&provider);add(STRATUM_GRAPH_PROGRAM_ID,Provider::graphApi,&provider);add(STRATUM_GRAPH_TEXTURE_DRAW_ID,Provider::graphTextureApi,&provider);}
    Gallery(const Gallery&)=delete;Gallery& operator=(const Gallery&)=delete;
    ~Gallery(){if(instance){if(started)demo.stop(instance);demo.shutdown(instance);demo.destroy(instance);}}
    void startDemo(){if(instance)throw std::logic_error("RenderDemo already started");demo.size=sizeof(demo);check(StratumQueryModule(STRATUM_ABI_VERSION,&demo),"RenderDemo query");check(demo.create(&host,&instance),"RenderDemo create");check(demo.initialize(instance),"RenderDemo init");check(demo.start(instance),"RenderDemo start");started=true;}
    void attach(Resolver resolver){if(world||instance||!resolver)throw std::logic_error("Invalid shared World attachment");external=std::move(resolver);startDemo();}
    size_t load(const std::filesystem::path& root){if(world||instance||external)throw std::logic_error("Gallery already attached");world=std::make_unique<stratum::world::World>();add(STRATUM_WORLD_ID,worldApi,world.get());add(STRATUM_WORLD_BRUSH_ID,brushApi,world.get());add(STRATUM_WORLD_BRUSH_SURFACE_ID,surfaceApi,world.get());add(STRATUM_WORLD_PREVIEW_MATERIAL_ID,materialApi,world.get());add(STRATUM_WORLD_TEXTURE_ID,textureRefs,world.get());add(STRATUM_WORLD_MATERIAL_LINK_ID,linkRefs,world.get());auto scene=read(root/"Maps/Untitled.stratumscene");auto manifest=read(root/"Source Lighting Gallery.stratum");world->request("load",{{"project",manifest.at("id")},{"scene",scene}});startDemo();return scene.at("entities").size();}
    stratum::world::Json request(std::string_view command,const stratum::world::Json& args){if(!world)throw std::logic_error("Shared World is edited through the bridge");return world->request(command,args);}
    Batch submit(const StratumDemoFrame& f,const StratumDemoViewport& v){StratumService svc{sizeof(svc)};check(query(this,STRATUM_DEMO_VIEWPORT_ID,1,&svc),"RenderDemo viewport service");StratumRenderHandle frameTarget{};check(static_cast<const StratumDemoViewportFunctions*>(svc.functions)->frame(svc.context,&f,&v,&frameTarget),"RenderDemo frame");return provider.batch;}
    Batch materialPreview(uint32_t primitive,uint32_t material,const std::array<float,4>& tint,const char* texture=""){
        check(Provider::graphBegin(&provider),"Reset preview graph batch");StratumService svc{sizeof(svc)};check(query(this,STRATUM_DEMO_MATERIAL_PREVIEW_ID,1,&svc),"Material preview service");
        if(svc.functions_size!=sizeof(StratumDemoMaterialPreviewFunctions))throw std::runtime_error("Material preview ABI");
        StratumRenderHandle target{};check(static_cast<const StratumDemoMaterialPreviewFunctions*>(svc.functions)->render(svc.context,primitive,material,tint.data(),texture,77,&target),"Material preview");
        return provider.batch;
    }
    Batch materialView(uint32_t primitive,uint32_t material,const std::array<float,4>& tint,const StratumDemoMaterialView& view,const char* texture=""){
        check(Provider::graphBegin(&provider),"Reset preview graph batch");StratumService svc{sizeof(svc)};check(query(this,STRATUM_DEMO_MATERIAL_VIEW_ID,1,&svc),"Material view service");
        if(svc.functions_size!=sizeof(StratumDemoMaterialViewFunctions))throw std::runtime_error("Material view ABI");
        StratumRenderHandle target{};check(static_cast<const StratumDemoMaterialViewFunctions*>(svc.functions)->render(svc.context,primitive,material,tint.data(),texture,&view,78,&target),"Material view");return provider.batch;
    }
    Batch graphView(uint32_t primitive,uint32_t material,const std::array<float,4>& tint,const StratumDemoMaterialView* view,const char* texture,std::string_view json){
        StratumService svc{sizeof(svc)};check(query(this,STRATUM_DEMO_GRAPH_VIEW_ID,1,&svc),"Material graph view service");
        if(svc.functions_size!=sizeof(StratumDemoGraphViewFunctions)||json.empty()||json.size()>STRATUM_GRAPH_PROGRAM_MAX_JSON)throw std::runtime_error("Material graph view ABI/input");
        StratumRenderHandle target{};check(static_cast<const StratumDemoGraphViewFunctions*>(svc.functions)->render(svc.context,primitive,material,tint.data(),texture,view,json.data(),static_cast<uint32_t>(json.size()),79,&target),"Material graph view");return provider.batch;
    }
    Batch render(uint32_t w,uint32_t h,bool lab=false){StratumService svc{sizeof(svc)};check(query(this,STRATUM_DEMO_VIEWPORT_ID,1,&svc),"RenderDemo viewport service");StratumDemoFrame f{sizeof(f),w,h,w,h,STRATUM_LIT,0,0,1};StratumDemoViewport v{sizeof(v),{sizeof(StratumDemoCamera),{-1750,-1700,1200},{-200,0,100},1700},{0,0,1},62,0};if(lab){v.camera.eye[0]=600;v.camera.eye[1]=-700;v.camera.eye[2]=420;v.camera.target[0]=900;v.camera.target[1]=50;v.camera.target[2]=140;}StratumRenderHandle frameTarget{};check(static_cast<const StratumDemoViewportFunctions*>(svc.functions)->frame(svc.context,&f,&v,&frameTarget),"RenderDemo frame");return provider.batch;}
};
}
