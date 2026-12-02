#include "primitives.hpp"
#include <stratum/core/module_sdk.hpp>
#include <stratum/render_demo.h>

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
struct Demo {
    explicit Demo(const StratumHostApi* api):host(api),thread(std::this_thread::get_id()){}
    const StratumHostApi* host;
    std::thread::id thread;
    StratumRenderHandle target{};
    uint32_t width{},height{};
    std::vector<DrawItem> base,stress;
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
StratumResult frame(void* ptr,const StratumDemoFrame* d,StratumRenderHandle* target) noexcept {
    auto& self=*static_cast<Demo*>(ptr);
    if(self.thread!=std::this_thread::get_id()) return STRATUM_WRONG_STATE;
    if(!d || d->size!=sizeof(*d) || !target || !d->width || !d->height ||
       d->mode<STRATUM_LIT || d->mode>STRATUM_WIREFRAME || d->orthographic>1 || d->stress>1)
        return STRATUM_INVALID;
    return guard(self.host,[&]() -> StratumResult {
        const auto s=renderer(self);
        const auto& r=*static_cast<const StratumRendererFunctions*>(s.functions);
        if(!self.target) require(r.target(s.context,d->width,d->height,&self.target),"Create demo target");
        else if(d->width!=self.width || d->height!=self.height)
            require(r.resize(s.context,self.target,d->width,d->height),"Resize demo target");
        self.width=d->width;self.height=d->height;

        const float aspect=static_cast<float>(d->width)/static_cast<float>(d->height);
        const Vec3 eye=d->stress?Vec3{-2400,-2100,2850}:Vec3{-420,-540,305};
        const auto view=TryLookAtRH(eye,d->stress?Vec3{0,0,30}:Vec3{0,0,58},Up);
        const float vertical=d->stress?1400.0f:305.0f;
        const auto projection=d->orthographic?TryOrthographicRH_NO(-vertical*aspect,vertical*aspect,-vertical,vertical,5,7000)
            :TryPerspectiveRH_NO(DegreesToRadians(51.0f),aspect,5,8500);
        if(!view||!projection) throw std::runtime_error("Demo camera outside supported projection");
        const auto vp=*projection * *view;
        StratumRenderFrame f{sizeof(f),self.target,d->tag,{}, {eye.x,eye.y,eye.z},
                              {-0.4f,-0.32f,1},{0.061f,0.078f,0.106f,1}};
        std::copy_n(vp.data(),16,f.view_projection);
        require(r.begin(s.context,&f),"Demo begin");
        for(const auto& item:d->stress?self.stress:self.base){
            Vec4 tint=item.tint;
            if(d->mode==STRATUM_WIREFRAME && item.texture) tint={0.79f,0.86f,0.92f,1};
            StratumDraw draw{sizeof(draw),item.grid?STRATUM_UNLIT:d->mode,item.mesh,
                d->mode==STRATUM_WIREFRAME?0:item.texture,0,{},
                {tint.x,tint.y,tint.z,tint.w},0.16f,36};
            std::copy_n(item.transform.data(),16,draw.model);
            require(r.draw(s.context,&draw),"Demo draw");
        }
        require(r.end(s.context,d->display_width,d->display_height),"Demo end");
        *target=self.target;
        return STRATUM_OK;
    });
}
constexpr StratumRenderDemoFunctions functions{frame};
StratumResult init(void* ptr) noexcept {
    auto& self=*static_cast<Demo*>(ptr);
    return guard(self.host,[&]() -> StratumResult {
        const auto s=renderer(self);
        const auto& r=*static_cast<const StratumRendererFunctions*>(s.functions);
        const auto box=upload(r,s.context,cube());
        const auto ball=upload(r,s.context,sphere());
        const auto floor=upload(r,s.context,plane());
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
        return self.host->register_service(self.host->context,STRATUM_RENDER_DEMO_ID,&service,&token);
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
