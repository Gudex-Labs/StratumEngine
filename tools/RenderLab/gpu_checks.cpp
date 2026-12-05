#include "lab.hpp"
#include "primitives.hpp"
#include <stratum/render_pipeline.h>
#include <stratum/editor_lighting.h>
#include <stratum/graphics.h>

#include <algorithm>
#include <array>
#include <iostream>

namespace lab {
namespace {
using demo::Vertex;
using demo::Geometry;
struct MeshBuffers { StratumRenderHandle mesh{},vertex{},index{}; };
MeshBuffers upload(Renderer r,const Geometry& g,bool dynamic=false) {
    MeshBuffers h;
    const StratumBufferDesc vb{sizeof(vb),STRATUM_VERTEX_BUFFER,dynamic?1u:0u,
                               g.vertices.size()*sizeof(Vertex),g.vertices.data()};
    checked(r.api.buffer(r.context,&vb,&h.vertex),"GPU test VBO");
    if(!g.indices.empty()){
        const StratumBufferDesc ib{sizeof(ib),STRATUM_INDEX_BUFFER,0,g.indices.size()*4,g.indices.data()};
        checked(r.api.buffer(r.context,&ib,&h.index),"GPU test EBO");
    }
    const StratumMeshDesc md{sizeof(md),STRATUM_TRIANGLES,static_cast<uint32_t>(g.vertices.size()),
        static_cast<uint32_t>(g.indices.size()),sizeof(Vertex),offsetof(Vertex,position),
        offsetof(Vertex,normal),offsetof(Vertex,uv),STRATUM_NO_ATTRIBUTE,h.vertex,h.index};
    checked(r.api.mesh(r.context,&md,&h.mesh),"GPU test VAO");
    return h;
}
void release(Renderer r,MeshBuffers m) {
    checked(r.api.destroy(r.context,m.mesh),"Destroy test mesh");
    checked(r.api.destroy(r.context,m.vertex),"Destroy test VBO");
    if(m.index) checked(r.api.destroy(r.context,m.index),"Destroy test EBO");
}
StratumDraw draw(StratumRenderHandle mesh,const Mat4& matrix,Vec4 tint,
                 uint32_t mode=STRATUM_UNLIT,StratumRenderHandle texture=0) {
    StratumDraw d{sizeof(d),mode,mesh,texture,0,{}, {tint.x,tint.y,tint.z,tint.w},0,32};
    std::copy_n(matrix.data(),16,d.model);
    return d;
}
void submit(Renderer r,StratumRenderHandle target,std::span<const StratumDraw> draws,
            uint64_t tag,const Mat4& vp=Mat4::Identity(),uint32_t w=0,uint32_t h=0) {
    StratumRenderFrame f{sizeof(f),target,tag,{}, {0,0,5},{0,0,1},{0,0,0,1}};
    std::copy_n(vp.data(),16,f.view_projection);
    checked(r.api.begin(r.context,&f),"Begin GPU fixture");
    for(const auto& item:draws) checked(r.api.draw(r.context,&item),"GPU fixture draw");
    checked(r.api.end(r.context,w,h),"End GPU fixture");
}
using Pixel=std::array<int,4>;
Pixel pixel(std::span<const uint8_t> data,uint32_t width,uint32_t x,uint32_t y) {
    const auto i=(static_cast<size_t>(y)*width+x)*4;
    require(i+4<=data.size(),"Pixel sample beyond image");
    return {data[i],data[i+1],data[i+2],data[i+3]};
}
void expect(Pixel got,Pixel wanted,int tolerance,std::string_view label,int channels=4) {
    for(int channel=0;channel<channels;++channel){
        const auto i=static_cast<size_t>(channel);
        if(std::abs(got[i]-wanted[i])>tolerance)
            throw std::runtime_error(std::string(label)+" channel="+std::to_string(i)+
                                     " expected="+std::to_string(wanted[i])+" actual="+std::to_string(got[i]));
    }
}
int srgb(double linear) {
    const double mapped=linear<=0.0031308?12.92*linear:1.055*std::pow(linear,1/2.4)-0.055;
    return static_cast<int>(std::lround(mapped*255));
}
}

void verify(Session& session,const fs::path& out) {
    const auto r=session.renderer();
    const auto graphics=session.window();
    StratumDrawable drawable{};drawable.size=sizeof(drawable);
    checked(graphics.api.drawable(graphics.context,&drawable),"QA drawable");
    const auto dw=static_cast<uint32_t>(drawable.width),dh=static_cast<uint32_t>(drawable.height);
    constexpr uint32_t width=160,height=128;
    StratumRenderHandle target{};
    checked(r.api.target(r.context,width,height,&target),"RGBA/depth target");
    uint32_t w=width,h=height;
    uint64_t tag=0;
    const auto read=[&]{return pixels(r,target,w,h);};
    const auto center=[&]{return pixel(read(),w,w/2,h/2);};
    const auto bad=[&](StratumResult status,std::string_view name){require(status!=STRATUM_OK,name);};
    try{
        const Vec3 n{0.70710678f,0,0.70710678f};
        Geometry tri{{{{-0.7f,-0.65f,0},n,{0,0}},{{0.7f,-0.65f,0},n,{1,0}},
                     {{0,0.72f,0},n,{0.5f,1}}},{0,1,2}};
        const auto mesh=upload(r,tri,true);
        const auto identity=Mat4::Identity();
        auto quarter=draw(mesh.mesh,identity,{0.25f,0.25f,0.25f,0.5f});
        submit(r,target,std::span(&quarter,1),++tag,identity,dw,dh);
        const auto gray=read();
        expect(pixel(gray,w,w/2,h/2),{137,137,137,128},1,"linear .25 encoded once");
        expect(pixel(gray,w,3,3),{0,0,0,255},1,"Triangle exterior");
        expect(pixel(pixels(r,0,dw,dh),dw,dw/2,dh/2),{137,137,137,128},2,"Display gamma",3);
        // The new API-neutral scene path and legacy v1 must reach the same device and pixels.
        const auto gal=get<StratumGraphicsFunctions>(session.modules,STRATUM_GRAPHICS_ID);
        StratumGraphicsCaps caps{};caps.size=sizeof(caps);
        checked(gal.api.capabilities(gal.context,&caps),"GAL capabilities");
        require(caps.api==STRATUM_GRAPHICS_OPENGL&&caps.major>=4&&caps.max_texture>=2048&&caps.features==63,"Active graphics capabilities");
        StratumGraphicsCaps invalidCaps{};
        require(gal.api.capabilities(gal.context,&invalidCaps)==STRATUM_INVALID,"Reject wrong caps size");
        StratumRenderHandle galProgram{};
        require(gal.api.builtin_program(gal.context,UINT32_MAX,&galProgram)==STRATUM_INVALID&&galProgram==0,"Reject unknown builtin program");
        checked(gal.api.builtin_program(gal.context,STRATUM_BUILTIN_WORLD_ALBEDO,&galProgram),"Create API-neutral material program");
        checked(gal.api.destroy(gal.context,galProgram),"Destroy API-neutral material program");
        StratumRenderFrame neutral{sizeof(neutral),target,++tag,{}, {0,0,5},{0,0,1},{0,0,0,1}};
        std::copy_n(identity.data(),16,neutral.view_projection);
        checked(gal.api.begin(gal.context,&neutral),"GAL begin");
        checked(gal.api.draw(gal.context,&quarter),"GAL draw");
        checked(gal.api.end(gal.context,0,0),"GAL end");
        std::vector<uint8_t> neutralPixels(gray.size());
        checked(gal.api.read_rgba8(gal.context,target,neutralPixels.data(),neutralPixels.size()),"GAL readback");
        require(neutralPixels==gray,"GAL and legacy render identical pixels");
        StratumGraphicsStats neutralStats{};neutralStats.size=sizeof(neutralStats);
        checked(gal.api.stats(gal.context,&neutralStats),"GAL stats");
        require(neutralStats.submitted_frames==stats(r).submitted_frames&&neutralStats.errors==stats(r).gl_errors,"GAL shares legacy device counters");
        std::cout<<"PASS API-neutral GAL and legacy pixel parity\n";
        tga(out/"triangle.tga",gray,w,h);
        std::cout<<"PASS triangle area, RGBA8/sRGB 0.25 -> 137 and default framebuffer\n";
        // A value above one must survive the scene buffer until exposure is applied.
        const auto pipeline=get<StratumRenderPipelineFunctions>(session.modules,STRATUM_RENDER_PIPELINE_ID);
        const auto configure=[&](uint32_t aa,float ev){const StratumPipelineOptions options{sizeof(options),aa,ev};checked(pipeline.api.configure(pipeline.context,&options),"Configure HDR/AA");};
        const auto state=[&]{StratumPipelineInfo info{};info.size=sizeof(info);checked(pipeline.api.info(pipeline.context,&info),"HDR/AA diagnostics");return info;};
        auto bright=draw(mesh.mesh,identity,{2.0f,0.5f,0.125f,0.5f});
        configure(STRATUM_AA_OFF,-2);
        submit(r,target,std::span(&bright,1),++tag);
        expect(center(),{srgb(.5),srgb(.125),srgb(.03125),128},2,"HDR >1 retained through exposure");
        configure(STRATUM_AA_OFF,0);
        submit(r,target,std::span(&quarter,1),++tag);
        const auto noaa=read();
        const auto baseStorage=stats(r).storage_bytes;
        for(uint32_t requested:{STRATUM_AA_FXAA,STRATUM_AA_MSAA2,STRATUM_AA_MSAA4}){
            configure(requested,0);submit(r,target,std::span(&quarter,1),++tag);
            const auto actual=state();
            require(actual.requested_aa==requested && (actual.active_aa==STRATUM_AA_FXAA||actual.active_aa==STRATUM_AA_MSAA2||actual.active_aa==STRATUM_AA_MSAA4),"AA diagnostics");
            require(actual.samples==(actual.active_aa==STRATUM_AA_FXAA?1u:actual.active_aa),"AA sample count");
            expect(center(),{137,137,137,128},2,"AA interior color");
            require(read()!=noaa,"AA changes actual edge pixels");
            if(actual.samples>1)require(stats(r).storage_bytes==baseStorage+uint64_t{w}*h*12*actual.samples,"MSAA storage accounting");
            auto nearDraw=draw(mesh.mesh,Translation({0,0,-.3f}),{1,0,0,1});
            auto farDraw=draw(mesh.mesh,Translation({0,0,.3f}),{0,1,0,1});
            std::array depthTest{nearDraw,farDraw};
            submit(r,target,depthTest,++tag);expect(center(),{255,0,0,255},2,"AA depth occlusion");
            if(actual.samples>1){
                const auto memory=stats(r).storage_bytes;
                submit(r,target,depthTest,++tag);require(stats(r).storage_bytes==memory,"Stable MSAA resources");
            }
        }
        configure(STRATUM_AA_OFF,0);
        submit(r,target,std::span(&quarter,1),++tag);
        require(stats(r).storage_bytes==baseStorage,"MSAA resources released when disabled");
        const StratumPipelineOptions invalid{sizeof(invalid),3,0};
        require(pipeline.api.configure(pipeline.context,&invalid)==STRATUM_INVALID,"Reject invalid AA mode");
        std::cout<<"PASS HDR exposure, FXAA/MSAA edge coverage, depth, allocation and release\n";

        // Actual shadow-map and sky coverage, not just a configuration assertion.
        const auto lighting=get<StratumEditorLightingFunctions>(session.modules,STRATUM_EDITOR_LIGHTING_ID);
        Geometry floor{{{{-200,-200,0},{0,0,1},{0,0}},{{200,-200,0},{0,0,1},{1,0}},
                        {{200,200,0},{0,0,1},{1,1}},{{-200,200,0},{0,0,1},{0,1}}},{0,1,2,0,2,3}};
        Geometry caster{{{{-.7f,-.65f,0},{0,0,1},{0,0}},{{.7f,-.65f,0},{0,0,1},{1,0}},
                        {{0,.72f,0},{0,0,1},{.5f,1}}},{0,1,2}};
        const auto ground=upload(r,floor),occluder=upload(r,caster);
        const auto lightRender=[&](bool enabled,uint32_t shadowSize,bool sky,bool ortho,bool geometry){
            const StratumEditorLightingOptions opts{sizeof(opts),enabled?1u:0u,shadowSize,sky?1u:0u};
            checked(lighting.api.configure(lighting.context,&opts),"Configure preview lighting");
            StratumRenderFrame f{sizeof(f),target,++tag,{}, {0,0,1000},{.6f,0,1},{.03f,.04f,.05f,1}};
            const auto v=TryLookAtRH({0,0,1000},{0,0,0},{0,1,0});
            const auto proj=ortho?TryOrthographicRH_NO(-200,200,-160,160,5,2000):TryPerspectiveRH_NO(DegreesToRadians(50.f),1.25f,5,2000);
            require(v&&proj,"Valid lighting test camera");const auto vp=*proj**v;std::copy_n(vp.data(),16,f.view_projection);
            const std::array draws{draw(ground.mesh,identity,{.65f,.65f,.65f,1},STRATUM_LIT),
                draw(occluder.mesh,Translation({0,0,100})*Scale({50,50,1}),{.65f,.65f,.65f,1},STRATUM_LIT)};
            const float focus[]{0,0,0};
            checked(lighting.api.prepare(lighting.context,&f,focus,ortho?1u:0u,draws.data(),geometry?2u:0u),"Shadow pass");
            checked(r.api.begin(r.context,&f),"Begin lit fixture");
            if(geometry)for(const auto& item:draws)checked(r.api.draw(r.context,&item),"Draw lit fixture");
            checked(r.api.end(r.context,0,0),"End lit fixture");
            StratumEditorLightingInfo info{};info.size=sizeof(info);checked(lighting.api.info(lighting.context,&info),"Lighting diagnostics");
            require(info.enabled==(enabled?1u:0u)&&info.shadow_size==(enabled?shadowSize:0u)&&info.sky==(enabled&&sky&&!ortho?1u:0u),"Active lighting settings");
            require(info.shadow_draws==(enabled&&shadowSize&&geometry?(ortho?2u:6u):0u),"Actual cascade caster passes");
            return read();
        };
        const auto noShadow=lightRender(true,0,false,true,true);
        for(uint32_t size:{1024u,2048u}){
            const auto shadow=lightRender(true,size,false,true,true);
            const auto a=pixel(noShadow,w,56,64),b=pixel(shadow,w,56,64);
            require(a[0]>b[0]+20&&b[0]>60,"Actual cast shadow with nonzero ambient fill");
            expect(pixel(shadow,w,120,64),pixel(noShadow,w,120,64),2,"No false shadow on unoccluded plane");
        }
        const auto perspectiveOff=lightRender(true,0,false,false,true),perspectiveShadow=lightRender(true,1024,false,false,true);
        require(perspectiveOff!=perspectiveShadow,"Perspective cascade shadows affect pixels");
        const auto skyOff=lightRender(true,0,false,false,false),skyOn=lightRender(true,0,true,false,false);
        require(skyOff!=skyOn&&lightRender(true,0,true,true,false)==skyOff,"Procedural sky only in perspective");
        (void)lightRender(false,0,false,true,false);
        require(stats(r).storage_bytes==baseStorage+uint64_t{floor.vertices.size()+caster.vertices.size()}*sizeof(Vertex)+uint64_t{floor.indices.size()+caster.indices.size()}*4,"Shadow storage released");
        release(r,ground);release(r,occluder);
        require(stats(r).storage_bytes==baseStorage,"Preview geometry released");
        std::cout<<"PASS preview daylight, real cast shadows 1024/2048, ambient fill, sky and resource release\n";

        const auto red=draw(mesh.mesh,Translation({0,0,-0.35f}),{1,0,0,1});
        const auto green=draw(mesh.mesh,Translation({0,0,0.35f}),{0,1,0,1});
        std::array occlusion{red,green};
        submit(r,target,occlusion,++tag);
        expect(center(),{255,0,0,255},1,"Depth with far last");
        std::ranges::reverse(occlusion);
        submit(r,target,occlusion,++tag);
        expect(center(),{255,0,0,255},1,"Depth with near last");
        std::swap(tri.indices[1],tri.indices[2]);
        const auto back=upload(r,tri);
        const auto reversed=draw(back.mesh,identity,{1,0,0,1});
        submit(r,target,std::span(&reversed,1),++tag);
        expect(center(),{0,0,0,255},1,"Back face culled");
        const auto reflected=draw(mesh.mesh,Scale({-1,1,1}),{1,0,0,1});
        submit(r,target,std::span(&reflected,1),++tag);
        expect(center(),{255,0,0,255},1,"Mirrored front visible");
        std::cout<<"PASS depth both orders, winding and mirror\n";

        const auto wire=draw(mesh.mesh,identity,{1,1,1,1},STRATUM_WIREFRAME);
        submit(r,target,std::span(&wire,1),++tag);
        const auto wires=read();
        expect(pixel(wires,w,w/2,h/2),{0,0,0,255},1,"Wire interior empty");
        require(std::count(wires.begin(),wires.end(),255)>static_cast<ptrdiff_t>(w*h),"Wire edges visible");
        const auto lit=draw(mesh.mesh,Scale({0.8f,1,0.2f}),{0.5f,0.5f,0.5f,1},STRATUM_LIT);
        submit(r,target,std::span(&lit,1),++tag);
        const auto luminance=srgb(0.5*(0.24+0.68*4/std::sqrt(17.0)));
        expect(center(),{luminance,luminance,luminance,255},2,"Inverse transpose lighting");
        StratumRenderFrame f{sizeof(f),target,++tag,{}, {0,0,2},{0,0,1},{0,0,0,1}};
        std::copy_n(identity.data(),16,f.view_projection);
        checked(r.api.begin(r.context,&f),"Begin invalid draw tests");
        bad(r.api.begin(r.context,&f),"Nested frame");
        const auto singular=draw(mesh.mesh,Scale({1,1,0}),{1,1,1,1},STRATUM_LIT);
        require(r.api.draw(r.context,&singular)==STRATUM_INVALID,"Singular lit draw");
        const auto wrong=draw(mesh.vertex,identity,{1,1,1,1});
        require(r.api.draw(r.context,&wrong)==STRATUM_NOT_FOUND,"Wrong-kind handle");
        checked(r.api.end(r.context,0,0),"End invalid draw tests");
        bad(r.api.end(r.context,0,0),"End without Begin");
        std::cout<<"PASS Lit/Unlit/Wireframe, normal inverse transpose and state transitions\n";

        const auto scene_camera=*TryLookAtRH({},Forward,Up);
        constexpr Viewport viewport{0,0,static_cast<float>(width),static_cast<float>(height)};
        const auto perspective=*TryPerspectiveRH_NO(HalfPi<float>,1,10,1000);
        const auto ortho=*TryOrthographicRH_NO(-50,50,-50,50,10,1000);
        for(const Mat4 p:{perspective,ortho}){
            const auto vp=p*scene_camera;
            for(float x:{5.f,10.01f,50.f,999.f,1010.f}){
                // Model-local +Z faces the eye. Scale in proportion to depth in perspective.
                const float size=p==perspective?x*0.16f:9.0f;
                const Vec3 where{x,p==perspective?-x*0.15f:-10.0f,0};
                const auto tri_model=Translation(where)*FromLinear(Transpose(YUpBasis))*Scale({size,size,size});
                const auto model=draw(mesh.mesh,tri_model,{0,1,0,1});
                const auto projected=TryProject(where,vp,viewport);
                submit(r,target,std::span(&model,1),++tag,vp);
                const bool expected=x>=10&&x<=1000 && std::abs(where.y)<(p==perspective?x:50);
                if(projected && projected->pixelDepth.x>=1 && projected->pixelDepth.x<w-1){
                    const uint32_t px=static_cast<uint32_t>(projected->pixelDepth.x);
                    expect(pixel(read(),w,px,h/2),expected?Pixel{0,255,0,255}:Pixel{0,0,0,255},2,
                           p==perspective?"Projection perspective golden":"Projection ortho golden");
                } else require(!expected,"Expected in-viewport projection sample");
            }
        }
        std::cout<<"PASS CPU/GPU perspective and orthographic projection with near/far clipping\n";

        Geometry quad;
        demo::face(quad,{},Forward,Left,Up);
        const auto tex_quad=upload(r,quad);
        const std::array<uint8_t,24> asym{
            137,0,0,32, 0,255,0,64, 9,9,9,9,
            0,0,255,128, 255,255,255,255, 8,8,8,8};
        StratumTextureDesc texture{sizeof(texture),2,2,12,STRATUM_SRGBA8,0,0,1,asym.size(),asym.data()};
        StratumRenderHandle colored{};
        checked(r.api.texture(r.context,&texture,&colored),"Upload padded asymmetric sRGBA8");
        auto texdraw=draw(tex_quad.mesh,identity,{1,1,1,1},STRATUM_UNLIT,colored);
        submit(r,target,std::span(&texdraw,1),++tag);
        const auto quad_pixels=read();
        expect(pixel(quad_pixels,w,w/4,h/4),{137,0,0,32},1,"Texture lower left");
        expect(pixel(quad_pixels,w,3*w/4,h/4),{0,255,0,64},1,"Texture lower right");
        expect(pixel(quad_pixels,w,w/4,3*h/4),{0,0,255,128},1,"Texture upper left");
        expect(pixel(quad_pixels,w,3*w/4,3*h/4),{255,255,255,255},1,"Texture upper right");
        texture.format=STRATUM_RGBA8;
        StratumRenderHandle linear{};
        checked(r.api.texture(r.context,&texture,&linear),"Upload linear RGBA8");
        texdraw.texture=linear;
        submit(r,target,std::span(&texdraw,1),++tag);
        expect(pixel(read(),w,w/4,h/4),{srgb(137.0/255),0,0,32},1,"Linear texture color");
        texture.stride=9;
        StratumRenderHandle out_bad{};
        require(r.api.texture(r.context,&texture,&out_bad)==STRATUM_INVALID && !out_bad,"Invalid texture stride");
        std::cout<<"PASS texture origin, padded upload, mipmaps, linear and sRGB alpha\n";

        bad(r.api.resize(r.context,target,UINT32_MAX,0),"Invalid FBO extent");
        expect(pixel(read(),w,w/4,h/4),{srgb(137.0/255),0,0,32},1,"Old FBO preserved");
        w=257;h=113;
        checked(r.api.resize(r.context,target,w,h),"Resize FBO");
        submit(r,target,std::span(&quarter,1),++tag);
        expect(center(),{137,137,137,128},1,"Resized FBO payload");
        uint8_t small{};
        bad(r.api.read(r.context,target,&small,1),"Reject small readback");
        bad(r.api.update(r.context,mesh.vertex,UINT64_MAX,&small,1),"Reject overflowed update");
        checked(r.api.update(r.context,mesh.vertex,0,tri.vertices.data(),sizeof(Vertex)),
                "Dynamic buffer bounded subdata");
        bad(r.api.destroy(r.context,mesh.vertex),"Prevent destruction of referenced VBO");
        release(r,mesh);release(r,back);release(r,tex_quad);
        const auto reused=upload(r,tri);
        require(reused.mesh!=mesh.mesh,"Generation changed on slot reuse");
        require(r.api.destroy(r.context,mesh.mesh)==STRATUM_NOT_FOUND,"Reject stale handle / double deletion");
        release(r,reused);
        checked(r.api.destroy(r.context,colored),"Delete sRGBA8");
        checked(r.api.destroy(r.context,linear),"Delete RGBA8");
        checked(r.api.destroy(r.context,target),"Delete target");
        target=0;
        healthy(r);
        const auto before=stats(r);
        require(before.targets==0 && before.gl_errors==0,"No target and no GL errors after fixtures");
        std::cout<<"PASS transactional FBO resize, resource range and generation checks\n";
        StratumRenderHandle program{};
        checked(r.api.program(r.context,"scene.vert","scene.frag",&program),"Explicit program creation");
        checked(r.api.destroy(r.context,program),"Release program");
        program=0;
        bad(r.api.program(r.context,"../scene.vert","scene.frag",&program),"Reject shader traversal");
        bad(r.api.program(r.context,"missing.vert","scene.frag",&program),"Reject missing shader");
        bad(r.api.program(r.context,"qa-invalid.vert","scene.frag",&program),"Reject invalid GLSL");
        require(!program && stats(r).programs==before.programs && stats(r).gl_errors==0,"No failed shader allocation");
        std::cout<<"PASS actual GLSL compile log and rejected paths\nGPU SMOKE PASS\n";
    } catch(...) {
        if(target) {
            try{tga(out/"gpu-failure.tga",read(),w,h);}catch(...){}
        }
        throw;
    }
}
}
