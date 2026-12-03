#include "primitives.hpp"
#include <stratum/core/module_sdk.hpp>
#include <stratum/render_demo.h>
#include <stratum/render_demo_inspect.h>
#include <cstring>
#include <cmath>
#include <stratum/render_demo_camera.h>
#include <stratum/render_demo_viewport.h>
#include <stratum/world.h>
#include <stratum/world_brush.h>
#include <stratum/render_demo_preview.h>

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
struct Demo {
    explicit Demo(const StratumHostApi* api):host(api),thread(std::this_thread::get_id()){}
    const StratumHostApi* host;
    std::thread::id thread;
    StratumRenderHandle target{},thumbnail{};
    uint32_t width{},height{};
    std::vector<DrawItem> base,stress;
    std::array<StratumRenderHandle,4> meshes{};
    BrushDraw brush;
};

void require(StratumResult result,const char* label) {
    if(result!=STRATUM_OK) throw std::runtime_error(std::string(label)+" status="+std::to_string(result));
}
StratumService renderer(Demo& self) {
    StratumService s{};s.size=sizeof(s);
    require(self.host->query_service(self.host->context,STRATUM_RENDERER_ID,1,&s),"Query Renderer");
    if(s.functions_size!=sizeof(StratumRendererFunctions)) throw std::runtime_error("Renderer v1 table size");
    return s;
}
StratumRenderHandle upload(const StratumRendererFunctions& r,void* ctx,const Geometry& data,bool lines=false) {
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
StratumRenderHandle pattern(const StratumRendererFunctions& r,void* ctx,bool stripes) {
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
void release_brush(const StratumRendererFunctions& r,void* context,BrushDraw& mesh) noexcept {
    if(mesh.mesh)(void)r.destroy(context,mesh.mesh);
    if(mesh.index)(void)r.destroy(context,mesh.index);
    if(mesh.vertex)(void)r.destroy(context,mesh.vertex);
    mesh={};
}
struct BrushUpload {
    const StratumRendererFunctions& renderer;
    void* context;
    BrushDraw& cached;
    float grid_step{50};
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

Mat4 adaptive_grid(Vec3 eye,Vec3 look,float vertical,float fov,bool ortho,uint32_t h,float step) {
    const auto outward=TryNormalize(eye-look);
    const float field=ortho?vertical:Length(eye-look)*std::tan(DegreesToRadians(fov/2));
    const auto desired=2*field*14/static_cast<float>(h);
    while(step<desired&&step<10000)step*=2;
    Vec3 x=Forward,y=Left;
    if(ortho&&outward) {
        if(std::abs(outward->x)>0.9999f){x=Left;y=Up;}
        else if(std::abs(outward->y)>0.9999f){x=Forward;y=Up;}
    }
    const auto aligned=[&](Vec3 axis){return std::round(Dot(axis,look)/step)*step;};
    const Vec3 center=x*aligned(x)+y*aligned(y),z=Cross(x,y);
    const auto rotation=Mat3({x.x,x.y,x.z,y.x,y.y,y.z,z.x,z.y,z.z});
    return Translation(center)*FromLinear(rotation)*Scale({step/50,step/50,step/50});
}
StratumResult render_frame(void* ptr,const StratumDemoFrame* d,const StratumDemoCamera* camera,StratumRenderHandle* target,const StratumDemoViewport* viewport=nullptr) noexcept {
    auto& self=*static_cast<Demo*>(ptr);
    if(self.thread!=std::this_thread::get_id()) return STRATUM_WRONG_STATE;
    if(!d || d->size!=sizeof(*d) || !target || !d->width || !d->height ||
       d->mode<STRATUM_LIT || d->mode>STRATUM_WIREFRAME || d->orthographic>1 || d->stress>1)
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
        const auto& r=*static_cast<const StratumRendererFunctions*>(s.functions);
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
        if(viewport&&!use_world&&self.brush.mesh)release_brush(r,s.context,self.brush);
        if(use_world) {
            StratumService service{sizeof(service)};
            require(self.host->query_service(self.host->context,STRATUM_WORLD_BRUSH_ID,1,&service),"Brush mesh service");
            if(service.functions_size!=sizeof(StratumWorldBrushFunctions))throw std::runtime_error("Brush mesh ABI mismatch");
            const auto& api=*static_cast<const StratumWorldBrushFunctions*>(service.functions);
            require(api.mesh(service.context,upload_brush,&brushes),"Prepare world brush mesh");
        }
        const auto grid_model=use_world?adaptive_grid(eye,look,vertical,viewport->fov_degrees,d->orthographic!=0,d->height,brushes.grid_step):Mat4::Identity();
        require(r.begin(s.context,&f),"Demo begin");
        for(const auto& item:d->stress?self.stress:self.base){
            if((viewport && !viewport->show_grid && item.grid)||(use_world&&!item.grid)) continue;
            Vec4 tint=item.tint;
            if(d->mode==STRATUM_WIREFRAME && item.texture) tint={0.79f,0.86f,0.92f,1};
            StratumDraw draw{sizeof(draw),item.grid?static_cast<uint32_t>(STRATUM_UNLIT):d->mode,item.mesh,
                d->mode==STRATUM_WIREFRAME?0:item.texture,0,{},
                {tint.x,tint.y,tint.z,tint.w},0.16f,36};
            std::copy_n((item.grid&&use_world?grid_model:item.transform).data(),16,draw.model);
            require(r.draw(s.context,&draw),"Demo draw");
        }
        for(const auto& item:world_draws) {
            StratumDraw draw{sizeof(draw),d->mode,self.meshes.at(item.primitive),0,0,{}, {},0.16f,36};
            std::copy_n(item.matrix,16,draw.model);
            std::copy_n(item.tint,4,draw.tint);
            require(r.draw(s.context,&draw),"Draw world entity");
        }
        if(use_world&&self.brush.mesh) {
            StratumDraw draw{sizeof(draw),d->mode,self.brush.mesh,0,0,{}, {0.65f,0.68f,0.72f,1},0.16f,36};
            const auto identity=Mat4::Identity();
            std::copy_n(identity.data(),16,draw.model);
            const auto drawn=r.draw(s.context,&draw);
            if(drawn!=STRATUM_OK) {
                (void)r.end(s.context,0,0);
                require(drawn,"Draw CSG geometry");
            }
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
StratumResult preview(void* ptr,uint32_t primitive,uint64_t tag,StratumRenderHandle* out) noexcept {
    auto& self=*static_cast<Demo*>(ptr);
    if(self.thread!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    if(!out||primitive<STRATUM_WORLD_CUBE||primitive>STRATUM_WORLD_PLANE)return STRATUM_INVALID;
    return guard(self.host,[&]() -> StratumResult {
        constexpr uint32_t size=96;
        const auto service=renderer(self);
        const auto& r=*static_cast<const StratumRendererFunctions*>(service.functions);
        StratumGpuTime time{};
        while(r.gpu_time(service.context,&time)==STRATUM_OK){}
        if(!self.thumbnail)require(r.target(service.context,size,size,&self.thumbnail),"Create preview target");
        const Vec3 eye{-190,-235,185};
        const auto view=TryLookAtRH(eye,{},Up);
        const auto p=TryPerspectiveRH_NO(DegreesToRadians(37.0f),1,5,1200);
        if(!view||!p)return STRATUM_FAILED;
        const auto vp=*p * *view;
        StratumRenderFrame f{sizeof(f),self.thumbnail,tag,{}, {eye.x,eye.y,eye.z},{-0.4f,-0.32f,1},{0.025f,0.03f,0.04f,1}};
        std::copy_n(vp.data(),16,f.view_projection);
        StratumDraw draw{sizeof(draw),STRATUM_LIT,self.meshes.at(primitive),0,0,{}, {0.44f,0.66f,0.88f,1},0.16f,32};
        const auto transform=primitive==STRATUM_WORLD_PLANE?Scale({0.11f,0.11f,1}):Mat4::Identity();
        std::copy_n(transform.data(),16,draw.model);
        require(r.begin(service.context,&f),"Begin preview");
        const auto submitted=r.draw(service.context,&draw);
        const auto ended=r.end(service.context,0,0);
        require(submitted,"Draw preview");
        require(ended,"End preview");
        *out=self.thumbnail;
        return STRATUM_OK;
    });
}
constexpr StratumDemoPreviewFunctions preview_api{preview};
StratumResult init(void* ptr) noexcept {
    auto& self=*static_cast<Demo*>(ptr);
    return guard(self.host,[&]() -> StratumResult {
        const auto s=renderer(self);
        const auto& r=*static_cast<const StratumRendererFunctions*>(s.functions);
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
        return self.host->register_service(self.host->context,STRATUM_DEMO_PREVIEW_ID,&preview_service,&token);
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
