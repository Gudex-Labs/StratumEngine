#include "primitives.hpp"
#include "preview_materials.hpp"
#include "external_texture_cache.hpp"
#include "hdri.hpp"
#include <stratum/core/module_sdk.hpp>
#include <stratum/render_demo.h>
#include <stratum/render_demo_inspect.h>
#include <cstring>
#include <cmath>
#include <stratum/render_demo_camera.h>
#include <stratum/render_demo_viewport.h>
#include <stratum/world.h>
#include <stratum/world_brush.h>
#include <stratum/world_brush_surface.h>
#include <stratum/world_texture.h>
#include <stratum/world_material_link.h>
#include <stratum/material_asset_service.h>
#include <optional>
#include <stratum/texture_asset.h>
#include <stratum/texture_settings.hpp>
#include <map>
#include <set>
#include <stratum/render_demo_preview.h>
#include <stratum/graphics.h>
#include <stratum/materialx_graphics.h>
#include <stratum/materialx_environment.hpp>
#include <stratum/materialx_pass.hpp>
#include <json.hpp>
#include <stratum/editor_grid_policy.hpp>

#include <algorithm>
#include <string>
#include <thread>

namespace {
using namespace stratum::demo;
using stratum::sdk::guard;
struct DrawItem {
    StratumRenderHandle mesh{},texture{};
    Mat4 transform;
    Vec4 tint;
    bool grid{};
};
struct BrushDraw {
    StratumRenderHandle vertex{},index{},mesh{};
    uint64_t serial{};
};
struct MxVertex {Vertex base;Vec3 tangent,bitangent;};
struct SurfaceDraw {BrushDraw mesh,mxMesh;uint32_t material{};std::array<float,4> tint{};Geometry source;Vec3 center{};bool mxAttempted{};};
struct MaterialTexture {
    std::string id;
    bool linearData{};
    bool operator==(const MaterialTexture&) const =default;
};
struct SceneMxProgram {StratumRenderHandle program{};std::vector<MaterialTexture> textures;uint64_t used{};StratumMxRenderState render{};};
struct Demo {
    explicit Demo(const StratumHostApi* api):host(api),thread(std::this_thread::get_id()){}
    const StratumHostApi* host;
    std::thread::id thread;
    StratumRenderHandle target{},thumbnail{},materialThumbnail{};
    uint32_t width{},height{};
    std::vector<DrawItem> base,stress;
    std::array<StratumRenderHandle,4> meshes{};
    std::array<StratumRenderHandle,STRATUM_PREVIEW_COUNT> preview_textures{};
    StratumRenderHandle preview_program{};
    BrushDraw brush;
    std::vector<SurfaceDraw> surfaces;
    uint64_t surfaceSerial{};
    uint64_t textureRevision{},materialRevision{};
    std::map<std::string,std::optional<StratumMaterialValue>> linkedMaterials;
    ExternalTextureCache externalTextures;
    StratumMxEnvironment environment=stratum::mxenv::defaults;
    std::string hdriId,unavailableHdri;
    std::set<std::string> textureCapacityWarnings;
    StratumRenderHandle missingTexture{};
    std::array<StratumRenderHandle,4> mxMeshes{};
    StratumRenderHandle mxTarget{},mxProgram{};
    std::string mxVertex,mxFragment;
    std::vector<std::string> mxSamplers;
    uint64_t mxSceneRevision{},mxSceneTextureRevision{},mxSceneTick{};
    std::map<std::string,SceneMxProgram> mxScenePrograms;
    std::set<std::string> mxSceneWarnings;
};
BrushDraw upload_mx_geometry(const StratumGraphicsFunctions&,void*,const StratumMaterialXGraphicsFunctions&,void*,const std::vector<MxVertex>&,const std::vector<uint32_t>&);
StratumRenderHandle upload_mx_preview(const StratumGraphicsFunctions&,void*,const StratumMaterialXGraphicsFunctions&,void*,uint32_t);

void require(StratumResult result,const char* label) {
    if(result!=STRATUM_OK) throw std::runtime_error(std::string(label)+" status="+std::to_string(result));
}
StratumService renderer(Demo& self) {
    StratumService s{};s.size=sizeof(s);
    require(self.host->query_service(self.host->context,STRATUM_GRAPHICS_ID,STRATUM_GRAPHICS_VERSION,&s),"Query Renderer");
    if(!s.functions||!s.context||s.version!=STRATUM_GRAPHICS_VERSION||s.functions_size!=sizeof(StratumGraphicsFunctions)) throw std::runtime_error("Graphics v1 table size");
    return s;
}
StratumRenderHandle upload(const StratumGraphicsFunctions& r,void* ctx,const Geometry& data,bool lines=false) {
    StratumRenderHandle vb{},ib{},mesh{};
    const StratumBufferDesc vd{sizeof(vd),STRATUM_VERTEX_BUFFER,0,data.vertices.size()*sizeof(Vertex),
                               data.vertices.data()};
    require(r.buffer(ctx,&vd,&vb),"Upload demo vertices");
    if(!data.indices.empty()){
        const StratumBufferDesc id{sizeof(id),STRATUM_INDEX_BUFFER,0,data.indices.size()*4,data.indices.data()};
        require(r.buffer(ctx,&id,&ib),"Upload demo indices");
    }
    const uint32_t topology=lines?STRATUM_LINES:STRATUM_TRIANGLES;
    const StratumMeshDesc md{sizeof(md),topology,static_cast<uint32_t>(data.vertices.size()),
        static_cast<uint32_t>(data.indices.size()),sizeof(Vertex),offsetof(Vertex,position),
        offsetof(Vertex,normal),offsetof(Vertex,uv),offsetof(Vertex,color),vb,ib};
    require(r.mesh(ctx,&md,&mesh),"Create demo mesh");
    return mesh;
}
StratumRenderHandle pattern(const StratumGraphicsFunctions& r,void* ctx,bool stripes) {
    constexpr uint32_t dim=64;
    std::array<uint8_t,dim*dim*4> pixels{};
    for(uint32_t y=0;y<dim;++y) for(uint32_t x=0;x<dim;++x){
        const auto i=4*(y*dim+x);
        const bool alt=stripes?(y/8)%2!=0:((x/8+y/8)%2)!=0;
        const uint8_t values[3]={
            static_cast<uint8_t>(stripes?(alt?91:57):(alt?238:37)),
            static_cast<uint8_t>(stripes?(alt?187:138):(alt?214:53)),
            static_cast<uint8_t>(stripes?(alt?224:190):(alt?165:66))};
        std::copy_n(values,3,pixels.data()+i);
        pixels[i+3]=255;
    }
    const StratumTextureDesc d{sizeof(d),dim,dim,dim*4,STRATUM_SRGBA8,1,1,1,pixels.size(),pixels.data()};
    StratumRenderHandle out{};
    require(r.texture(ctx,&d,&out),"Create demo albedo");
    return out;
}
void release_brush(const StratumGraphicsFunctions& r,void* context,BrushDraw& mesh) noexcept {
    if(mesh.mesh)(void)r.destroy(context,mesh.mesh);
    if(mesh.index)(void)r.destroy(context,mesh.index);
    if(mesh.vertex)(void)r.destroy(context,mesh.vertex);
    mesh={};
}
struct BrushUpload {
    const StratumGraphicsFunctions& renderer;
    void* context;
    BrushDraw& cached;
    float grid_step{1};
};
StratumResult STRATUM_CALL upload_brush(void* ptr,const StratumWorldBrushMesh* incoming) noexcept {
    auto& self=*static_cast<BrushUpload*>(ptr);
    self.grid_step=incoming->grid_step;
    if(self.cached.serial==incoming->serial)return STRATUM_OK;
    BrushDraw candidate{};
    candidate.serial=incoming->serial;
    if(incoming->vertex_count&&incoming->index_count) {
        if(incoming->stride!=32)return STRATUM_INVALID;
        const StratumBufferDesc vb{sizeof(vb),STRATUM_VERTEX_BUFFER,0,uint64_t{incoming->vertex_count}*incoming->stride,incoming->vertices};
        const StratumBufferDesc ib{sizeof(ib),STRATUM_INDEX_BUFFER,0,uint64_t{incoming->index_count}*4,incoming->indices};
        auto status=self.renderer.buffer(self.context,&vb,&candidate.vertex);
        if(status==STRATUM_OK)status=self.renderer.buffer(self.context,&ib,&candidate.index);
        if(status==STRATUM_OK) {
            const StratumMeshDesc desc{sizeof(desc),STRATUM_TRIANGLES,incoming->vertex_count,incoming->index_count,
                incoming->stride,0,12,24,STRATUM_NO_ATTRIBUTE,candidate.vertex,candidate.index};
            status=self.renderer.mesh(self.context,&desc,&candidate.mesh);
        }
        if(status!=STRATUM_OK){release_brush(self.renderer,self.context,candidate);return status;}
    }
    release_brush(self.renderer,self.context,self.cached);
    self.cached=candidate;
    return STRATUM_OK;
}

void release_surfaces(const StratumGraphicsFunctions& r,void* context,std::vector<SurfaceDraw>& meshes) noexcept {
    for(auto& item:meshes){release_brush(r,context,item.mesh);release_brush(r,context,item.mxMesh);}meshes.clear();
}
struct SurfaceUpload {const StratumGraphicsFunctions& r;void* context;Demo& demo;float gridStep{1};};
StratumResult STRATUM_CALL upload_surfaces(void* raw,uint64_t serial,float grid,const StratumBrushSurfaceBatch* batches,uint32_t count) noexcept {
    auto& s=*static_cast<SurfaceUpload*>(raw);s.gridStep=grid;
    if(s.demo.surfaceSerial==serial)return STRATUM_OK;
    if(count>512||(count&&!batches))return STRATUM_INVALID;
    std::vector<SurfaceDraw> candidate;
    try {
        candidate.resize(count);
        for(uint32_t i=0;i<count;++i){
            const auto& b=batches[i];auto& item=candidate[i];
            if(b.material>=STRATUM_PREVIEW_COUNT||!b.vertex_count||!b.index_count){release_surfaces(s.r,s.context,candidate);return STRATUM_INVALID;}
            item.material=b.material;std::copy_n(b.tint,4,item.tint.begin());
            const StratumWorldBrushMesh mesh{b.vertices,b.indices,b.vertex_count,b.index_count,b.stride,serial,grid};
            BrushUpload uploader{s.r,s.context,item.mesh};
            const auto result=upload_brush(&uploader,&mesh);
            if(result!=STRATUM_OK){release_surfaces(s.r,s.context,candidate);return result;}
            StratumService mx{sizeof(mx)};
            if(s.demo.host->query_service(s.demo.host->context,STRATUM_MATERIALX_SCENE_ID,1,&mx)==STRATUM_OK||s.demo.host->query_service(s.demo.host->context,STRATUM_MATERIALX_VK_SCENE_ID,1,&mx)==STRATUM_OK){
                item.source.vertices.reserve(b.vertex_count);item.source.indices.assign(b.indices,b.indices+b.index_count);
                for(uint32_t j=0;j<b.vertex_count;++j){const auto* raw=static_cast<const uint8_t*>(b.vertices)+size_t(j)*b.stride;Vertex v{};
                    std::memcpy(&v.position,raw,12);std::memcpy(&v.normal,raw+12,12);std::memcpy(&v.uv,raw+24,8);v.color={1,1,1,1};item.source.vertices.push_back(v);}
                auto low=item.source.vertices.front().position,high=low;
                for(const auto& v:item.source.vertices){
                    low={std::min(low.x,v.position.x),std::min(low.y,v.position.y),std::min(low.z,v.position.z)};
                    high={std::max(high.x,v.position.x),std::max(high.y,v.position.y),std::max(high.z,v.position.z)};
                }
                item.center=(low+high)*.5f;
            }
        }
    }catch(...){release_surfaces(s.r,s.context,candidate);return STRATUM_FAILED;}
    release_surfaces(s.r,s.context,s.demo.surfaces);s.demo.surfaces=std::move(candidate);s.demo.surfaceSerial=serial;
    return STRATUM_OK;
}

// Imported and built-in environment images share the native Graphics upload path.
// The cache is shared across all materials in the scene.
struct ExternalTextures {
    Demo& self;const StratumGraphicsFunctions& r;void* ctx;
    StratumService service{sizeof(StratumService)};
    const StratumTextureAssetFunctions* api{};
    std::set<std::string> used;
    StratumService images{sizeof(images)};
    const StratumTextureImageFunctions* imageApi{};
    StratumService dataImages{sizeof(dataImages)};
    const StratumTextureImageFunctions* dataApi{};
    StratumService settingsService{sizeof(settingsService)};
    const StratumTextureSettingsFunctions* settingsApi{};
    StratumMxEnvironment environment=stratum::mxenv::defaults;
    std::string hdriRadiance,hdriIrradiance;
    bool environmentPrepared{};
    ExternalTextures(Demo& d,const StratumGraphicsFunctions& graphics,void* context):self(d),r(graphics),ctx(context){
        if(d.host->query_service(d.host->context,STRATUM_TEXTURE_ASSET_ID,1,&service)==STRATUM_OK&&service.functions_size==sizeof(StratumTextureAssetFunctions))api=static_cast<const StratumTextureAssetFunctions*>(service.functions);
        if(d.host->query_service(d.host->context,STRATUM_TEXTURE_ASSET_ID,STRATUM_TEXTURE_IMAGE_VERSION,&images)==STRATUM_OK&&images.functions_size==sizeof(StratumTextureImageFunctions))imageApi=static_cast<const StratumTextureImageFunctions*>(images.functions);
        if(d.host->query_service(d.host->context,STRATUM_TEXTURE_ASSET_ID,STRATUM_TEXTURE_DATA_VERSION,&dataImages)==STRATUM_OK&&
            dataImages.functions_size==sizeof(StratumTextureImageFunctions))
            dataApi=static_cast<const StratumTextureImageFunctions*>(dataImages.functions);
        if(d.host->query_service(d.host->context,STRATUM_TEXTURE_SETTINGS_ID,1,&settingsService)==STRATUM_OK&&settingsService.functions_size==sizeof(StratumTextureSettingsFunctions))settingsApi=static_cast<const StratumTextureSettingsFunctions*>(settingsService.functions);
        const auto revision=imageApi?imageApi->revision(images.context):(api?api->revision(service.context):0);
        if(revision!=d.textureRevision){
            // Immutable engine maps are independent of asset registry revisions.
            for(auto it=d.externalTextures.entries.begin();it!=d.externalTextures.entries.end();){
                if(it->first==stratum::mxenv::radianceId||it->first==stratum::mxenv::irradianceId){++it;continue;}
                if(it->second.handle)(void)r.destroy(ctx,it->second.handle);
                d.externalTextures.bytes-=it->second.bytes;it=d.externalTextures.entries.erase(it);
            }
            d.textureCapacityWarnings.clear();d.unavailableHdri.clear();d.textureRevision=revision;
        }
    }
    StratumRenderHandle fallback(){
        if(!self.missingTexture){
            std::array<uint8_t,16> px{255,0,255,255,0,0,0,255,0,0,0,255,255,0,255,255};
            const StratumTextureDesc desc{sizeof(desc),2,2,8,STRATUM_SRGBA8,1,1,1,px.size(),px.data()};
            require(r.texture(ctx,&desc,&self.missingTexture),"Upload missing albedo");
        }return self.missingTexture;
    }
    bool makeRoom(uint64_t bytes) noexcept {return self.externalTextures.admit(bytes,used,[&](StratumRenderHandle h){return r.destroy(ctx,h)==STRATUM_OK;});}
    StratumRenderHandle capacityFallback(const std::string& id){
        if(self.textureCapacityWarnings.size()<128&&self.textureCapacityWarnings.insert(id).second)stratum::sdk::log(self.host,STRATUM_WARN,"Imported texture budget exhausted; using diagnostic checkerboard for this submission");
        return fallback();
    }
    void uploadEnvironment(const std::string& key,uint32_t w,uint32_t h,const std::vector<uint16_t>& data,bool mipmaps){
        if(self.externalTextures.find(key))return;
        const uint64_t bytes=data.size()*sizeof(uint16_t);
        const uint64_t budget=mipmaps?bytes*2:bytes;
        if(!makeRoom(budget))throw std::runtime_error("HDRI texture budget exhausted");
        const StratumTextureDescEx desc{{sizeof(desc),w,h,w*8,STRATUM_RGBA16F,1,1,mipmaps,bytes,
            reinterpret_cast<const uint8_t*>(data.data())},2,1,0,1};
        StratumRenderHandle handle{};
        require(r.texture(ctx,&desc.base,&handle),"Upload HDRI environment");
        try{self.externalTextures.insert(key,handle,budget,mipmaps?std::bit_width(w):1u);}catch(...){(void)r.destroy(ctx,handle);throw;}
    }
    void prepareEnvironment(){
        if(environmentPrepared)return;
        environmentPrepared=true;
        environment=self.environment;
        const auto& id=self.hdriId;
        if(id.empty()||self.unavailableHdri==id)return;
        const auto radiance="@stratum/hdri-radiance/"+id,irradiance="@stratum/hdri-irradiance/"+id;
        used.insert(radiance);used.insert(irradiance);
        auto* radianceEntry=self.externalTextures.find(radiance);
        if(!radianceEntry||!self.externalTextures.find(irradiance)){
            std::optional<HdriMaps> maps;
            const auto decode=[](void* out,const StratumTextureImage* image) noexcept -> StratumResult {
                try{if(!image)return STRATUM_INVALID;static_cast<std::optional<HdriMaps>*>(out)->emplace(bakeHdri(*image));return STRATUM_OK;}
                catch(...){return STRATUM_INVALID;}
            };
            StratumService source{sizeof(source)};
            const auto query=self.host->query_service(self.host->context,STRATUM_TEXTURE_ASSET_ID,STRATUM_TEXTURE_HDRI_VERSION,&source);
            const auto* hdrApi=query==STRATUM_OK&&source.functions_size==sizeof(StratumTextureImageFunctions)?
                static_cast<const StratumTextureImageFunctions*>(source.functions):nullptr;
            if(!hdrApi||hdrApi->get(source.context,id.c_str(),decode,&maps)!=STRATUM_OK||!maps){
                self.unavailableHdri=id;
                stratum::sdk::log(self.host,STRATUM_WARN,"HDRI unavailable. Using Studio lighting until the HDR texture is restored.");
                return;
            }
            try{
                uploadEnvironment(radiance,maps->width,maps->height,maps->radiance,true);
                uploadEnvironment(irradiance,stratum::mxenv::width,stratum::mxenv::height,maps->irradiance,false);
            }catch(const std::exception& ex){
                if(self.textureCapacityWarnings.insert(id).second)stratum::sdk::log(self.host,STRATUM_WARN,ex.what());
                return;
            }
        }
        hdriRadiance=radiance;hdriIrradiance=irradiance;
        environment.latlong=1;
        environment.radiance_mips=self.externalTextures.find(radiance)->mipCount;
    }
    StratumRenderHandle get(const std::string& id,bool linearData=false){
        if(id.empty())return 0;
        if(id==stratum::mxenv::radianceId||id==stratum::mxenv::irradianceId){
            prepareEnvironment();
            const auto& hdri=id==stratum::mxenv::radianceId?hdriRadiance:hdriIrradiance;
            if(!hdri.empty())return self.externalTextures.find(hdri)->handle;
            used.insert(id);
            if(auto* entry=self.externalTextures.find(id))return entry->handle;
            constexpr uint64_t bytes=uint64_t(stratum::mxenv::width)*stratum::mxenv::height*8*2;
            if(!makeRoom(bytes))return capacityFallback(id);
            const bool diffuse=id==stratum::mxenv::irradianceId;
            const auto data=stratum::mxenv::pixels(diffuse);
            const StratumTextureDescEx desc{{sizeof(StratumTextureDescEx),stratum::mxenv::width,stratum::mxenv::height,stratum::mxenv::width*8,STRATUM_RGBA16F,1,1,diffuse?0u:1u,data.size()*2,reinterpret_cast<const uint8_t*>(data.data())},2,1,0,1};
            StratumRenderHandle handle{};require(r.texture(ctx,&desc.base,&handle),"Upload MaterialX HDR studio environment");
            try{self.externalTextures.insert(id,handle,bytes);}catch(...){(void)r.destroy(ctx,handle);throw;}return handle;
        }
        // A missing service is a module-contract failure, not a missing asset.
        // Never let a diagnostic checkerboard masquerade as a successful import.
        if(!api&&!imageApi)throw std::runtime_error("Texture asset service unavailable (check RenderDemo module dependency)");
        const auto key=linearData?id+"/data":id;
        used.insert(key);
        if(auto* entry=self.externalTextures.find(key))return entry->handle?entry->handle:fallback();
        if(!makeRoom(0))return capacityFallback(id);
        struct Upload{ExternalTextures& owner;const StratumGraphicsFunctions& r;void* ctx;bool linearData;StratumRenderHandle handle{};uint64_t bytes{};StratumTextureSettings settings=stratum::assets::default_texture_settings;bool budgetDenied{};};
        Upload upload{*this,r,ctx,linearData};
        if(settingsApi){const auto status=settingsApi->get(settingsService.context,id.c_str(),&upload.settings);if(status!=STRATUM_OK&&status!=STRATUM_NOT_FOUND)require(status,"Read texture settings");}
        if(!stratum::assets::valid_settings(upload.settings))throw std::runtime_error("Invalid imported texture settings");
        const auto uploadImage=[](void* raw,const StratumTextureImage* image) noexcept -> StratumResult{
            if(!image||!image->pixels)return STRATUM_INVALID;
            auto& u=*static_cast<Upload*>(raw);
            uint32_t format;
            switch(image->format){
            case STRATUM_TEXTURE_SRGBA8:format=u.linearData?STRATUM_RGBA8:STRATUM_SRGBA8;break;
            case STRATUM_TEXTURE_LINEAR_RGBA8:format=STRATUM_RGBA8;break;
            case STRATUM_TEXTURE_LINEAR_RGBA16F:format=STRATUM_RGBA16F;break;
            default:return STRATUM_INVALID;
            }
            // A 2D mip chain with one narrow axis can approach twice the base level size.
            uint64_t pixels=0;
            for(auto w=image->width,h=image->height;w&&h;w=std::max(1u,w/2),h=std::max(1u,h/2)){
                pixels+=uint64_t(w)*h;
                if(!u.settings.mipmaps||(w==1&&h==1))break;
            }
            const uint32_t pixelSize=format==STRATUM_RGBA16F?8:4;
            u.bytes=pixels*pixelSize;
            if(!u.owner.makeRoom(u.bytes)){u.budgetDenied=true;return STRATUM_BUSY;}
            const auto& s=u.settings;
            const StratumTextureDescEx d{{sizeof(StratumTextureDescEx),image->width,image->height,image->width*pixelSize,format,s.filter!=0,s.address_u==1,s.mipmaps,image->byte_count,image->pixels},s.filter,s.address_u,s.address_v,s.anisotropy};
            if(stratum::assets::settings_words(s)==stratum::assets::settings_words(stratum::assets::default_texture_settings)){
                auto base=d.base;base.size=sizeof(base);return u.r.texture(u.ctx,&base,&u.handle);
            }
            return u.r.texture(u.ctx,&d.base,&u.handle);
        };
        const auto cb=[](void* raw,const uint8_t* pixels,uint32_t size) noexcept -> StratumResult{
            if(!pixels||size!=STRATUM_TEXTURE_BYTES)return STRATUM_INVALID;
            auto& u=*static_cast<Upload*>(raw);const StratumTextureDesc d{sizeof(d),STRATUM_TEXTURE_SIDE,STRATUM_TEXTURE_SIDE,STRATUM_TEXTURE_SIDE*4,
                u.linearData?STRATUM_RGBA8:STRATUM_SRGBA8,1,1,1,size,pixels};
            u.bytes=(uint64_t(size)*4-4)/3;
            if(!u.owner.makeRoom(u.bytes)){u.budgetDenied=true;return STRATUM_BUSY;}
            return u.r.texture(u.ctx,&d,&u.handle);
        };
        StratumResult status=STRATUM_INVALID;
        if(linearData&&dataApi)status=dataApi->get(dataImages.context,id.c_str(),uploadImage,&upload);
        else if(imageApi)status=imageApi->get(images.context,id.c_str(),uploadImage,&upload);
        else if(api&&stratum::assets::settings_words(upload.settings)==stratum::assets::settings_words(stratum::assets::default_texture_settings))
            status=api->get(service.context,id.c_str(),cb,&upload);
        if(status!=STRATUM_OK&&upload.handle){(void)r.destroy(ctx,upload.handle);upload.handle=0;}
        if(upload.budgetDenied)return capacityFallback(id);
        if(status!=STRATUM_NOT_FOUND)require(status,"Resolve/upload imported albedo");
        if(status==STRATUM_OK&&!upload.handle)throw std::runtime_error("Texture service returned success without a GPU resource");
        try{self.externalTextures.insert(key,upload.handle,upload.handle?upload.bytes:0);}catch(...){if(upload.handle)(void)r.destroy(ctx,upload.handle);throw;}return upload.handle?upload.handle:fallback();
    }
};
struct MxSource {std::string vertex,fragment;std::vector<std::string> samplers;std::vector<MaterialTexture> textures;StratumMxRenderState render{};};
MxSource mx_source(const nlohmann::json& source){
        if(source.at("compiler")!="MaterialX ShaderGen"||source.at("execution")!="not-executed")throw std::invalid_argument("Invalid MaterialX report interface");
        const auto& compatibility=source.at("previewCompatibility");
        if(!compatibility.value("standardSurface",compatibility.at("opaqueStandardSurface").get<bool>()))throw std::invalid_argument(compatibility.at("reason").get<std::string>());
        const auto mode=source.value("renderState",nlohmann::json::object());
        const StratumMxRenderState render{mode.value("blend",0u),mode.value("twoSided",false)?1u:0u,mode.value("cutoff",.5f)};
        if(!stratum::mxpass::valid(render))throw std::invalid_argument("Invalid MaterialX render state");
        const auto& gl=source.at("openGL");const auto vertex=gl.at("vertex").get<std::string>(),fragment=gl.at("fragment").get<std::string>();
        std::vector<std::string> samplers;
        std::vector<MaterialTexture> textures;
        for(const auto& stage:{"vertexInterface","fragmentInterface"})for(const auto& block:gl.at(stage).at("uniforms"))for(const auto& port:block.at("ports")){
            if(port.at("type")!="filename")continue;
            const auto name=port.at("variable").get<std::string>();auto id=port.at("value").get<std::string>();
            const auto builtin=stratum::mxenv::resource(name);
            if(!builtin.empty()){
                if(block.at("key")!="PrivateUniforms")throw std::invalid_argument("Invalid MaterialX environment sampler");
                id=std::string(builtin);
            }else if(std::none_of(source.at("textures").begin(),source.at("textures").end(),[&](const auto& x){return x==id;}))throw std::invalid_argument("MaterialX runtime image not in asset manifest");
            MaterialTexture texture{std::move(id),builtin.empty()&&port.value("linearData",false)};
            const auto at=std::ranges::find(samplers,name);
            if(at!=samplers.end()){
                if(textures[static_cast<size_t>(at-samplers.begin())]!=texture)throw std::invalid_argument("Invalid MaterialX report interface");
                continue;
            }
            if(samplers.size()>=STRATUM_MX_TEXTURE_LIMIT)throw std::invalid_argument("Invalid MaterialX report interface");
            samplers.push_back(name);textures.push_back(std::move(texture));
        }
    return {vertex,fragment,std::move(samplers),std::move(textures),render};
}
// Use the existing ShaderGen interface and GPU texture service. Scene cache is independent of Preview.
struct SceneMaterialX {
    Demo& d;const StratumGraphicsFunctions& r;void* ctx;ExternalTextures& external;
    StratumService graphics{sizeof(graphics)},assets{sizeof(assets)};
    const StratumMaterialXGraphicsFunctions* mx{};const StratumMaterialXAssetFunctions* api{};uint64_t tick{};bool vkCapture=false;
    SceneMaterialX(Demo& demo,const StratumGraphicsFunctions& renderer,void* context,ExternalTextures& textures):d(demo),r(renderer),ctx(context),external(textures){
        if(d.host->query_service(d.host->context,STRATUM_MATERIALX_SCENE_ID,1,&graphics)!=STRATUM_OK){
            graphics=StratumService{sizeof(graphics)};
            if(d.host->query_service(d.host->context,STRATUM_MATERIALX_VK_SCENE_ID,1,&graphics)!=STRATUM_OK)return;
            vkCapture=true;
        }
        if(graphics.functions_size!=sizeof(StratumMaterialXGraphicsFunctions))return;
        if(d.host->query_service(d.host->context,STRATUM_MATERIALX_ASSET_SERVICE_ID,1,&assets)!=STRATUM_OK||assets.functions_size!=sizeof(StratumMaterialXAssetFunctions))return;
        mx=static_cast<const StratumMaterialXGraphicsFunctions*>(graphics.functions);api=static_cast<const StratumMaterialXAssetFunctions*>(assets.functions);
        const auto revision=api->revision(assets.context);
        if(revision!=d.mxSceneRevision){for(auto& [id,p]:d.mxScenePrograms)if(p.program)(void)r.destroy(ctx,p.program);d.mxScenePrograms.clear();d.mxSceneWarnings.clear();d.mxSceneRevision=revision;}
        // A previously missing image can return without changing the .mtlx file.
        // Retry failed reports on texture revision, not successful GPU programs.
        if(d.mxSceneTextureRevision!=d.textureRevision){
            std::erase_if(d.mxScenePrograms,[](const auto& entry){return !entry.second.program;});
            d.mxSceneWarnings.clear();d.mxSceneTextureRevision=d.textureRevision;
        }
        tick=++d.mxSceneTick;
    }
    void warn(const std::string& id,const std::string& why){if(d.mxSceneWarnings.size()<128&&d.mxSceneWarnings.insert(id).second)stratum::sdk::log(d.host,STRATUM_WARN,("MaterialX scene error ["+id+"]: "+why).c_str());}
    const SceneMxProgram* get(const std::string& id){
        if(!mx||id.empty())return nullptr;
        if(auto it=d.mxScenePrograms.find(id);it!=d.mxScenePrograms.end()){it->second.used=tick;return &it->second;}
        if(d.mxScenePrograms.size()>=64){auto victim=d.mxScenePrograms.end();for(auto it=d.mxScenePrograms.begin();it!=d.mxScenePrograms.end();++it)if(it->second.used!=tick&&(victim==d.mxScenePrograms.end()||it->second.used<victim->second.used))victim=it;
            if(victim==d.mxScenePrograms.end()){warn(id,"64 active scene programs exceeded");return nullptr;}
            if(victim->second.program)(void)r.destroy(ctx,victim->second.program);d.mxScenePrograms.erase(victim);}
        auto& entry=d.mxScenePrograms[id];entry.used=tick;
        try{
            std::string text;
            const auto reply=[](void* user,const char* bytes,uint32_t size) noexcept -> StratumResult {try{if(!bytes||!size||size>1000000)return STRATUM_INVALID;static_cast<std::string*>(user)->assign(bytes,size);return STRATUM_OK;}catch(...){return STRATUM_FAILED;}};
            require(api->get(assets.context,id.c_str(),reply,&text),"Generate linked MaterialX asset");
            auto src=mx_source(nlohmann::json::parse(text));std::vector<const char*> names;for(const auto& name:src.samplers)names.push_back(name.c_str());
            const StratumMxProgramDesc desc{sizeof(desc),static_cast<uint32_t>(names.size()),src.vertex.c_str(),src.fragment.c_str(),names.data()};
            if(vkCapture){const StratumMxVkProgramDesc full{{sizeof(full),desc.texture_count,desc.vertex,desc.fragment,desc.sampler_names},text.data(),static_cast<uint32_t>(text.size())};
                require(mx->program(graphics.context,&full.base,&entry.program),"Capture linked Vulkan MaterialX shader");}
            else require(mx->program(graphics.context,&desc,&entry.program),"Compile linked MaterialX shader");
            entry.textures=std::move(src.textures);
            entry.render=src.render;
        }catch(const std::exception& ex){if(entry.program)(void)r.destroy(ctx,entry.program);entry.program=0;warn(id,ex.what());}
        return &entry;
    }
    bool packet(const SceneMxProgram& p,const char* id,const StratumDraw& base,StratumRenderHandle mesh,Vec3 center,StratumMxDraw& result){
        if(!p.program||!mesh)return false;
        result={};result.base=base;result.base.size=sizeof(result);result.base.mesh=mesh;result.base.program=p.program;result.base.texture=0;
        result.texture_count=static_cast<uint32_t>(p.textures.size());
        result.render=p.render;
        result.sort_center[0]=center.x;result.sort_center[1]=center.y;result.sort_center[2]=center.z;
        try{for(size_t i=0;i<p.textures.size();++i){const auto& texture=p.textures[i];result.textures[i]=external.get(texture.id,texture.linearData);if(!result.textures[i]||result.textures[i]==d.missingTexture)throw std::runtime_error("Texture unavailable or over budget");}}
        catch(const std::exception& ex){warn(id,ex.what());return false;}result.environment=external.environment;return true;
    }
    StratumRenderHandle primitive(uint32_t shape){if(!mx||shape<STRATUM_WORLD_CUBE||shape>STRATUM_WORLD_PLANE)return 0;auto& mesh=d.mxMeshes.at(shape);if(!mesh)mesh=upload_mx_preview(r,ctx,*mx,graphics.context,shape);return mesh;}
    StratumRenderHandle surface(SurfaceDraw& item){
        if(!mx||item.mxAttempted)return item.mxMesh.mesh;
        item.mxAttempted=true;
        // CSG has planar polygons. Derive the tangent frame from final UVs.
        const auto& g=item.source;
        if(g.indices.empty()||g.indices.size()%3||g.indices.size()>600000)throw std::invalid_argument("MaterialX Brush tangent budget");
        std::vector<MxVertex> data;std::vector<uint32_t> indices;data.reserve(g.indices.size());indices.reserve(g.indices.size());
        for(size_t i=0;i<g.indices.size();i+=3){
            const auto& a=g.vertices.at(g.indices[i]);const auto& b=g.vertices.at(g.indices[i+1]);const auto& c=g.vertices.at(g.indices[i+2]);
            const auto p=b.position-a.position,q=c.position-a.position;const auto u=b.uv-a.uv,v=c.uv-a.uv;
            const float det=u.x*v.y-u.y*v.x;
            if(!std::isfinite(det)||std::abs(det)<1e-12f)throw std::invalid_argument("Degenerate Brush UV triangle");
            const auto rawT=(p*v.y-q*u.y)/det,rawB=(q*u.x-p*v.x)/det;
            for(const auto* vertex:{&a,&b,&c}){const auto n=TryNormalize(vertex->normal);if(!n)throw std::invalid_argument("Invalid Brush normal");
                const auto t=TryNormalize(rawT-*n*Dot(*n,rawT));if(!t)throw std::invalid_argument("Invalid Brush tangent");
                const auto b0=Cross(*n,*t);const auto bitangent=b0*(Dot(b0,rawB)<0?-1.f:1.f);
                indices.push_back(static_cast<uint32_t>(data.size()));data.push_back({*vertex,*t,bitangent});}
        }
        item.mxMesh=upload_mx_geometry(r,ctx,*mx,graphics.context,data,indices);return item.mxMesh.mesh;
    }
};
StratumResult render_frame(void* ptr,const StratumDemoFrame* d,const StratumDemoCamera* camera,StratumRenderHandle* target,const StratumDemoViewport* viewport=nullptr) noexcept {
    auto& self=*static_cast<Demo*>(ptr);
    if(self.thread!=std::this_thread::get_id()) return STRATUM_WRONG_STATE;
    if(!d || d->size!=sizeof(*d) || !target || !d->width || !d->height ||
       d->mode<STRATUM_LIT || d->mode>STRATUM_DEPTH || d->orthographic>1 || d->stress>1)
        return STRATUM_INVALID;
    if(camera && (camera->size!=sizeof(*camera) || !std::isfinite(camera->ortho_half_height) ||
       camera->ortho_half_height<5 || camera->ortho_half_height>5000)) return STRATUM_INVALID;
    const Vec3 eye=camera?Vec3{camera->eye[0],camera->eye[1],camera->eye[2]}:(d->stress?Vec3{-2400,-2100,2850}:Vec3{-420,-540,305});
    const Vec3 look=camera?Vec3{camera->target[0],camera->target[1],camera->target[2]}:(d->stress?Vec3{0,0,30}:Vec3{0,0,58});
    if(viewport && (viewport->size!=sizeof(*viewport) || viewport->show_grid>1 ||
        !std::isfinite(viewport->fov_degrees) || viewport->fov_degrees<25 || viewport->fov_degrees>100)) return STRATUM_INVALID;
    const Vec3 up=viewport?Vec3{viewport->up[0],viewport->up[1],viewport->up[2]}:Up;
    const auto view=TryLookAtRH(eye,look,up);
    const float aspect=static_cast<float>(d->width)/static_cast<float>(d->height);
    const float vertical=camera?camera->ortho_half_height:(d->stress?1400.0f:305.0f);
    const auto projection=d->orthographic?TryOrthographicRH_NO(-vertical*aspect,vertical*aspect,-vertical,vertical,5,7000)
        :TryPerspectiveRH_NO(DegreesToRadians(viewport?viewport->fov_degrees:51.0f),aspect,5,8500);
    if(!view||!projection) return STRATUM_INVALID;
    return guard(self.host,[&]() -> StratumResult {
        const auto s=renderer(self);
        const auto& r=*static_cast<const StratumGraphicsFunctions*>(s.functions);
        if(!self.target) require(r.target(s.context,d->width,d->height,&self.target),"Create demo target");
        else if(d->width!=self.width || d->height!=self.height)
            require(r.resize(s.context,self.target,d->width,d->height),"Resize demo target");
        self.width=d->width;self.height=d->height;

        const auto vp=*projection * *view;
        StratumRenderFrame f{sizeof(f),self.target,d->tag,{}, {eye.x,eye.y,eye.z},
                              {-0.4f,-0.32f,1},{0.061f,0.078f,0.106f,1}};
        std::copy_n(vp.data(),16,f.view_projection);
        std::vector<StratumWorldDraw> world_draws;
        bool use_world=false;
        if(viewport && !d->stress) {
            StratumService world{sizeof(world)};
            require(self.host->query_service(self.host->context,STRATUM_WORLD_ID,STRATUM_WORLD_VERSION,&world),"World service");
            if(world.functions_size!=sizeof(StratumWorldFunctions)) throw std::runtime_error("World ABI mismatch");
            const auto& api=*static_cast<const StratumWorldFunctions*>(world.functions);
            const auto collect=[](void* dest,const StratumWorldDraw* draw) noexcept -> StratumResult {
                try { static_cast<std::vector<StratumWorldDraw>*>(dest)->push_back(*draw); return STRATUM_OK; }
                catch(...) {return STRATUM_FAILED;}
            };
            const auto state=api.visit(world.context,collect,&world_draws);
            if(state!=STRATUM_NOT_FOUND) {
                require(state,"Enumerate world renderables");
                use_world=true;
            }
        }
        BrushUpload brushes{r,s.context,self.brush};
        if(!use_world){if(self.brush.mesh)release_brush(r,s.context,self.brush);release_surfaces(r,s.context,self.surfaces);self.surfaceSerial=0;}
        if(use_world){
            StratumService service{sizeof(service)};
            const auto status=self.host->query_service(self.host->context,STRATUM_WORLD_BRUSH_SURFACE_ID,1,&service);
            if(status==STRATUM_OK){
                if(service.functions_size!=sizeof(StratumBrushSurfaceFunctions))throw std::runtime_error("Brush surface ABI mismatch");
                SurfaceUpload uploader{r,s.context,self};
                require(static_cast<const StratumBrushSurfaceFunctions*>(service.functions)->batches(service.context,upload_surfaces,&uploader),"Prepare brush surface batches");
                brushes.grid_step=uploader.gridStep;
            } else {require(status==STRATUM_NOT_FOUND?STRATUM_OK:status,"Brush surface service");release_surfaces(r,s.context,self.surfaces);self.surfaceSerial=0;}
        }
        if(use_world&&self.surfaces.empty()) {
            StratumService service{sizeof(service)};
            require(self.host->query_service(self.host->context,STRATUM_WORLD_BRUSH_ID,1,&service),"Brush mesh service");
            if(service.functions_size!=sizeof(StratumWorldBrushFunctions))throw std::runtime_error("Brush mesh ABI mismatch");
            const auto& api=*static_cast<const StratumWorldBrushFunctions*>(service.functions);
            require(api.mesh(service.context,upload_brush,&brushes),"Prepare world brush mesh");
        } else if(use_world&&self.brush.mesh)release_brush(r,s.context,self.brush);
        // Viewport frames use a native, world-anchored procedural grid. The old
        // finite mesh remains only in the original demonstration service.
        const bool showGrid=viewport&&viewport->show_grid;
        std::vector<StratumDraw> draws;
        draws.reserve(world_draws.size()+self.base.size()+1);
        for(const auto& item:d->stress?self.stress:self.base){
            if((viewport&&item.grid)||(use_world&&!item.grid)) continue;
            Vec4 tint=item.tint;
            if(d->mode==STRATUM_WIREFRAME && item.texture) tint={0.79f,0.86f,0.92f,1};
            StratumDraw draw{sizeof(draw),item.grid?static_cast<uint32_t>(STRATUM_UNLIT):d->mode,item.mesh,
                d->mode==STRATUM_WIREFRAME?0:item.texture,0,{},
                {tint.x,tint.y,tint.z,tint.w},0.16f,36};
            std::copy_n(item.transform.data(),16,draw.model);
            draws.push_back(draw);
        }
        StratumService materials{sizeof(materials)};
        const StratumWorldPreviewMaterialFunctions* materialApi=nullptr;
        if(use_world){require(self.host->query_service(self.host->context,STRATUM_WORLD_PREVIEW_MATERIAL_ID,STRATUM_WORLD_PREVIEW_MATERIAL_VERSION,&materials),"World preview materials");
            if(materials.functions_size!=sizeof(StratumWorldPreviewMaterialFunctions))throw std::runtime_error("Preview material ABI mismatch");
            materialApi=static_cast<const StratumWorldPreviewMaterialFunctions*>(materials.functions);}
        StratumService textureRefs{sizeof(textureRefs)};
        const StratumWorldTextureFunctions* textureApi=nullptr;
        if(use_world&&self.host->query_service(self.host->context,STRATUM_WORLD_TEXTURE_ID,1,&textureRefs)==STRATUM_OK&&textureRefs.functions_size==sizeof(StratumWorldTextureFunctions))textureApi=static_cast<const StratumWorldTextureFunctions*>(textureRefs.functions);
        ExternalTextures external(self,r,s.context);
        SceneMaterialX mxScene(self,r,s.context,external);
        std::map<size_t,StratumMxDraw> mxDraws;
        StratumService linkRefs{sizeof(linkRefs)},linkedAssets{sizeof(linkedAssets)};
        const StratumWorldMaterialLinkFunctions* links=nullptr;
        const StratumMaterialAssetFunctions* assetApi=nullptr;
        if(use_world&&self.host->query_service(self.host->context,STRATUM_WORLD_MATERIAL_LINK_ID,1,&linkRefs)==STRATUM_OK&&linkRefs.functions_size==sizeof(StratumWorldMaterialLinkFunctions))links=static_cast<const StratumWorldMaterialLinkFunctions*>(linkRefs.functions);
        if(links&&self.host->query_service(self.host->context,STRATUM_MATERIAL_ASSET_SERVICE_ID,1,&linkedAssets)==STRATUM_OK&&linkedAssets.functions_size==sizeof(StratumMaterialAssetFunctions))assetApi=static_cast<const StratumMaterialAssetFunctions*>(linkedAssets.functions);
        const auto rev=assetApi?assetApi->revision(linkedAssets.context):0;
        if(rev!=self.materialRevision||self.linkedMaterials.size()>1024){self.linkedMaterials.clear();self.materialRevision=rev;}
        auto resolveLink=[&](const char* id,uint32_t& preset,float* tint,char* texture)->bool {
            if(!*id)return false;
            if(!assetApi)throw std::runtime_error("Material asset service unavailable");
            auto it=self.linkedMaterials.find(id);
            if(it==self.linkedMaterials.end()){
                StratumMaterialValue value{};const auto result=assetApi->get(linkedAssets.context,id,&value);
                if(result!=STRATUM_OK&&result!=STRATUM_NOT_FOUND)require(result,"Resolve linked material");
                it=self.linkedMaterials.emplace(id,result==STRATUM_OK?std::optional{value}:std::nullopt).first;
            }
            if(!it->second){preset=0;std::fill_n(tint,4,1.f);texture[0]=0;return true;}
            const auto& v=*it->second;preset=v.preset;if(preset>=STRATUM_PREVIEW_COUNT)throw std::runtime_error("Invalid linked material preset");
            std::copy_n(v.tint,4,tint);std::copy_n(v.texture,64,texture);return false;
        };
        for(const auto& item:world_draws) {
            uint32_t material=0;if(materialApi)require(materialApi->get(materials.context,item.entity,&material),"Get preview material");
            char textureId[64]{},linkId[64]{};float tint[4];std::copy_n(item.tint,4,tint);
            if(textureApi)require(textureApi->mesh(textureRefs.context,item.entity,textureId,sizeof(textureId)),"Mesh texture reference");
            if(links)require(links->mesh(linkRefs.context,item.entity,linkId,sizeof(linkId)),"Mesh material link");
            const bool missing=resolveLink(linkId,material,tint,textureId);
            if(material>=STRATUM_PREVIEW_COUNT)throw std::runtime_error("Invalid preview material");
            if(material&&d->mode!=STRATUM_WIREFRAME&&!self.preview_textures[material]){
                const auto pixels=preview_pixels(material);
                const StratumTextureDesc tex{sizeof(tex),previewDimension,previewDimension,previewDimension*4,STRATUM_SRGBA8,1,1,1,pixels.size(),pixels.data()};
                require(r.texture(s.context,&tex,&self.preview_textures[material]),"Upload original preview albedo");
            }
            const auto imported=d->mode!=STRATUM_WIREFRAME?(missing?external.fallback():external.get(textureId)):0;
            const bool textured=material&&d->mode!=STRATUM_WIREFRAME&&!imported;
            if(textured&&!self.preview_program)require(r.builtin_program(s.context,STRATUM_BUILTIN_WORLD_ALBEDO,&self.preview_program),"Create world-mapped preview shader");
            StratumDraw draw{sizeof(draw),d->mode,self.meshes.at(item.primitive),imported?imported:textured?self.preview_textures[material]:0,textured?self.preview_program:0,{}, {},textured?(material==STRATUM_PREVIEW_STEEL?.22f:.035f):.16f,36};
            std::copy_n(item.matrix,16,draw.model);
            std::copy_n(tint,4,draw.tint);
            if(missing&&*linkId&&d->mode==STRATUM_LIT&&mxScene.mx){
                try{if(const auto* p=mxScene.get(linkId);p&&p->program){StratumMxDraw packet{};if(mxScene.packet(*p,linkId,draw,mxScene.primitive(item.primitive),{draw.model[12],draw.model[13],draw.model[14]},packet))mxDraws.emplace(draws.size(),packet);}}
                catch(const std::exception& ex){mxScene.warn(linkId,ex.what());}
            }
            draws.push_back(draw);
        }
        if(use_world&&self.brush.mesh) {
            StratumDraw draw{sizeof(draw),d->mode,self.brush.mesh,0,0,{}, {0.65f,0.68f,0.72f,1},0.16f,36};
            const auto identity=Mat4::Identity();
            std::copy_n(identity.data(),16,draw.model);
            draws.push_back(draw);
        }
        if(use_world)for(size_t i=0;i<self.surfaces.size();++i){
            auto& item=self.surfaces[i];
            auto material=item.material;char textureId[64]{},linkId[64]{};auto tint=item.tint;
            if(textureApi)require(textureApi->surface(textureRefs.context,self.surfaceSerial,static_cast<uint32_t>(i),textureId,sizeof(textureId)),"Brush texture reference");
            if(links)require(links->surface(linkRefs.context,self.surfaceSerial,static_cast<uint32_t>(i),linkId,sizeof(linkId)),"Brush material link");
            const bool missing=resolveLink(linkId,material,tint.data(),textureId);
            const bool textured=material&&d->mode!=STRATUM_WIREFRAME;
            if(textured&&!self.preview_textures[material]){
                const auto pixels=preview_pixels(material);
                const StratumTextureDesc tex{sizeof(tex),previewDimension,previewDimension,previewDimension*4,STRATUM_SRGBA8,1,1,1,pixels.size(),pixels.data()};
                require(r.texture(s.context,&tex,&self.preview_textures[material]),"Upload brush albedo");
            }
            const auto imported=d->mode!=STRATUM_WIREFRAME?(missing?external.fallback():external.get(textureId)):0;
            // program=0: use native mesh UVs, not the mesh-preview triplanar shader.
            StratumDraw draw{sizeof(draw),d->mode,item.mesh.mesh,imported?imported:textured?self.preview_textures[material]:0,0,{}, {},.16f,36};
            const auto identity=Mat4::Identity();std::copy_n(identity.data(),16,draw.model);std::copy_n(tint.data(),4,draw.tint);
            if(missing&&*linkId&&d->mode==STRATUM_LIT&&mxScene.mx){
                try{if(const auto* p=mxScene.get(linkId);p&&p->program){StratumMxDraw packet{};if(mxScene.packet(*p,linkId,draw,mxScene.surface(item),item.center,packet))mxDraws.emplace(draws.size(),packet);}}
                catch(const std::exception& ex){mxScene.warn(linkId,ex.what());}
            }
            draws.push_back(draw);
        }
        std::vector<StratumDraw> casters;
        std::vector<StratumMxDraw> masks;
        if(!mxScene.vkCapture){
            casters.reserve(draws.size());
            for(size_t i=0;i<draws.size();++i){
                const auto material=mxDraws.find(i);
                if(material==mxDraws.end()||material->second.render.blend==STRATUM_MX_OPAQUE)casters.push_back(draws[i]);
                else if(material->second.render.blend==STRATUM_MX_MASKED)masks.push_back(material->second);
            }
            if(!masks.empty()){
                StratumService shadow{sizeof(shadow)};
                require(self.host->query_service(self.host->context,STRATUM_MATERIALX_SHADOW_ID,1,&shadow),"Find MaterialX cutout shadow service");
                if(shadow.functions_size!=sizeof(StratumMaterialXShadowFunctions))throw std::runtime_error("MaterialX cutout shadow ABI");
                const auto& api=*static_cast<const StratumMaterialXShadowFunctions*>(shadow.functions);
                require(api.prepare(shadow.context,masks.data(),static_cast<uint32_t>(masks.size())),"Prepare MaterialX cutout shadows");
            }
        }
        const auto& solid=mxScene.vkCapture?draws:casters;
        const float focus[]{look.x,look.y,look.z};
        require(r.prepare_lighting(s.context,&f,focus,d->orthographic,solid.data(),static_cast<uint32_t>(solid.size())),"Prepare editor lighting");
        std::vector<const StratumMxDraw*> transparent;
        for(const auto& [_,packet]:mxDraws)if(stratum::mxpass::blended(packet.render.blend))transparent.push_back(&packet);
        const auto forward=TryNormalize(look-eye).value_or(Forward);
        std::ranges::stable_sort(transparent,{},[&](const auto* packet){
            const auto& v=packet->sort_center;return -Dot(Vec3{v[0],v[1],v[2]},forward);
        });
        require(r.begin(s.context,&f),"Demo begin");
        for(size_t i=0;i<draws.size();++i){
            const auto mx=mxDraws.find(i);
            if(mx!=mxDraws.end()&&stratum::mxpass::blended(mx->second.render.blend))continue;
            const auto result=mx==mxDraws.end()?r.draw(s.context,&draws[i]):mxScene.mx->draw(mxScene.graphics.context,&mx->second);
            if(result!=STRATUM_OK){(void)r.end(s.context,0,0);require(result,"Draw scene geometry");}
        }
        for(const auto* packet:transparent){
            const auto result=mxScene.mx->draw(mxScene.graphics.context,packet);
            if(result!=STRATUM_OK){(void)r.end(s.context,0,0);require(result,"Draw transparent MaterialX geometry");}
        }
        if(showGrid) {
            uint32_t plane=0;
            if(d->orthographic)if(const auto outward=TryNormalize(eye-look)) {
                if(std::abs(outward->x)>0.9999f)plane=2;
                else if(std::abs(outward->y)>0.9999f)plane=1;
            }
            const StratumEditorGridDisplayDesc grid{{sizeof(StratumEditorGridDisplayDesc),plane,brushes.grid_step,d->orthographic},
                stratum::grid::renderScale(d->width,d->height,d->display_width,d->display_height)};
            const auto result=r.grid(s.context,&grid.base);
            if(result!=STRATUM_OK){(void)r.end(s.context,0,0);require(result,"Draw editor grid");}
        }
        require(r.end(s.context,d->display_width,d->display_height),"Demo end");
        *target=self.target;
        return STRATUM_OK;
    });
}
StratumResult frame(void* ptr,const StratumDemoFrame* d,StratumRenderHandle* target) noexcept {
    return render_frame(ptr,d,nullptr,target);
}
StratumResult camera_frame(void* ptr,const StratumDemoFrame* d,const StratumDemoCamera* camera,StratumRenderHandle* target) noexcept {
    if(!camera) return STRATUM_INVALID;
    return render_frame(ptr,d,camera,target);
}
constexpr StratumDemoCameraFunctions camera_functions{camera_frame};
StratumResult viewport_frame(void* ptr,const StratumDemoFrame* d,const StratumDemoViewport* v,StratumRenderHandle* target) noexcept {
    if(!v || v->size!=sizeof(*v)) return STRATUM_INVALID;
    return render_frame(ptr,d,&v->camera,target,v);
}
constexpr StratumDemoViewportFunctions viewport_functions{viewport_frame};
StratumResult count(void* ptr,uint32_t* out) noexcept {
    const auto& self=*static_cast<Demo*>(ptr);
    if(self.thread!=std::this_thread::get_id()) return STRATUM_WRONG_STATE;
    if(!out) return STRATUM_INVALID;
    *out=static_cast<uint32_t>(self.base.size());return STRATUM_OK;
}
StratumResult object(void* ptr,uint32_t index,StratumDemoObjectInfo* out) noexcept {
    const auto& self=*static_cast<Demo*>(ptr);
    if(self.thread!=std::this_thread::get_id()) return STRATUM_WRONG_STATE;
    if(!out||out->size!=sizeof(*out)) return STRATUM_INVALID;
    constexpr const char* names[]{"Floor","Grid","Checker Cube","Striped Sphere","Orange Cube","Triangle"};
    if(index>=self.base.size()||index>=sizeof(names)/sizeof(names[0])) return STRATUM_NOT_FOUND;
    const auto& item=self.base[index];*out={};out->size=sizeof(*out);
    std::memcpy(out->name,names[index],std::strlen(names[index])+1);
    std::copy_n(item.transform.data(),16,out->model);
    out->tint[0]=item.tint.x;out->tint[1]=item.tint.y;out->tint[2]=item.tint.z;out->tint[3]=item.tint.w;
    out->textured=item.texture?1u:0u;out->grid=item.grid?1u:0u;return STRATUM_OK;
}
constexpr StratumDemoInspectFunctions inspect_functions{count,object};
constexpr StratumRenderDemoFunctions functions{frame};
StratumResult preview_impl(void* ptr,uint32_t primitive,uint32_t material,const float* tint,const char* texture,uint64_t tag,StratumRenderHandle* out,bool materialPreview,const StratumDemoMaterialView* camera=nullptr) noexcept {
    auto& self=*static_cast<Demo*>(ptr);
    if(self.thread!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    if(!out||primitive<STRATUM_WORLD_CUBE||primitive>STRATUM_WORLD_PLANE||material>=STRATUM_PREVIEW_COUNT||!tint||!texture)return STRATUM_INVALID;
    for(unsigned i=0;i<4;++i)if(!std::isfinite(tint[i])||tint[i]<0||tint[i]>1)return STRATUM_INVALID;
    if(camera){
        if(camera->size!=sizeof(*camera)||!materialPreview)return STRATUM_INVALID;
        const float v[]{camera->yaw,camera->pitch,camera->distance,camera->pan_x,camera->pan_y,camera->light_yaw,camera->background};
        for(auto n:v)if(!std::isfinite(n))return STRATUM_INVALID;
        if(std::abs(camera->yaw)>360||std::abs(camera->pitch)>85||camera->distance<140||camera->distance>900||std::abs(camera->pan_x)>200||std::abs(camera->pan_y)>200||std::abs(camera->light_yaw)>360||camera->background<0||camera->background>0.3f)return STRATUM_INVALID;
    }
    return guard(self.host,[&]() -> StratumResult {
        const uint32_t size=materialPreview?STRATUM_DEMO_MATERIAL_PREVIEW_SIZE:96u;
        auto& thumbnail=materialPreview?self.materialThumbnail:self.thumbnail;
        const auto service=renderer(self);
        const auto& r=*static_cast<const StratumGraphicsFunctions*>(service.functions);
        StratumGpuTime time{};
        while(r.gpu_time(service.context,&time)==STRATUM_OK){}
        if(!thumbnail)require(r.target(service.context,size,size,&thumbnail),"Create preview target");
        Vec3 eye{-190,-235,185},look{},light{-.4f,-.32f,1.f};
        float background[]{.025f,.03f,.04f,1.f};
        if(camera){
            const float y=DegreesToRadians(camera->yaw),p=DegreesToRadians(camera->pitch),l=DegreesToRadians(camera->light_yaw);
            const Vec3 radial{std::cos(p)*std::cos(y),std::cos(p)*std::sin(y),std::sin(p)};
            const Vec3 right{-std::sin(y),std::cos(y),0};
            const Vec3 up{-std::sin(p)*std::cos(y),-std::sin(p)*std::sin(y),std::cos(p)};
            look=right*camera->pan_x+up*camera->pan_y;eye=look+radial*camera->distance;
            light={.51f*std::cos(l),.51f*std::sin(l),1.f};
            background[0]=background[1]=background[2]=camera->background;
        }
        const auto view=TryLookAtRH(eye,look,Up);
        const auto p=TryPerspectiveRH_NO(DegreesToRadians(37.0f),1,5,1200);
        if(!view||!p)return STRATUM_FAILED;
        const auto vp=*p * *view;
        StratumRenderFrame f{sizeof(f),thumbnail,tag,{}, {eye.x,eye.y,eye.z},{light.x,light.y,light.z},{background[0],background[1],background[2],background[3]}};
        std::copy_n(vp.data(),16,f.view_projection);
        StratumRenderHandle albedo{},program{};
        ExternalTextures external(self,r,service.context);
        if(materialPreview){
            if(material&&!self.preview_textures[material]){
                const auto pixels=preview_pixels(material);
                const StratumTextureDesc tex{sizeof(tex),previewDimension,previewDimension,previewDimension*4,STRATUM_SRGBA8,1,1,1,pixels.size(),pixels.data()};
                require(r.texture(service.context,&tex,&self.preview_textures[material]),"Upload material preview albedo");
            }
            if(*texture)albedo=external.get(texture);
            else if(material){albedo=self.preview_textures[material];if(!self.preview_program)require(r.builtin_program(service.context,STRATUM_BUILTIN_WORLD_ALBEDO,&self.preview_program),"Create material preview shader");program=self.preview_program;}
        }
        StratumDraw draw{sizeof(draw),STRATUM_LIT,self.meshes.at(primitive),albedo,program,{}, {},material?(material==STRATUM_PREVIEW_STEEL?.22f:.035f):.16f,32};
        std::copy_n(tint,4,draw.tint);
        const auto transform=primitive==STRATUM_WORLD_PLANE?Scale({0.11f,0.11f,1}):Mat4::Identity();
        std::copy_n(transform.data(),16,draw.model);
        require(r.begin(service.context,&f),"Begin preview");
        const auto submitted=r.draw(service.context,&draw);
        const auto ended=r.end(service.context,0,0);
        require(submitted,"Draw preview");
        require(ended,"End preview");
        *out=thumbnail;
        return STRATUM_OK;
    });
}
StratumResult preview(void* ptr,uint32_t primitive,uint64_t tag,StratumRenderHandle* out) noexcept {
    constexpr float tint[]{.44f,.66f,.88f,1};return preview_impl(ptr,primitive,0,tint,"",tag,out,false);
}
StratumResult STRATUM_CALL material_preview(void* ptr,uint32_t primitive,uint32_t material,const float* tint,const char* texture,uint64_t tag,StratumRenderHandle* out) noexcept {
    return preview_impl(ptr,primitive,material,tint,texture,tag,out,true);
}
StratumResult STRATUM_CALL material_view(void* ptr,uint32_t primitive,uint32_t material,const float* tint,const char* texture,const StratumDemoMaterialView* view,uint64_t tag,StratumRenderHandle* out) noexcept {
    if(!view)return STRATUM_INVALID;
    return preview_impl(ptr,primitive,material,tint,texture,tag,out,true,view);
}
// Analytic tangent frames of the built-in preview primitives. Not a mesh import
// tangent generator: arbitrary and mirrored-UV Brush geometry is a separate gate.
StratumRenderHandle upload_mx_preview(const StratumGraphicsFunctions& r,void* ctx,const StratumMaterialXGraphicsFunctions& mx,void* mxctx,uint32_t primitive){
    const auto geom=primitive==STRATUM_WORLD_CUBE?cube():primitive==STRATUM_WORLD_SPHERE?sphere():plane();
    std::vector<MxVertex> data;data.reserve(geom.vertices.size());
    for(size_t i=0;i<geom.vertices.size();++i){const auto& v=geom.vertices[i];Vec3 t,b;
        if(primitive==STRATUM_WORLD_SPHERE){const auto phi=Tau<float>*v.uv.x;t={-std::sin(phi),std::cos(phi),0};b=Cross(v.normal,t);}
        else{const size_t start=i/4*4;const auto& p=geom.vertices[start].position;
            t=*TryNormalize(geom.vertices[start+1].position-p);b=*TryNormalize(geom.vertices[start+3].position-p);}
        data.push_back({v,t,b});
    }
    return upload_mx_geometry(r,ctx,mx,mxctx,data,geom.indices).mesh;
}
BrushDraw upload_mx_geometry(const StratumGraphicsFunctions& r,void* ctx,const StratumMaterialXGraphicsFunctions& mx,void* mxctx,const std::vector<MxVertex>& data,const std::vector<uint32_t>& indices){
    BrushDraw candidate{};
    try{
        const StratumBufferDesc vb{sizeof(vb),STRATUM_VERTEX_BUFFER,0,data.size()*sizeof(MxVertex),data.data()};
        const StratumBufferDesc ib{sizeof(ib),STRATUM_INDEX_BUFFER,0,indices.size()*4,indices.data()};
        require(r.buffer(ctx,&vb,&candidate.vertex),"Upload MaterialX preview vertices");require(r.buffer(ctx,&ib,&candidate.index),"Upload MaterialX preview indices");
        const StratumMxMeshDesc desc{{sizeof(StratumMxMeshDesc),STRATUM_TRIANGLES,static_cast<uint32_t>(data.size()),static_cast<uint32_t>(indices.size()),sizeof(MxVertex),offsetof(MxVertex,base)+offsetof(Vertex,position),offsetof(MxVertex,base)+offsetof(Vertex,normal),offsetof(MxVertex,base)+offsetof(Vertex,uv),offsetof(MxVertex,base)+offsetof(Vertex,color),candidate.vertex,candidate.index},offsetof(MxVertex,tangent),offsetof(MxVertex,bitangent)};
        require(mx.mesh(mxctx,&desc,&candidate.mesh),"Create MaterialX tangent mesh");return candidate;
    }catch(...){release_brush(r,ctx,candidate);throw;}
}
StratumResult STRATUM_CALL mx_preview(void* ptr,uint32_t primitive,const char* report,uint32_t bytes,const StratumDemoMaterialView* camera,uint64_t tag,StratumRenderHandle* out,uint32_t* compiled) noexcept {
    auto& self=*static_cast<Demo*>(ptr);if(self.thread!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    if(!report||!bytes||bytes>1000000||!out||!compiled||primitive<STRATUM_WORLD_CUBE||primitive>STRATUM_WORLD_PLANE)return STRATUM_INVALID;
    const bool studioView=camera&&camera->size==sizeof(StratumDemoMaterialStudioView);
    const auto stage=studioView?reinterpret_cast<const StratumDemoMaterialStudioView*>(camera)->stage:0;
    if(camera){if((camera->size!=sizeof(*camera)&&!studioView)||stage>1)return STRATUM_INVALID;
        const float values[]{camera->yaw,camera->pitch,camera->distance,camera->pan_x,camera->pan_y,camera->light_yaw,camera->background};for(auto v:values)if(!std::isfinite(v))return STRATUM_INVALID;
        if(std::abs(camera->yaw)>360||std::abs(camera->pitch)>85||camera->distance<140||camera->distance>900||std::abs(camera->pan_x)>200||std::abs(camera->pan_y)>200||std::abs(camera->light_yaw)>360||camera->background<0||camera->background>.3f)return STRATUM_INVALID;}
    return guard(self.host,[&]() -> StratumResult {
        const auto service=renderer(self);const auto& r=*static_cast<const StratumGraphicsFunctions*>(service.functions);
        StratumService native{sizeof(native)};
        require(self.host->query_service(self.host->context,STRATUM_MATERIALX_GRAPHICS_ID,1,&native),"MaterialX OpenGL execution service");
        if(native.functions_size!=sizeof(StratumMaterialXGraphicsFunctions))return STRATUM_INVALID;
        const auto& mx=*static_cast<const StratumMaterialXGraphicsFunctions*>(native.functions);
        const auto source=mx_source(nlohmann::json::parse(report,report+bytes));
        const auto& vertex=source.vertex;const auto& fragment=source.fragment;const auto& samplers=source.samplers;
        // Keep last valid program until replacement compiled and linked. One preview program
        // only; unlike a scene program cache, this cannot grow with the authored graph count.
        *compiled=0;
        if(!self.mxProgram||vertex!=self.mxVertex||fragment!=self.mxFragment||samplers!=self.mxSamplers){
            std::vector<const char*> names;for(const auto& name:samplers)names.push_back(name.c_str());
            const StratumMxProgramDesc desc{sizeof(desc),static_cast<uint32_t>(names.size()),vertex.c_str(),fragment.c_str(),names.data()};
            StratumRenderHandle program{};require(mx.program(native.context,&desc,&program),"Compile MaterialX OpenGL shader");
            if(self.mxProgram)(void)r.destroy(service.context,self.mxProgram);self.mxProgram=program;
            self.mxVertex=vertex;self.mxFragment=fragment;self.mxSamplers=samplers;*compiled=1;
        }
        if(!self.mxMeshes.at(primitive))self.mxMeshes.at(primitive)=upload_mx_preview(r,service.context,mx,native.context,primitive);
        constexpr auto side=STRATUM_DEMO_MATERIAL_PREVIEW_SIZE;if(!self.mxTarget)require(r.target(service.context,side,side,&self.mxTarget),"Create MaterialX preview target");
        StratumMxDraw draw{};draw.base.size=sizeof(draw);draw.base.mode=STRATUM_LIT;draw.base.mesh=self.mxMeshes.at(primitive);draw.base.program=self.mxProgram;
        ExternalTextures external(self,r,service.context);draw.texture_count=static_cast<uint32_t>(source.textures.size());
        for(size_t i=0;i<source.textures.size();++i){const auto& texture=source.textures[i];draw.textures[i]=external.get(texture.id,texture.linearData);if(!draw.textures[i]||draw.textures[i]==self.missingTexture)throw std::runtime_error("MaterialX texture unavailable or over budget");}
        draw.environment=external.environment;
        draw.render=source.render;
        Vec3 eye{-190,-235,185},look{},light{-.4f,-.32f,1.f};float background=.03f;
        if(camera){const float y=DegreesToRadians(camera->yaw),p=DegreesToRadians(camera->pitch),l=DegreesToRadians(camera->light_yaw);
            const Vec3 radial{std::cos(p)*std::cos(y),std::cos(p)*std::sin(y),std::sin(p)},right{-std::sin(y),std::cos(y),0},up{-std::sin(p)*std::cos(y),-std::sin(p)*std::sin(y),std::cos(p)};
            look=right*camera->pan_x+up*camera->pan_y;eye=look+radial*camera->distance;light={.51f*std::cos(l),.51f*std::sin(l),1.f};background=camera->background;}
        const auto view=TryLookAtRH(eye,look,Up),projection=TryPerspectiveRH_NO(DegreesToRadians(37.f),1,5,1200);if(!view||!projection)return STRATUM_INVALID;
        const auto vp=*projection * *view,model=primitive==STRATUM_WORLD_PLANE?Scale({.11f,.11f,1}):Mat4::Identity();
        StratumRenderFrame frame{sizeof(frame),self.mxTarget,tag,{}, {eye.x,eye.y,eye.z},{light.x,light.y,light.z},{background,background,background,1}};
        std::copy_n(vp.data(),16,frame.view_projection);std::copy_n(model.data(),16,draw.base.model);
        StratumGpuTime time{};while(r.gpu_time(service.context,&time)==STRATUM_OK){}
        require(r.begin(service.context,&frame),"Begin MaterialX preview");
        StratumResult floorStatus=STRATUM_OK;
        if(stage){
            StratumDraw floor{};floor.size=sizeof(floor);floor.mode=STRATUM_LIT;floor.mesh=self.meshes.at(STRATUM_WORLD_PLANE);
            floor.shininess=24.f;
            const auto transform=stratum::preview_geometry::materialStageTransform(primitive==STRATUM_WORLD_PLANE);
            const auto& color=stratum::preview_geometry::materialStageColor;
            std::copy_n(transform.data(),16,floor.model);
            for(size_t channel=0;channel<4;++channel)floor.tint[channel]=color[channel];
            floorStatus=r.draw(service.context,&floor);
        }
        const auto status=mx.draw(native.context,&draw);const auto ended=r.end(service.context,0,0);
        require(floorStatus,"Draw material preview stage");
        require(status,"Draw native MaterialX");require(ended,"End MaterialX preview");*out=self.mxTarget;return STRATUM_OK;
    });
}
constexpr StratumDemoMxPreviewFunctions mx_preview_api{mx_preview};
StratumResult STRATUM_CALL set_environment(void* ptr,const char* id,float intensity,float yaw,uint32_t samples) noexcept {
    auto& self=*static_cast<Demo*>(ptr);
    return guard(self.host,[&]() -> StratumResult {
        if(self.thread!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
        const StratumMxEnvironment config{intensity,yaw,samples,stratum::mxenv::mips,0};
        if(!id||!stratum::mxenv::valid(config))return STRATUM_INVALID;
        std::string next(id);
        if(next.size()>128)return STRATUM_INVALID;
        if(self.hdriId!=next){self.hdriId=std::move(next);self.unavailableHdri.clear();}
        self.environment=config;
        return STRATUM_OK;
    });
}
constexpr StratumDemoEnvironmentFunctions environment_api{set_environment};
constexpr StratumDemoMaterialViewFunctions material_view_api{material_view};
constexpr StratumDemoPreviewFunctions preview_api{preview};
constexpr StratumDemoMaterialPreviewFunctions material_preview_api{material_preview};
StratumResult init(void* ptr) noexcept {
    auto& self=*static_cast<Demo*>(ptr);
    return guard(self.host,[&]() -> StratumResult {
        const auto s=renderer(self);
        const auto& r=*static_cast<const StratumGraphicsFunctions*>(s.functions);
        const auto box=upload(r,s.context,cube());
        const auto ball=upload(r,s.context,sphere());
        const auto floor=upload(r,s.context,plane());
        self.meshes={0,box,ball,floor};
        const auto guide=upload(r,s.context,grid(),true);
        const auto tri=upload(r,s.context,triangle());
        const auto checker=pattern(r,s.context,false), stripes=pattern(r,s.context,true);
        self.base={
            {floor,0,Mat4::Identity(),{0.16f,0.185f,0.20f,1}},
            {guide,0,Mat4::Identity(),{1,1,1,1},true},
            {box,checker,Translation({0,0,50})*FromLinear(RotationZ(0.23f)),{1,1,1,1}},
            {ball,stripes,Translation({-18,-148,57})*Scale({1,1,1.14f}),{0.65f,0.90f,1,1}},
            {box,0,Translation({23,133,42})*FromLinear(RotationZ(-0.35f))*Scale({-1.14f,0.88f,0.84f}),
             {0.94f,0.36f,0.13f,1}},
            {tri,0,Translation({120,155,3})*FromLinear(RotationZ(0.4f)),{1,1,1,1}}
        };
        self.stress.reserve(1000);
        for(int y=0;y<25;++y) for(int x=0;x<40;++x){
            const float px=(static_cast<float>(x)-19.5f)*62,py=(static_cast<float>(y)-12)*62;
            const float z=18+static_cast<float>((x*3+y*5)%11)*2;
            const Vec4 color{0.46f+0.045f*static_cast<float>(x%9),0.57f+0.04f*static_cast<float>(y%7),
                             0.69f,1};
            self.stress.push_back({box,checker,Translation({px,py,z})*Scale({0.40f,0.40f,z*0.02f}),color});
        }
        const StratumService service{sizeof(service),1,&functions,&self,sizeof(functions)};
        StratumToken token{};
        const auto result=self.host->register_service(self.host->context,STRATUM_RENDER_DEMO_ID,&service,&token);
        if(result!=STRATUM_OK) return result;
        const StratumService inspect{sizeof(inspect),1,&inspect_functions,&self,sizeof(inspect_functions)};
        const auto inspected=self.host->register_service(self.host->context,STRATUM_DEMO_INSPECT_ID,&inspect,&token);
        if(inspected!=STRATUM_OK) return inspected;
        const StratumService camera{sizeof(camera),1,&camera_functions,&self,sizeof(camera_functions)};
        const auto registered=self.host->register_service(self.host->context,STRATUM_DEMO_CAMERA_ID,&camera,&token);
        if(registered!=STRATUM_OK) return registered;
        const StratumService viewport{sizeof(viewport),1,&viewport_functions,&self,sizeof(viewport_functions)};
        const auto view=self.host->register_service(self.host->context,STRATUM_DEMO_VIEWPORT_ID,&viewport,&token);
        if(view!=STRATUM_OK)return view;
        const StratumService preview_service{sizeof(preview_service),1,&preview_api,&self,sizeof(preview_api)};
        const auto previewRegistered=self.host->register_service(self.host->context,STRATUM_DEMO_PREVIEW_ID,&preview_service,&token);
        if(previewRegistered!=STRATUM_OK)return previewRegistered;
        const StratumService material_service{sizeof(material_service),1,&material_preview_api,&self,sizeof(material_preview_api)};
        const auto materialRegistered=self.host->register_service(self.host->context,STRATUM_DEMO_MATERIAL_PREVIEW_ID,&material_service,&token);
        if(materialRegistered!=STRATUM_OK)return materialRegistered;
        const StratumService material_view_service{sizeof(material_view_service),1,&material_view_api,&self,sizeof(material_view_api)};
        const auto materialViewRegistered=self.host->register_service(self.host->context,STRATUM_DEMO_MATERIAL_VIEW_ID,&material_view_service,&token);
        if(materialViewRegistered!=STRATUM_OK)return materialViewRegistered;
        const StratumService mx{sizeof(mx),1,&mx_preview_api,&self,sizeof(mx_preview_api)};
        const auto mxRegistered=self.host->register_service(self.host->context,STRATUM_DEMO_MX_PREVIEW_ID,&mx,&token);
        if(mxRegistered!=STRATUM_OK)return mxRegistered;
        const StratumService environment{sizeof(environment),1,&environment_api,&self,sizeof(environment_api)};
        return self.host->register_service(self.host->context,STRATUM_DEMO_ENVIRONMENT_ID,&environment,&token);
    });
}
StratumResult start(void*) noexcept {return STRATUM_OK;}
void cleanup(void*) noexcept {}
}
extern "C" STRATUM_EXPORT StratumResult STRATUM_CALL
StratumQueryModule(uint32_t abi,StratumModuleApi* out) noexcept {
    if(abi!=STRATUM_ABI_VERSION || !out || out->size!=sizeof(*out)) return STRATUM_INVALID;
    *out={sizeof(*out),STRATUM_ABI_VERSION,STRATUM_RENDER_DEMO_ID,"0.1.0",STRATUM_BUILD_CONFIG,
          stratum::sdk::create<Demo>,init,start,nullptr,cleanup,cleanup,stratum::sdk::destroy<Demo>};
    return STRATUM_OK;
}
