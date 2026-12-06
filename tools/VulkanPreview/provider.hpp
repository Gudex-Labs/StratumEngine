#pragma once
#include <stratum/materialx_environment.hpp>
#include <stratum/materialx_pass.hpp>
#include "scene.hpp"
#include <stratum/graphics.h>
#include <stratum/materialx_graphics.h>
#include <stratum/editor_grid_policy.hpp>
#include <stratum/render_demo_viewport.h>
#include <stratum/render_demo_preview.h>
#include <stratum/world.h>
#include <stratum/world_brush.h>
#include <stratum/texture_asset.h>
#include <stratum/texture_sampler.hpp>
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
struct TextureImage {
    uint32_t width{},height{},format{};
    bool linear{},repeat{},mipmaps{};
    std::vector<uint8_t> data;
    uint32_t filter=2,addressU=1,addressV=1,anisotropy=1;
    bool operator==(const TextureImage&) const = default;
};
using TextureSlots=std::array<uint32_t,8>;
inline const auto whiteTexture=std::make_shared<const TextureImage>(
    TextureImage{1,1,STRATUM_SRGBA8,true,true,false,{255,255,255,255}});
struct TextureRange {
    uint32_t first{},count{};
    TextureSlots textures{};
    int32_t mxDraw=-1; // diagnostic/shadow range paired with a native MaterialX draw
};
// Backend-neutral capture of the real RenderDemo MaterialX draw. CPU only.
struct MxPreviewVertex { Vertex base; Vec3 tangent,bitangent; };
struct MxCapture {
    std::vector<MxPreviewVertex> vertices;
    std::vector<uint32_t> indices;
    std::map<std::string,std::shared_ptr<const TextureImage>> samplers;
    Mat4 model=Mat4::Identity(),vp=Mat4::Identity();
    Vec3 eye{},light{};std::array<float,4> clear{};
    StratumMxEnvironment environment=stratum::mxenv::defaults;
    StratumMxRenderState render{};
    Vec3 sortCenter{};
};
struct MxSceneDraw {
    std::shared_ptr<const nlohmann::json> report;
    MxCapture draw;
};
struct Batch {
    std::vector<TextureRange> ranges;
    std::vector<MxSceneDraw> mxDraws;
    std::vector<ProviderVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<std::shared_ptr<const TextureImage>> textures{whiteTexture};
    uint32_t draws=0,mxRejected=0;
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
    std::map<uint64_t,Bytes> buffers;
    std::map<uint64_t,StratumMeshDesc> meshes;
    std::map<uint64_t,StratumMxMeshDesc> mxMeshes;
    struct MxProgram {std::vector<std::string> names;std::shared_ptr<const nlohmann::json> report;};
    std::map<uint64_t,MxProgram> mxPrograms;
    int32_t mxRange=-1;
    std::map<uint64_t,std::shared_ptr<const TextureImage>> textures;
    std::map<uint64_t,std::pair<uint32_t,uint32_t>> targets;
    std::map<uint64_t,uint32_t> programs;
    std::map<uint64_t,uint32_t> images;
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
    uint32_t imageIndex(uint64_t handle){
        if(!handle)return 0;
        if(auto it=images.find(handle);it!=images.end())return it->second;
        const auto index=static_cast<uint32_t>(batch.textures.size());
        batch.textures.push_back(textures.at(handle));
        images.emplace(handle,index);
        return index;
    }
public:
    Batch batch;
    MxCapture mxCapture;
    static StratumResult STRATUM_CALL buffer(void* p,const StratumBufferDesc* d,StratumRenderHandle* out) noexcept {return call(p,[&](Provider& s){check(d&&out&&d->size==sizeof(*d)&&d->bytes&&d->bytes<=128ull*1024*1024&&(d->kind==STRATUM_VERTEX_BUFFER||d->kind==STRATUM_INDEX_BUFFER),"buffer descriptor");Bytes b{d->kind,std::vector<uint8_t>(size_t(d->bytes))};if(d->data)std::memcpy(b.data.data(),d->data,b.data.size());*out=s.next++;s.buffers.emplace(*out,std::move(b));return STRATUM_OK;});}
    static StratumResult STRATUM_CALL update(void* p,StratumRenderHandle h,uint64_t offset,const void* data,uint64_t bytes) noexcept {return call(p,[&](Provider& s){auto& b=s.buffers.at(h).data;check(data&&offset<=b.size()&&bytes<=b.size()-offset,"buffer update");std::memcpy(b.data()+size_t(offset),data,size_t(bytes));return STRATUM_OK;});}
    static StratumResult STRATUM_CALL mesh(void* p,const StratumMeshDesc* d,StratumRenderHandle* out) noexcept {return call(p,[&](Provider& s){check(d&&out&&d->size==sizeof(*d)&&d->vertex_count&&d->stride>=12&&(d->topology==STRATUM_TRIANGLES||d->topology==STRATUM_LINES),"mesh descriptor");auto& v=s.buffers.at(d->vertices);check(v.kind==STRATUM_VERTEX_BUFFER&&uint64_t(d->stride)*d->vertex_count<=v.data.size(),"vertex buffer size");auto attr=[&](uint32_t off,uint32_t n){return off==STRATUM_NO_ATTRIBUTE||(off<=d->stride&&n<=d->stride-off);};check(d->position!=STRATUM_NO_ATTRIBUTE&&attr(d->position,12)&&attr(d->normal,12)&&attr(d->uv,8)&&attr(d->color,16),"attribute offsets");if(d->index_count){auto& i=s.buffers.at(d->indices);check(i.kind==STRATUM_INDEX_BUFFER&&uint64_t(d->index_count)*4<=i.data.size(),"index buffer size");}*out=s.next++;s.meshes.emplace(*out,*d);return STRATUM_OK;});}
    static StratumResult STRATUM_CALL texture(void* p,const StratumTextureDesc* d,StratumRenderHandle* out) noexcept {
        return call(p,[&](Provider& s){
            check(d&&out&&stratum::render::valid_texture_sampler(*d)&&d->rgba&&d->width&&d->height&&
                d->width<=STRATUM_TEXTURE_MAX_SIDE&&d->height<=STRATUM_TEXTURE_MAX_SIDE&&
                (d->format==STRATUM_RGBA8||d->format==STRATUM_SRGBA8||d->format==STRATUM_RGBA16F),
                "preview texture descriptor");
            const auto rowBytes=d->width*(d->format==STRATUM_RGBA16F?8u:4u);
            check(d->stride>=rowBytes&&uint64_t(d->stride)*d->height<=d->bytes&&
                d->bytes<=512ull*1024*1024,"preview texture data size");
            auto image=std::make_shared<TextureImage>(TextureImage{d->width,d->height,d->format,
                d->linear_filter!=0,d->repeat!=0,d->mipmaps!=0,std::vector<uint8_t>(size_t(rowBytes)*d->height)});
            const auto sampler=stratum::render::texture_sampler(*d);
            image->filter=sampler.filter;image->addressU=sampler.addressU;image->addressV=sampler.addressV;image->anisotropy=sampler.anisotropy;
            const auto* source=static_cast<const uint8_t*>(d->rgba);
            for(uint32_t y=0;y<d->height;++y)
                std::memcpy(image->data.data()+size_t(y)*rowBytes,source+size_t(y)*d->stride,rowBytes);
            *out=s.next++;
            s.textures.emplace(*out,std::move(image));
            return STRATUM_OK;
        });
    }
    static StratumResult STRATUM_CALL program(void* p,uint32_t kind,StratumRenderHandle* out) noexcept {return call(p,[&](Provider& s){check(out&&kind==STRATUM_BUILTIN_WORLD_ALBEDO,"builtin shader");*out=s.next++;s.programs[*out]=kind;return STRATUM_OK;});}
    static StratumResult STRATUM_CALL target(void* p,uint32_t w,uint32_t h,StratumRenderHandle* out) noexcept {return call(p,[&](Provider& s){check(w&&h&&out,"target extent");*out=s.next++;s.targets[*out]={w,h};return STRATUM_OK;});}
    static StratumResult STRATUM_CALL resize(void* p,StratumRenderHandle h,uint32_t w,uint32_t y) noexcept {return call(p,[&](Provider& s){check(w&&y,"target extent");s.targets.at(h)={w,y};return STRATUM_OK;});}
    static StratumResult STRATUM_CALL destroy(void* p,StratumRenderHandle h) noexcept {return call(p,[&](Provider& s){for(auto& [id,m]:s.meshes){(void)id;if(m.vertices==h||m.indices==h)return STRATUM_CONFLICT;}s.mxMeshes.erase(h);return (s.buffers.erase(h)+s.meshes.erase(h)+s.textures.erase(h)+s.programs.erase(h)+s.targets.erase(h)+s.mxPrograms.erase(h))?STRATUM_OK:STRATUM_NOT_FOUND;});}
    static StratumResult STRATUM_CALL begin(void* p,const StratumRenderFrame* f) noexcept {return call(p,[&](Provider& s){check(f&&f->size==sizeof(*f)&&s.targets.contains(f->target)&&!s.recording,"begin frame");s.batch=Batch{};s.mxCapture=MxCapture{};s.images.clear();std::copy_n(f->view_projection,16,s.batch.vp.data());s.batch.cameraEye={f->eye[0],f->eye[1],f->eye[2]};s.batch.sun={f->light[0],f->light[1],f->light[2]};std::copy_n(f->clear,4,s.batch.clear);s.recording=true;return STRATUM_OK;});}
    static StratumResult STRATUM_CALL draw(void* p,const StratumDraw* d) noexcept {
        return call(p,[&](Provider& s){check(d&&d->size==sizeof(*d)&&s.recording&&(d->mode==STRATUM_LIT||d->mode==STRATUM_UNLIT||d->mode==STRATUM_WIREFRAME||d->mode==STRATUM_NORMALS||d->mode==STRATUM_DEPTH),"only scene triangle submission supported");const auto& m=s.meshes.at(d->mesh);check(m.topology==STRATUM_TRIANGLES,"line rendering not implemented");const auto& b=s.buffers.at(m.vertices);const uint32_t count=m.index_count?m.index_count:m.vertex_count;check(count%3==0&&s.batch.vertices.size()+m.vertex_count<=2'000'000&&s.batch.indices.size()+count<=6'000'000,"triangle batch limit");Mat4 model;std::copy_n(d->model,16,model.data());auto normal=TryNormalMatrix(model);check(normal.has_value(),"singular model transform");const auto base=static_cast<uint32_t>(s.batch.vertices.size());const auto l=s.imageIndex(d->texture);
        TextureSlots slots{};
        slots[0]=l;
        const bool mapping=d->program!=0;if(d->program)check(s.programs.contains(d->program),"unknown program");const auto first=static_cast<uint32_t>(s.batch.indices.size());for(uint32_t i=0;i<count;++i){uint32_t idx=i;if(m.index_count)std::memcpy(&idx,s.buffers.at(m.indices).data.data()+size_t(i)*4,4);check(idx<m.vertex_count,"index out of range");}for(uint32_t i=0;i<m.vertex_count;++i){const auto at=size_t(i)*m.stride;Vertex v;v.position=TransformPointAffine(model,field(b,at,m.position,Vec3{}));v.normal=TryNormalize(*normal*field(b,at,m.normal,Up)).value_or(Up);v.uv=field(b,at,m.uv,Vec2{});v.color=field(b,at,m.color,Vec4{1,1,1,1});for(size_t c=0;c<4;++c)v.color[c]*=d->tint[c];s.batch.vertices.push_back({v,l?1.f:0.f,mapping?1.f:0.f,d->mode==STRATUM_NORMALS?2.f:d->mode==STRATUM_DEPTH?3.f:d->mode!=STRATUM_LIT?1.f:0.f,d->specular,d->shininess});}for(uint32_t i=0;i<count;++i){uint32_t idx=i;if(m.index_count)std::memcpy(&idx,s.buffers.at(m.indices).data.data()+size_t(i)*4,4);s.batch.indices.push_back(base+idx);}if(!s.batch.ranges.empty()&&s.batch.ranges.back().textures==slots&&s.batch.ranges.back().mxDraw<0&&s.mxRange<0)s.batch.ranges.back().count+=count;else s.batch.ranges.push_back({first,count,slots,s.mxRange});++s.batch.draws;return STRATUM_OK;});}
    static StratumResult STRATUM_CALL end(void* p,uint32_t,uint32_t) noexcept {return call(p,[](Provider& s){check(s.recording,"end without begin");s.recording=false;return STRATUM_OK;});}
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
    static StratumResult STRATUM_CALL mxMesh(void* p,const StratumMxMeshDesc* d,StratumRenderHandle* out) noexcept {return call(p,[&](Provider& s)->StratumResult{
        check(d&&out&&d->base.size==sizeof(*d)&&d->base.stride>=12&&d->tangent<=d->base.stride-12&&d->bitangent<=d->base.stride-12,"MaterialX tangent stream");
        auto base=d->base;base.size=sizeof(base);const auto result=mesh(p,&base,out);if(result!=STRATUM_OK)return result;
        try{s.mxMeshes.emplace(*out,*d);}catch(...){s.meshes.erase(*out);throw;}return STRATUM_OK;
    });}
    static StratumResult STRATUM_CALL mxProgram(void* p,const StratumMxProgramDesc* d,StratumRenderHandle* out) noexcept {return call(p,[&](Provider& s){
        check(d&&out&&(d->size==sizeof(*d)||d->size==sizeof(StratumMxVkProgramDesc))&&d->vertex&&d->fragment&&d->texture_count<=STRATUM_MX_TEXTURE_LIMIT&&(!d->texture_count||d->sampler_names),"MaterialX capture program");
        std::vector<std::string> names;for(uint32_t i=0;i<d->texture_count;++i){check(d->sampler_names[i]!=nullptr,"MaterialX capture sampler");names.emplace_back(d->sampler_names[i]);}
        std::shared_ptr<const nlohmann::json> report;
        if(d->size==sizeof(StratumMxVkProgramDesc)){
            const auto& full=*reinterpret_cast<const StratumMxVkProgramDesc*>(d);
            check(full.report&&full.report_size&&full.report_size<=1000000,"MaterialX Vulkan report size");
            auto parsed=nlohmann::json::parse(full.report,full.report+full.report_size);
            const auto& profile=parsed.at("previewCompatibility");
            check(parsed.at("compiler")=="MaterialX ShaderGen"&&parsed.at("execution")=="not-executed"&&
                profile.value("standardSurface",profile.at("opaqueStandardSurface").get<bool>()),"MaterialX Vulkan scene report");
            check(parsed.at("openGL").at("vertex")==d->vertex&&parsed.at("openGL").at("fragment")==d->fragment,"MaterialX capture source mismatch");
            report=std::make_shared<const nlohmann::json>(std::move(parsed));
        }
        *out=s.next++;s.mxPrograms.emplace(*out,MxProgram{std::move(names),std::move(report)});return STRATUM_OK;
    });}
    static StratumResult STRATUM_CALL mxDraw(void* p,const StratumMxDraw* d) noexcept {return call(p,[&](Provider& s)->StratumResult{
        check(d&&mxpass::drawSize(d->base.size)&&s.recording&&d->base.mode==STRATUM_LIT,"MaterialX capture draw");
        const auto& m=s.mxMeshes.at(d->base.mesh);const auto& base=m.base;const auto& program=s.mxPrograms.at(d->base.program);const auto& names=program.names;
        check(program.report||s.mxCapture.vertices.empty(),"MaterialX preview draw budget");
        if(program.report&&(s.batch.mxDraws.size()>=512||base.vertex_count>100000||base.index_count>300000)){
            auto fallback=d->base;fallback.size=sizeof(fallback);fallback.program=0;fallback.texture=0;fallback.mode=STRATUM_UNLIT;
            fallback.tint[0]=1;fallback.tint[1]=0;fallback.tint[2]=1;fallback.tint[3]=1;
            ++s.batch.mxRejected;return draw(p,&fallback);
        }
        check(d->texture_count==names.size()&&base.topology==STRATUM_TRIANGLES&&base.index_count&&base.index_count%3==0&&base.vertex_count<=100000&&base.index_count<=300000,"MaterialX capture geometry");
        const auto& b=s.buffers.at(base.vertices);const auto& ib=s.buffers.at(base.indices);MxCapture capture;
        if(d->base.size!=offsetof(StratumMxDraw,environment)&&d->environment.samples)capture.environment=d->environment;
        check(stratum::mxenv::valid(capture.environment),"MaterialX capture environment");
        capture.render=mxpass::render(*d);
        if(d->base.size==sizeof(*d))capture.sortCenter={d->sort_center[0],d->sort_center[1],d->sort_center[2]};
        check(mxpass::valid(capture.render)&&IsFinite(capture.sortCenter),"MaterialX capture render state");
        std::copy_n(d->base.model,16,capture.model.data());capture.vp=s.batch.vp;capture.eye=s.batch.cameraEye;capture.light=s.batch.sun;std::copy_n(s.batch.clear,4,capture.clear.data());
        capture.vertices.reserve(base.vertex_count);for(uint32_t i=0;i<base.vertex_count;++i){const auto at=size_t(i)*base.stride;
            capture.vertices.push_back({{field(b,at,base.position,Vec3{}),field(b,at,base.normal,Up),field(b,at,base.uv,Vec2{}),field(b,at,base.color,Vec4{1,1,1,1})},field(b,at,m.tangent,Vec3{}),field(b,at,m.bitangent,Vec3{})});}
        capture.indices.resize(base.index_count);std::memcpy(capture.indices.data(),ib.data.data(),capture.indices.size()*4);
        for(auto i:capture.indices)check(i<base.vertex_count,"MaterialX capture index");
        for(uint32_t i=0;i<d->texture_count;++i)check(capture.samplers.emplace(names[i],s.textures.at(d->textures[i])).second,"Duplicate MaterialX capture sampler");
        if(program.report){
            // Preserve transformed geometry for CSM casting and explicit error
            // fallback. A successful MaterialX draw replaces this range in Lit.
            auto fallback=d->base;fallback.size=sizeof(fallback);fallback.program=0;fallback.texture=0;fallback.mode=STRATUM_UNLIT;
            fallback.tint[0]=1;fallback.tint[1]=0;fallback.tint[2]=1;fallback.tint[3]=1;
            for(uint32_t i=0;i<d->texture_count;++i)(void)s.imageIndex(d->textures[i]);
            s.mxRange=static_cast<int32_t>(s.batch.mxDraws.size());
            const auto result=draw(p,&fallback);s.mxRange=-1;
            if(result!=STRATUM_OK)return result;
            s.batch.mxDraws.push_back({program.report,std::move(capture)});
        }else s.mxCapture=std::move(capture);
        return STRATUM_OK;
    });}
    inline static const StratumMaterialXGraphicsFunctions mxApi{mxMesh,mxProgram,mxDraw};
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
    static StratumResult STRATUM_CALL query(void* p,const char* id,uint32_t v,StratumService* out) noexcept {try{auto& s=*static_cast<Gallery*>(p);if(!id||!out||out->size!=sizeof(*out))return STRATUM_INVALID;auto i=s.services.find(id);if(i==s.services.end()){if(s.external&&(std::string_view(id)==STRATUM_WORLD_ID||std::string_view(id)==STRATUM_WORLD_BRUSH_ID||std::string_view(id)==STRATUM_WORLD_PREVIEW_MATERIAL_ID||std::string_view(id)==STRATUM_WORLD_BRUSH_SURFACE_ID||std::string_view(id)==STRATUM_WORLD_TEXTURE_ID||std::string_view(id)==STRATUM_TEXTURE_ASSET_ID||std::string_view(id)==STRATUM_TEXTURE_SETTINGS_ID||std::string_view(id)==STRATUM_WORLD_MATERIAL_LINK_ID||std::string_view(id)==STRATUM_MATERIAL_ASSET_SERVICE_ID||std::string_view(id)==STRATUM_MATERIALX_ASSET_SERVICE_ID))return s.external(id,v,*out);return STRATUM_NOT_FOUND;}if(i->second.version!=v)return STRATUM_NOT_FOUND;*out=i->second;return STRATUM_OK;}catch(...){return STRATUM_FAILED;}}
    static void STRATUM_CALL log(void*,uint32_t,const char* text){std::cerr<<"RenderDemo: "<<text<<'\n';}
    inline static const StratumWorldFunctions worldApi{nullptr,visit};
    inline static const StratumWorldBrushFunctions brushApi{brush};
    inline static const StratumBrushSurfaceFunctions surfaceApi{surfaces};
    inline static const StratumWorldPreviewMaterialFunctions materialApi{material};
    template<class T> void add(const char* id,const T& api,void* ctx){services.emplace(id,StratumService{sizeof(StratumService),1,&api,ctx,sizeof(T)});}
    static stratum::world::Json read(const std::filesystem::path& path){std::ifstream f(path,std::ios::binary);if(!f)throw std::runtime_error("Cannot open gallery file");return stratum::world::Json::parse(f);}
public:
    Gallery(){host.size=sizeof(host);host.abi_version=STRATUM_ABI_VERSION;host.context=this;host.log=log;host.register_service=reg;host.query_service=query;add(STRATUM_GRAPHICS_ID,Provider::api,&provider);add(STRATUM_MATERIALX_GRAPHICS_ID,Provider::mxApi,&provider);add(STRATUM_MATERIALX_VK_SCENE_ID,Provider::mxApi,&provider);}
    Gallery(const Gallery&)=delete;Gallery& operator=(const Gallery&)=delete;
    ~Gallery(){if(instance){if(started)demo.stop(instance);demo.shutdown(instance);demo.destroy(instance);}}
    void startDemo(){if(instance)throw std::logic_error("RenderDemo already started");demo.size=sizeof(demo);check(StratumQueryModule(STRATUM_ABI_VERSION,&demo),"RenderDemo query");check(demo.create(&host,&instance),"RenderDemo create");check(demo.initialize(instance),"RenderDemo init");check(demo.start(instance),"RenderDemo start");started=true;}
    void attach(Resolver resolver){if(world||instance||!resolver)throw std::logic_error("Invalid shared World attachment");external=std::move(resolver);startDemo();}
    void setEnvironment(const std::string& texture,float intensity,float yaw,uint32_t samples){
        StratumService service{sizeof(service)};
        check(query(this,STRATUM_DEMO_ENVIRONMENT_ID,1,&service),"Environment lighting service");
        if(service.functions_size!=sizeof(StratumDemoEnvironmentFunctions)||!service.functions)
            throw std::runtime_error("Environment lighting ABI mismatch");
        const auto& api=*static_cast<const StratumDemoEnvironmentFunctions*>(service.functions);
        check(api.set(service.context,texture.c_str(),intensity,yaw,samples),"Set environment lighting");
    }
    size_t load(const std::filesystem::path& root){if(world||instance||external)throw std::logic_error("Gallery already attached");world=std::make_unique<stratum::world::World>();add(STRATUM_WORLD_ID,worldApi,world.get());add(STRATUM_WORLD_BRUSH_ID,brushApi,world.get());add(STRATUM_WORLD_BRUSH_SURFACE_ID,surfaceApi,world.get());add(STRATUM_WORLD_PREVIEW_MATERIAL_ID,materialApi,world.get());add(STRATUM_WORLD_TEXTURE_ID,textureRefs,world.get());add(STRATUM_WORLD_MATERIAL_LINK_ID,linkRefs,world.get());auto scene=read(root/"Maps/Untitled.stratumscene");auto manifest=read(root/"Source Lighting Gallery.stratum");world->request("load",{{"project",manifest.at("id")},{"scene",scene}});startDemo();return scene.at("entities").size();}
    stratum::world::Json request(std::string_view command,const stratum::world::Json& args){if(!world)throw std::logic_error("Shared World is edited through the bridge");return world->request(command,args);}
    Batch submit(const StratumDemoFrame& f,const StratumDemoViewport& v){StratumService svc{sizeof(svc)};check(query(this,STRATUM_DEMO_VIEWPORT_ID,1,&svc),"RenderDemo viewport service");StratumRenderHandle frameTarget{};check(static_cast<const StratumDemoViewportFunctions*>(svc.functions)->frame(svc.context,&f,&v,&frameTarget),"RenderDemo frame");return provider.batch;}
    Batch materialPreview(uint32_t primitive,uint32_t material,const std::array<float,4>& tint,const char* texture=""){
        StratumService svc{sizeof(svc)};check(query(this,STRATUM_DEMO_MATERIAL_PREVIEW_ID,1,&svc),"Material preview service");
        if(svc.functions_size!=sizeof(StratumDemoMaterialPreviewFunctions))throw std::runtime_error("Material preview ABI");
        StratumRenderHandle target{};check(static_cast<const StratumDemoMaterialPreviewFunctions*>(svc.functions)->render(svc.context,primitive,material,tint.data(),texture,77,&target),"Material preview");
        return provider.batch;
    }
    Batch materialView(uint32_t primitive,uint32_t material,const std::array<float,4>& tint,const StratumDemoMaterialView& view,const char* texture=""){
        StratumService svc{sizeof(svc)};check(query(this,STRATUM_DEMO_MATERIAL_VIEW_ID,1,&svc),"Material view service");
        if(svc.functions_size!=sizeof(StratumDemoMaterialViewFunctions))throw std::runtime_error("Material view ABI");
        StratumRenderHandle target{};check(static_cast<const StratumDemoMaterialViewFunctions*>(svc.functions)->render(svc.context,primitive,material,tint.data(),texture,&view,78,&target),"Material view");return provider.batch;
    }
    MxCapture materialXPreview(uint32_t primitive,const std::string& report,const StratumDemoMaterialView* view){
        StratumService svc{sizeof(svc)};check(query(this,STRATUM_DEMO_MX_PREVIEW_ID,1,&svc),"MaterialX preview capture service");
        if(svc.functions_size!=sizeof(StratumDemoMxPreviewFunctions))throw std::runtime_error("MaterialX preview ABI");
        StratumRenderHandle target{};uint32_t ignored{};
        check(static_cast<const StratumDemoMxPreviewFunctions*>(svc.functions)->render(svc.context,primitive,report.data(),static_cast<uint32_t>(report.size()),view,79,&target,&ignored),"MaterialX preview capture");
        if(provider.mxCapture.indices.empty())throw std::runtime_error("Missing MaterialX preview geometry");
        return std::move(provider.mxCapture);
    }
    Batch render(uint32_t w,uint32_t h,bool lab=false){StratumService svc{sizeof(svc)};check(query(this,STRATUM_DEMO_VIEWPORT_ID,1,&svc),"RenderDemo viewport service");StratumDemoFrame f{sizeof(f),w,h,w,h,STRATUM_LIT,0,0,1};StratumDemoViewport v{sizeof(v),{sizeof(StratumDemoCamera),{-1750,-1700,1200},{-200,0,100},1700},{0,0,1},62,0};if(lab){v.camera.eye[0]=600;v.camera.eye[1]=-700;v.camera.eye[2]=420;v.camera.target[0]=900;v.camera.target[1]=50;v.camera.target[2]=140;}StratumRenderHandle frameTarget{};check(static_cast<const StratumDemoViewportFunctions*>(svc.functions)->frame(svc.context,&f,&v,&frameTarget),"RenderDemo frame");return provider.batch;}
};
}
