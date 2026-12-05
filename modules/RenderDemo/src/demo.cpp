#include "primitives.hpp"
#include "preview_materials.hpp"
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
#include <map>
#include <set>
#include <stratum/render_demo_preview.h>
#include <stratum/graphics.h>
#include <stratum/graph_program.h>
#include <stratum/shader_graph.hpp>
#include <stratum/editor_grid_policy.hpp>

#include <algorithm>
#include <string>
#include <thread>

namespace {
using namespace stratum::demo;
using stratum::sdk::guard;
namespace shader=stratum::materials::shader;
static_assert(stratum::materials::graph_texture_limit==STRATUM_GRAPH_EXTRA_TEXTURES+1);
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
struct SurfaceDraw {BrushDraw mesh;uint32_t material{};std::array<float,4> tint{};};
struct LinkedGraph {std::string source;std::vector<shader::Binding> bindings;};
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
    std::map<std::string,LinkedGraph> linkedGraphs;
    std::set<std::string> graphFailures,graphCapacityWarnings;
    std::map<std::string,StratumRenderHandle> externalTextures;
    uint64_t externalTextureBytes{};
    StratumRenderHandle missingTexture{};
};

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
    for(auto& item:meshes)release_brush(r,context,item.mesh);meshes.clear();
}
struct SurfaceUpload {const StratumGraphicsFunctions& r;void* context;Demo& demo;float gridStep{1};};
StratumResult STRATUM_CALL upload_surfaces(void* raw,uint64_t serial,float grid,const StratumBrushSurfaceBatch* batches,uint32_t count) noexcept {
    auto& s=*static_cast<SurfaceUpload*>(raw);s.gridStep=grid;
    if(s.demo.surfaceSerial==serial)return STRATUM_OK;
    if(count>128||(count&&!batches))return STRATUM_INVALID;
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
        }
    }catch(...){release_surfaces(s.r,s.context,candidate);return STRATUM_FAILED;}
    release_surfaces(s.r,s.context,s.demo.surfaces);s.demo.surfaces=std::move(candidate);s.demo.surfaceSerial=serial;
    return STRATUM_OK;
}

// External albedos share the native Graphics v1 upload path on both backends.
// At most eight unique imported textures per frame keeps the current Vulkan
// 16-layer array within budget including built-ins and the missing-texture marker.
struct ExternalTextures {
    Demo& self;const StratumGraphicsFunctions& r;void* ctx;
    StratumService service{sizeof(StratumService)};
    const StratumTextureAssetFunctions* api{};
    std::set<std::string> used;
    StratumService images{sizeof(images)};
    const StratumTextureImageFunctions* imageApi{};
    ExternalTextures(Demo& d,const StratumGraphicsFunctions& graphics,void* context):self(d),r(graphics),ctx(context){
        if(d.host->query_service(d.host->context,STRATUM_TEXTURE_ASSET_ID,1,&service)==STRATUM_OK&&service.functions_size==sizeof(StratumTextureAssetFunctions))api=static_cast<const StratumTextureAssetFunctions*>(service.functions);
        if(d.host->query_service(d.host->context,STRATUM_TEXTURE_ASSET_ID,STRATUM_TEXTURE_IMAGE_VERSION,&images)==STRATUM_OK&&images.functions_size==sizeof(StratumTextureImageFunctions))imageApi=static_cast<const StratumTextureImageFunctions*>(images.functions);
        const auto revision=imageApi?imageApi->revision(images.context):(api?api->revision(service.context):0);
        if(revision!=d.textureRevision||d.externalTextures.size()>24){
            for(const auto& [id,handle]:d.externalTextures)if(handle)(void)r.destroy(ctx,handle);
            d.externalTextures.clear();d.externalTextureBytes=0;d.textureRevision=revision;
        }
    }
    StratumRenderHandle fallback(){
        if(!self.missingTexture){
            std::array<uint8_t,16> px{255,0,255,255,0,0,0,255,0,0,0,255,255,0,255,255};
            const StratumTextureDesc desc{sizeof(desc),2,2,8,STRATUM_SRGBA8,1,1,1,px.size(),px.data()};
            require(r.texture(ctx,&desc,&self.missingTexture),"Upload missing albedo");
        }return self.missingTexture;
    }
    StratumRenderHandle get(const std::string& id){
        if(id.empty())return 0;
        // A missing service is a module-contract failure, not a missing asset.
        // Never let a diagnostic checkerboard masquerade as a successful import.
        if(!api&&!imageApi)throw std::runtime_error("Texture asset service unavailable (check RenderDemo module dependency)");
        if(!used.contains(id)&&used.size()>=8)return fallback();
        used.insert(id);
        if(auto it=self.externalTextures.find(id);it!=self.externalTextures.end())return it->second?it->second:fallback();
        struct Upload{const StratumGraphicsFunctions& r;void* ctx;uint64_t budget;StratumRenderHandle handle{};uint64_t bytes{};};
        constexpr uint64_t budget=512ull*1024*1024;
        Upload upload{r,ctx,budget-std::min(budget,self.externalTextureBytes)};
        const auto uploadImage=[](void* raw,const StratumTextureImage* image) noexcept -> StratumResult{
            if(!image||!image->pixels)return STRATUM_INVALID;
            auto& u=*static_cast<Upload*>(raw);
            uint32_t format;
            switch(image->format){
            case STRATUM_TEXTURE_SRGBA8:format=STRATUM_SRGBA8;break;
            case STRATUM_TEXTURE_LINEAR_RGBA8:format=STRATUM_RGBA8;break;
            case STRATUM_TEXTURE_LINEAR_RGBA16F:format=STRATUM_RGBA16F;break;
            default:return STRATUM_INVALID;
            }
            // A 2D mip chain with one narrow axis can approach twice the base level size.
            uint64_t pixels=0;
            for(auto w=image->width,h=image->height;w&&h;w=std::max(1u,w/2),h=std::max(1u,h/2)){
                pixels+=uint64_t(w)*h;
                if(w==1&&h==1)break;
            }
            const uint32_t pixelSize=format==STRATUM_RGBA16F?8:4;
            u.bytes=pixels*pixelSize;
            if(u.bytes>u.budget)return STRATUM_INVALID;
            const StratumTextureDesc d{sizeof(d),image->width,image->height,image->width*pixelSize,format,1,1,1,image->byte_count,image->pixels};
            return u.r.texture(u.ctx,&d,&u.handle);
        };
        const auto cb=[](void* raw,const uint8_t* pixels,uint32_t size) noexcept -> StratumResult{
            if(!pixels||size!=STRATUM_TEXTURE_BYTES)return STRATUM_INVALID;
            auto& u=*static_cast<Upload*>(raw);const StratumTextureDesc d{sizeof(d),STRATUM_TEXTURE_SIDE,STRATUM_TEXTURE_SIDE,STRATUM_TEXTURE_SIDE*4,STRATUM_SRGBA8,1,1,1,size,pixels};
            u.bytes=(uint64_t(size)*4-4)/3;
            return u.r.texture(u.ctx,&d,&u.handle);
        };
        auto status=imageApi?imageApi->get(images.context,id.c_str(),uploadImage,&upload):STRATUM_INVALID;
        if(status==STRATUM_INVALID&&api)status=api->get(service.context,id.c_str(),cb,&upload);
        if(status!=STRATUM_OK&&upload.handle){(void)r.destroy(ctx,upload.handle);upload.handle=0;}
        if(status!=STRATUM_NOT_FOUND)require(status,"Resolve/upload imported albedo");
        if(status==STRATUM_OK&&!upload.handle)throw std::runtime_error("Texture service returned success without a GPU resource");
        if(upload.handle)self.externalTextureBytes+=upload.bytes;
        self.externalTextures.emplace(id,upload.handle);return upload.handle?upload.handle:fallback();
    }
};
struct ExtraGraphTextures {
    std::array<StratumRenderHandle,STRATUM_GRAPH_EXTRA_TEXTURES> handles{};
    uint32_t count{};
};

ExtraGraphTextures bind_graph_textures(ExternalTextures& external,const std::vector<shader::Binding>& bindings,
                                      StratumDraw& draw){
    ExtraGraphTextures extra;
    for(size_t i=0;i<bindings.size();++i){
        const auto& binding=bindings[i];
        StratumRenderHandle handle{};
        if(binding.kind=="texture")handle=external.get(binding.id);
        else{
            const auto& presets=stratum::materials::presets;
            const auto found=std::ranges::find(presets,binding.id);
            if(found==presets.end())throw std::invalid_argument("Unknown material surface preset");
            const auto preset=static_cast<uint32_t>(found-presets.begin());
            auto& cached=external.self.preview_textures.at(preset);
            if(!cached){
                const auto pixels=preview_pixels(preset);
                const StratumTextureDesc desc{sizeof(desc),previewDimension,previewDimension,previewDimension*4,
                    STRATUM_SRGBA8,1,1,1,pixels.size(),pixels.data()};
                require(external.r.texture(external.ctx,&desc,&cached),"Upload material preset");
            }
            handle=cached;
        }
        if(i==0)draw.texture=handle;
        else extra.handles.at(extra.count++)=handle;
    }
    return extra;
}

StratumResult draw_with_graph_textures(const Demo& self,const StratumGraphicsFunctions& renderer,void* context,
                                      const StratumDraw& draw,const ExtraGraphTextures* extra){
    if(!extra||!extra->count)return renderer.draw(context,&draw);
    StratumService service{sizeof(service)};
    const auto result=self.host->query_service(self.host->context,STRATUM_GRAPH_TEXTURE_DRAW_ID,1,&service);
    if(result!=STRATUM_OK)return result;
    if(service.functions_size!=sizeof(StratumGraphTextureDrawFunctions))return STRATUM_INVALID;
    return static_cast<const StratumGraphTextureDrawFunctions*>(service.functions)->draw(service.context,&draw,
        extra->handles.data(),extra->count);
}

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
        StratumService linkRefs{sizeof(linkRefs)},linkedAssets{sizeof(linkedAssets)};
        const StratumWorldMaterialLinkFunctions* links=nullptr;
        const StratumMaterialAssetFunctions* assetApi=nullptr;
        if(use_world&&self.host->query_service(self.host->context,STRATUM_WORLD_MATERIAL_LINK_ID,1,&linkRefs)==STRATUM_OK&&linkRefs.functions_size==sizeof(StratumWorldMaterialLinkFunctions))links=static_cast<const StratumWorldMaterialLinkFunctions*>(linkRefs.functions);
        if(links&&self.host->query_service(self.host->context,STRATUM_MATERIAL_ASSET_SERVICE_ID,1,&linkedAssets)==STRATUM_OK&&linkedAssets.functions_size==sizeof(StratumMaterialAssetFunctions))assetApi=static_cast<const StratumMaterialAssetFunctions*>(linkedAssets.functions);
        const auto rev=assetApi?assetApi->revision(linkedAssets.context):0;
        if(rev!=self.materialRevision||self.linkedMaterials.size()>1024){self.linkedMaterials.clear();self.linkedGraphs.clear();self.graphFailures.clear();self.graphCapacityWarnings.clear();self.materialRevision=rev;}
        StratumService graphPrograms{sizeof(graphPrograms)},graphAssets{sizeof(graphAssets)};
        const StratumGraphProgramFunctions* programs=nullptr;
        const StratumMaterialGraphAssetFunctions* graphs=nullptr;
        // Optional generated graph program service (OpenGL or Vulkan provider).
        if(self.host->query_service(self.host->context,STRATUM_GRAPH_PROGRAM_ID,1,&graphPrograms)==STRATUM_OK&&graphPrograms.functions_size==sizeof(StratumGraphProgramFunctions)){
            programs=static_cast<const StratumGraphProgramFunctions*>(graphPrograms.functions);
            require(programs->begin_batch(graphPrograms.context),"Begin graph program batch");
            if(assetApi&&self.host->query_service(self.host->context,STRATUM_MATERIAL_GRAPH_ASSET_ID,1,&graphAssets)==STRATUM_OK&&graphAssets.functions_size==sizeof(StratumMaterialGraphAssetFunctions))graphs=static_cast<const StratumMaterialGraphAssetFunctions*>(graphAssets.functions);
        }
        std::map<size_t,ExtraGraphTextures> graphDrawTextures;
        auto applyGraph=[&](const char* id,bool missing,bool mapping,StratumDraw& draw){
            if(!graphs||!programs||!*id||missing||d->mode==STRATUM_WIREFRAME||self.graphFailures.contains(id))return;
            auto it=self.linkedGraphs.find(id);
            if(it==self.linkedGraphs.end()){
                std::string text;
                const auto receive=[](void* ptr,const char* bytes,uint32_t n) noexcept -> StratumResult {try{if(!bytes||!n||n>STRATUM_GRAPH_PROGRAM_MAX_JSON)return STRATUM_INVALID;static_cast<std::string*>(ptr)->assign(bytes,n);return STRATUM_OK;}catch(...){return STRATUM_FAILED;}};
                const auto status=graphs->get(graphAssets.context,id,receive,&text);
                if(status!=STRATUM_OK&&status!=STRATUM_NOT_FOUND)require(status,"Resolve material graph");
                auto bindings=text.empty()?std::vector<shader::Binding>{}:shader::lower(stratum::materials::Json::parse(text)).bindings;
                it=self.linkedGraphs.emplace(id,LinkedGraph{std::move(text),std::move(bindings)}).first;
            }
            const auto& graph=it->second;
            if(graph.source.empty())return; // legacy material v1
            StratumRenderHandle handle{};
            const auto status=programs->get(graphPrograms.context,graph.source.data(),static_cast<uint32_t>(graph.source.size()),mapping?1u:0u,&handle);
            if(status!=STRATUM_OK){
                // Keep the last compatible descriptor visible, never draw with a stale program.
                if(status==STRATUM_BUSY){
                    if(self.graphCapacityWarnings.insert(id).second)stratum::sdk::log(self.host,STRATUM_WARN,"Graph cache batch capacity reached; using compatible descriptor for this draw");
                }else if(self.graphFailures.insert(id).second)stratum::sdk::log(self.host,STRATUM_WARN,"Generated graph unavailable; rendering compatible descriptor until asset refresh");
                return;
            }
            draw.program=handle;std::fill_n(draw.tint,4,1.f);
            const auto extra=bind_graph_textures(external,graph.bindings,draw);
            if(extra.count)graphDrawTextures.emplace(draws.size(),extra);
        };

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
            applyGraph(linkId,missing,textured,draw);
            draws.push_back(draw);
        }
        if(use_world&&self.brush.mesh) {
            StratumDraw draw{sizeof(draw),d->mode,self.brush.mesh,0,0,{}, {0.65f,0.68f,0.72f,1},0.16f,36};
            const auto identity=Mat4::Identity();
            std::copy_n(identity.data(),16,draw.model);
            draws.push_back(draw);
        }
        if(use_world)for(size_t i=0;i<self.surfaces.size();++i){
            const auto& item=self.surfaces[i];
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
            applyGraph(linkId,missing,false,draw);
            draws.push_back(draw);
        }
        const float focus[]{look.x,look.y,look.z};
        require(r.prepare_lighting(s.context,&f,focus,d->orthographic,draws.data(),static_cast<uint32_t>(draws.size())),"Prepare editor lighting");
        require(r.begin(s.context,&f),"Demo begin");
        for(size_t i=0;i<draws.size();++i){
            const auto found=graphDrawTextures.find(i);
            const auto result=draw_with_graph_textures(self,r,s.context,draws[i],found==graphDrawTextures.end()?nullptr:&found->second);
            if(result!=STRATUM_OK){(void)r.end(s.context,0,0);require(result,"Draw scene geometry");}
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
StratumResult preview_impl(void* ptr,uint32_t primitive,uint32_t material,const float* tint,const char* texture,uint64_t tag,StratumRenderHandle* out,bool materialPreview,const StratumDemoMaterialView* camera=nullptr,const char* graph=nullptr,uint32_t graphSize=0) noexcept {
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
        if(materialPreview){
            if(material&&!self.preview_textures[material]){
                const auto pixels=preview_pixels(material);
                const StratumTextureDesc tex{sizeof(tex),previewDimension,previewDimension,previewDimension*4,STRATUM_SRGBA8,1,1,1,pixels.size(),pixels.data()};
                require(r.texture(service.context,&tex,&self.preview_textures[material]),"Upload material preview albedo");
            }
            if(*texture){ExternalTextures external(self,r,service.context);albedo=external.get(texture);}
            else if(material){albedo=self.preview_textures[material];if(!self.preview_program)require(r.builtin_program(service.context,STRATUM_BUILTIN_WORLD_ALBEDO,&self.preview_program),"Create material preview shader");program=self.preview_program;}
        }
        StratumDraw draw{sizeof(draw),STRATUM_LIT,self.meshes.at(primitive),albedo,program,{}, {},material?(material==STRATUM_PREVIEW_STEEL?.22f:.035f):.16f,32};
        std::copy_n(tint,4,draw.tint);
        ExtraGraphTextures extra;
        if(graph){
            StratumService svc{sizeof(svc)};
            require(self.host->query_service(self.host->context,STRATUM_GRAPH_PROGRAM_ID,1,&svc),"Native graph program service");
            if(svc.functions_size!=sizeof(StratumGraphProgramFunctions))return STRATUM_FAILED;
            const auto& api=*static_cast<const StratumGraphProgramFunctions*>(svc.functions);
            require(api.begin_batch(svc.context),"Begin preview graph batch");
            require(api.get(svc.context,graph,graphSize,material?1u:0u,&draw.program),"Compile native material graph");
            std::fill_n(draw.tint,4,1.f);
            ExternalTextures external(self,r,service.context);
            const auto programBindings=shader::lower(stratum::materials::Json::parse(graph,graph+graphSize)).bindings;
            extra=bind_graph_textures(external,programBindings,draw);
        }
        const auto transform=primitive==STRATUM_WORLD_PLANE?Scale({0.11f,0.11f,1}):Mat4::Identity();
        std::copy_n(transform.data(),16,draw.model);
        require(r.begin(service.context,&f),"Begin preview");
        const auto submitted=draw_with_graph_textures(self,r,service.context,draw,&extra);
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
StratumResult STRATUM_CALL graph_view(void* ptr,uint32_t primitive,uint32_t material,const float* tint,const char* texture,const StratumDemoMaterialView* view,const char* graph,uint32_t size,uint64_t tag,StratumRenderHandle* out) noexcept {
    if(!graph||!size||size>STRATUM_GRAPH_PROGRAM_MAX_JSON)return STRATUM_INVALID;
    return preview_impl(ptr,primitive,material,tint,texture,tag,out,true,view,graph,size);
}
constexpr StratumDemoGraphViewFunctions graph_view_api{graph_view};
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
        const auto viewRegistered=self.host->register_service(self.host->context,STRATUM_DEMO_MATERIAL_VIEW_ID,&material_view_service,&token);if(viewRegistered!=STRATUM_OK)return viewRegistered;
        const StratumService graph_service{sizeof(graph_service),1,&graph_view_api,&self,sizeof(graph_view_api)};
        return self.host->register_service(self.host->context,STRATUM_DEMO_GRAPH_VIEW_ID,&graph_service,&token);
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
