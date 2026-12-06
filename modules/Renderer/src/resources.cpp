#include <stratum/materialx_environment.hpp>
#include "device.hpp"

#include <algorithm>

namespace stratum::render {
StratumResult Device::buffer(const StratumBufferDesc* d,StratumRenderHandle* out) {
    if(active_) return STRATUM_WRONG_STATE;
    if(!d || !out || !ValidBuffer(*d)) return STRATUM_INVALID;
    Buffer b{Name(gl_,GL_BUFFER),d->bytes,d->dynamic!=0,0,{}};
    if(d->kind==STRATUM_INDEX_BUFFER){
        b.indices.resize(static_cast<size_t>(d->bytes/4));
        std::memcpy(b.indices.data(),d->data,static_cast<size_t>(d->bytes));
    }
    gl_.CreateBuffers(1,&b.name.id);
    if(!b.name.id) return STRATUM_FAILED;
    gl_.NamedBufferStorage(b.name.id,static_cast<GLsizeiptr>(d->bytes),d->data,
                           b.dynamic?GL_DYNAMIC_STORAGE_BIT:0);
    label(b.name,d->kind==STRATUM_INDEX_BUFFER?"Stratum index buffer":"Stratum vertex buffer");
    if(!check("Allocate geometry buffer")) return STRATUM_FAILED;
    *out=d->kind==STRATUM_INDEX_BUFFER?indices_.insert(std::move(b)):vertices_.insert(std::move(b));
    return STRATUM_OK;
}
StratumResult Device::update(StratumRenderHandle h,uint64_t offset,const void* data,uint64_t bytes) {
    if(active_) return STRATUM_WRONG_STATE;
    const bool index=Kind(h)==STRATUM_INDEX_BUFFER;
    auto* b=index?indices_.get(h):vertices_.get(h);
    if(!b) return STRATUM_NOT_FOUND;
    if(!data || !bytes || !b->dynamic || !Fits(b->bytes,offset,bytes) ||
       (index && ((offset|bytes)%4 || b->references))) return STRATUM_INVALID;
    gl_.NamedBufferSubData(b->name.id,static_cast<GLintptr>(offset),static_cast<GLsizeiptr>(bytes),data);
    if(!check("Update geometry buffer")) return STRATUM_FAILED;
    if(index) std::memcpy(b->indices.data()+offset/4,data,static_cast<size_t>(bytes));
    return STRATUM_OK;
}
StratumResult Device::mesh(const StratumMeshDesc* d,StratumRenderHandle* out) {
    if(active_) return STRATUM_WRONG_STATE;
    if(!d || !out || !ValidMesh(*d)) return STRATUM_INVALID;
    auto* vb=vertices_.get(d->vertices);
    auto* ib=d->indices?indices_.get(d->indices):nullptr;
    if(!vb || (d->indices&&!ib)) return STRATUM_NOT_FOUND;
    if(uint64_t{d->stride}*d->vertex_count>vb->bytes ||
       (ib && (d->index_count>ib->indices.size() || std::ranges::any_of(
       std::span(ib->indices).first(d->index_count),[&](uint32_t index){return index>=d->vertex_count;}))))
        return STRATUM_INVALID;
    const GLenum topology=d->topology==STRATUM_TRIANGLES?GL_TRIANGLES:GL_LINES;
    Mesh m{Name(gl_,GL_VERTEX_ARRAY),d->vertices,d->indices,topology,
           static_cast<GLsizei>(ib?d->index_count:d->vertex_count),d->color!=STRATUM_NO_ATTRIBUTE};
    gl_.CreateVertexArrays(1,&m.vao.id);
    if(!m.vao.id) return STRATUM_FAILED;
    gl_.VertexArrayVertexBuffer(m.vao.id,0,vb->name.id,0,static_cast<GLsizei>(d->stride));
    if(ib) gl_.VertexArrayElementBuffer(m.vao.id,ib->name.id);
    const uint32_t offsets[]{d->position,d->normal,d->uv,d->color};
    const GLint dimensions[]{3,3,2,4};
    for(GLuint i=0;i<(m.color?4u:3u);++i){
        gl_.EnableVertexArrayAttrib(m.vao.id,i);
        gl_.VertexArrayAttribFormat(m.vao.id,i,dimensions[i],GL_FLOAT,GL_FALSE,offsets[i]);
        gl_.VertexArrayAttribBinding(m.vao.id,i,0);
    }
    label(m.vao,"Stratum mesh VAO");
    if(!check("Configure mesh VAO")) return STRATUM_FAILED;
    *out=meshes_.insert(std::move(m));
    ++vb->references;
    if(ib) ++ib->references;
    return STRATUM_OK;
}
StratumResult Device::mx_mesh(const StratumMxMeshDesc* d,StratumRenderHandle* out) {
    if(active_)return STRATUM_WRONG_STATE;
    if(!d||!out||d->base.size!=sizeof(StratumMxMeshDesc)||d->base.topology!=STRATUM_TRIANGLES)return STRATUM_INVALID;
    auto base=d->base;base.size=sizeof(base);
    if(!ValidMesh(base)||base.color==STRATUM_NO_ATTRIBUTE)return STRATUM_INVALID;
    const uint32_t offsets[]{base.position,base.normal,base.uv,base.color,d->tangent,d->bitangent};
    const uint32_t sizes[]{12,12,8,16,12,12};
    for(unsigned i=4;i<6;++i){
        if(offsets[i]%4||!Fits(base.stride,offsets[i],sizes[i]))return STRATUM_INVALID;
        for(unsigned j=0;j<i;++j)if(offsets[i]<offsets[j]+sizes[j]&&offsets[j]<offsets[i]+sizes[i])return STRATUM_INVALID;
    }
    StratumRenderHandle handle{};const auto status=mesh(&base,&handle);if(status!=STRATUM_OK)return status;
    auto* m=meshes_.get(handle);
    for(GLuint i=4;i<6;++i){gl_.EnableVertexArrayAttrib(m->vao.id,i);gl_.VertexArrayAttribFormat(m->vao.id,i,3,GL_FLOAT,GL_FALSE,offsets[i]);gl_.VertexArrayAttribBinding(m->vao.id,i,0);}
    if(!check("Configure MaterialX tangent streams")){(void)destroy(handle);return STRATUM_FAILED;}
    m->materialx=true;*out=handle;return STRATUM_OK;
}
StratumResult Device::texture(const StratumTextureDesc* d,StratumRenderHandle* out) {
    if(active_) return STRATUM_WRONG_STATE;
    if(!d || !out || !ValidTexture(*d,info_.max_texture)) return STRATUM_INVALID;
    Texture t{Name(gl_,GL_TEXTURE)};
    const bool hdr=d->format==STRATUM_RGBA16F;
    const uint32_t pixelSize=hdr?8:4;
    uint32_t w=d->width,h=d->height;
    int levels=1;
    t.bytes=uint64_t{w}*h*pixelSize;
    while(d->mipmaps && (w>1 || h>1)){
        w=std::max(1u,w/2); h=std::max(1u,h/2);
        t.bytes+=uint64_t{w}*h*pixelSize; ++levels;
    }
    if(t.bytes>maxStorage+maxStorage/2) return STRATUM_INVALID;
    gl_.CreateTextures(GL_TEXTURE_2D,1,&t.name.id);
    if(!t.name.id) return STRATUM_FAILED;
    gl_.TextureStorage2D(t.name.id,levels,hdr?GL_RGBA16F:(d->format==STRATUM_SRGBA8?GL_SRGB8_ALPHA8:GL_RGBA8),
                          static_cast<GLsizei>(d->width),static_cast<GLsizei>(d->height));
    GLint align{},row{};
    gl_.GetIntegerv(GL_UNPACK_ALIGNMENT,&align);gl_.GetIntegerv(GL_UNPACK_ROW_LENGTH,&row);
    gl_.PixelStorei(GL_UNPACK_ALIGNMENT,1);gl_.PixelStorei(GL_UNPACK_ROW_LENGTH,static_cast<GLint>(d->stride/pixelSize));
    gl_.TextureSubImage2D(t.name.id,0,0,0,static_cast<GLsizei>(d->width),static_cast<GLsizei>(d->height),
                          GL_RGBA,hdr?GL_HALF_FLOAT:GL_UNSIGNED_BYTE,d->rgba);
    gl_.PixelStorei(GL_UNPACK_ALIGNMENT,align);gl_.PixelStorei(GL_UNPACK_ROW_LENGTH,row);
    if(levels>1) gl_.GenerateTextureMipmap(t.name.id);
    const auto sampler=texture_sampler(*d);
    const auto min=levels>1?(sampler.filter==2?GL_LINEAR_MIPMAP_LINEAR:sampler.filter==1?GL_LINEAR_MIPMAP_NEAREST:GL_NEAREST_MIPMAP_NEAREST):
                            (sampler.filter?GL_LINEAR:GL_NEAREST);
    gl_.TextureParameteri(t.name.id,GL_TEXTURE_MIN_FILTER,min);
    gl_.TextureParameteri(t.name.id,GL_TEXTURE_MAG_FILTER,sampler.filter?GL_LINEAR:GL_NEAREST);
    const auto wrap=[](uint32_t mode){return mode==2?GL_MIRRORED_REPEAT:mode==1?GL_REPEAT:GL_CLAMP_TO_EDGE;};
    gl_.TextureParameteri(t.name.id,GL_TEXTURE_WRAP_S,wrap(sampler.addressU));
    gl_.TextureParameteri(t.name.id,GL_TEXTURE_WRAP_T,wrap(sampler.addressV));
    if(sampler.anisotropy>1&&sampler.filter){
        bool supported=info_.gl_major>4||(info_.gl_major==4&&info_.gl_minor>=6);
        GLint count{};gl_.GetIntegerv(GL_NUM_EXTENSIONS,&count);
        for(GLint i=0;i<count&&!supported;++i){const auto* e=reinterpret_cast<const char*>(gl_.GetStringi(GL_EXTENSIONS,i));supported=e&&(std::strcmp(e,"GL_EXT_texture_filter_anisotropic")==0||std::strcmp(e,"GL_ARB_texture_filter_anisotropic")==0);}
        if(supported){GLfloat max{};gl_.GetFloatv(0x84FF,&max);gl_.TextureParameterf(t.name.id,0x84FE,std::clamp(float(sampler.anisotropy),1.f,std::max(1.f,max)));}
    }
    label(t.name,"Stratum texture");
    if(!check("Upload Texture2D")) return STRATUM_FAILED;
    *out=textures_.insert(std::move(t));
    return STRATUM_OK;
}
StratumResult Device::program(const char* vs,const char* fs,StratumRenderHandle* out) {
    if(active_) return STRATUM_WRONG_STATE;
    if(!out || !vs || !fs) return STRATUM_INVALID;
    auto p=scene_program(vs,fs);
    if(!check("Allocate GLSL program")) return STRATUM_FAILED;
    *out=programs_.insert(std::move(p));
    return STRATUM_OK;
}
StratumResult Device::mx_program(const StratumMxProgramDesc* d,StratumRenderHandle* out) {
    if(active_)return STRATUM_WRONG_STATE;
    if(!d||d->size!=sizeof(*d)||!out||!d->vertex||!d->fragment||d->texture_count>STRATUM_MX_TEXTURE_LIMIT||(d->texture_count&&!d->sampler_names))return STRATUM_INVALID;
    const std::string vertex(d->vertex),fragment(d->fragment);
    if(vertex.empty()||fragment.empty()||vertex.size()+fragment.size()>400000)return STRATUM_INVALID;
    std::vector<std::string> names;
    for(uint32_t i=0;i<d->texture_count;++i){
        if(!d->sampler_names[i])return STRATUM_INVALID;
        std::string name(d->sampler_names[i]);
        if(name.empty()||name.size()>128||!std::ranges::all_of(name,[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_';})||std::ranges::find(names,name)!=names.end())return STRATUM_INVALID;
        names.push_back(std::move(name));
    }
    constexpr std::array shadowNames{"uShadowDepth","uShadowDepth2","uShadowDepth3"};
    const uint32_t shadowSlots=fragment.find("stratumSunVisibility(")!=std::string::npos?3:0;
    GLint units{};gl_.GetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS,&units);
    if(d->texture_count+shadowSlots>static_cast<uint32_t>(std::max(0,units)))return STRATUM_INVALID;
    Program p{link("MaterialX.vert","MaterialX.frag",&fragment,&vertex)};
    const auto id=p.name.id;
    constexpr std::array attribs{"i_position","i_normal","i_texcoord_0","i_color_0","i_tangent","i_bitangent"};
    constexpr std::array<GLenum,6> types{GL_FLOAT_VEC3,GL_FLOAT_VEC3,GL_FLOAT_VEC2,GL_FLOAT_VEC4,GL_FLOAT_VEC3,GL_FLOAT_VEC3};
    GLint count{};gl_.GetProgramiv(id,GL_ACTIVE_ATTRIBUTES,&count);
    for(GLuint i=0;i<static_cast<GLuint>(count);++i){
        char name[256]{};GLsizei length{};GLint size{};GLenum type{};gl_.GetActiveAttrib(id,i,sizeof(name),&length,&size,&type,name);
        const auto it=std::ranges::find(attribs,std::string_view(name,static_cast<size_t>(length)));
        if(it==attribs.end()||size!=1||type!=types[static_cast<size_t>(it-attribs.begin())]||gl_.GetAttribLocation(id,name)!=it-attribs.begin())throw std::invalid_argument("Unsupported MaterialX vertex input");
    }
    // Validate actual active sampler interfaces; no arbitrary sampler types or unbound resources.
    gl_.GetProgramiv(id,GL_ACTIVE_UNIFORMS,&count);
    for(GLuint i=0;i<static_cast<GLuint>(count);++i){
        char name[256]{};GLsizei length{};GLint size{};GLenum type{};gl_.GetActiveUniform(id,i,sizeof(name),&length,&size,&type,name);
        const std::string_view key(name,static_cast<size_t>(length));
        if(key.starts_with("u_")){
            constexpr std::array known{"u_worldMatrix","u_viewProjectionMatrix","u_worldInverseTransposeMatrix","u_viewPosition","u_numActiveLightSources","u_lightData[0].type","u_lightData[0].direction","u_lightData[0].color","u_lightData[0].intensity","u_envMatrix","u_envRadiance","u_envIrradiance","u_envRadianceMips","u_envRadianceSamples","u_envLightIntensity","u_refractionTwoSided","u_alphaThreshold"};
            if(std::ranges::find(known,key)==known.end())throw std::invalid_argument("Unsupported MaterialX private runtime uniform");
        }
        switch(type){
        case GL_FLOAT:case GL_FLOAT_VEC2:case GL_FLOAT_VEC3:case GL_FLOAT_VEC4:case GL_INT:case GL_BOOL:case GL_FLOAT_MAT3:case GL_FLOAT_MAT4:break;
        case GL_SAMPLER_2D:{
            const bool shadow=shadowSlots&&std::ranges::find(shadowNames,key)!=shadowNames.end();
            if((!shadow&&std::ranges::find(names,key)==names.end())||size!=1)throw std::invalid_argument("Unbound MaterialX texture sampler");
            break;
        }
        default:throw std::invalid_argument("Unsupported MaterialX uniform type");
        }
    }
    const auto loc=[&](const char* key){return gl_.GetUniformLocation(id,key);};
    p.vp=loc("u_viewProjectionMatrix");p.model=loc("u_worldMatrix");p.normal=loc("u_worldInverseTransposeMatrix");p.eye=loc("u_viewPosition");
    p.mx_light_count=loc("u_numActiveLightSources");p.mx_light_type=loc("u_lightData[0].type");p.mx_light_direction=loc("u_lightData[0].direction");p.mx_light_color=loc("u_lightData[0].color");p.mx_light_intensity=loc("u_lightData[0].intensity");
    if(p.vp<0||p.model<0)throw std::invalid_argument("MaterialX world/camera contract missing");
    for(uint32_t i=0;i<d->texture_count;++i){const auto at=loc(names[i].c_str());if(at>=0)gl_.ProgramUniform1i(id,at,static_cast<GLint>(i));}
    if(shadowSlots){
        p.cascade_count=loc("uCascadeCount");p.cascade_vp=loc("uCascadeVP[0]");
        p.cascade_params=loc("uCascadeParams[0]");p.shadow_forward=loc("uShadowForward");
        for(uint32_t i=0;i<shadowSlots;++i)
            gl_.ProgramUniform1i(id,loc(shadowNames[i]),static_cast<GLint>(d->texture_count+i));
    }
    // MaterialX FIS environment uniforms, shared with the Vulkan reflection path.
    p.mx_env_matrix=loc("u_envMatrix");p.mx_env_mips=loc("u_envRadianceMips");
    p.mx_env_samples=loc("u_envRadianceSamples");p.mx_env_intensity=loc("u_envLightIntensity");
    p.mx_cutoff=loc("u_alphaThreshold");
    gl_.ProgramUniform1i(id,loc("u_refractionTwoSided"),0);
    p.materialx=true;p.mx_texture_count=d->texture_count;
    if(!check("Link MaterialX ShaderGen program"))return STRATUM_FAILED;
    *out=programs_.insert(std::move(p));return STRATUM_OK;
}
std::optional<Target> Device::make_target(uint32_t w,uint32_t h) {
    Target t{Name(gl_,GL_FRAMEBUFFER),Name(gl_,GL_TEXTURE),Name(gl_,GL_RENDERBUFFER),
             Name(gl_,GL_FRAMEBUFFER),Name(gl_,GL_TEXTURE),w,h};
    gl_.CreateFramebuffers(1,&t.frame.id);gl_.CreateTextures(GL_TEXTURE_2D,1,&t.hdr.id);
    gl_.CreateFramebuffers(1,&t.ldr_frame.id);gl_.CreateTextures(GL_TEXTURE_2D,1,&t.color.id);
    gl_.CreateRenderbuffers(1,&t.depth.id);
    if(!t.frame.id||!t.hdr.id||!t.ldr_frame.id||!t.color.id||!t.depth.id) return std::nullopt;
    gl_.TextureStorage2D(t.hdr.id,1,GL_RGBA16F,static_cast<GLsizei>(w),static_cast<GLsizei>(h));
    gl_.TextureParameteri(t.hdr.id,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    gl_.TextureParameteri(t.hdr.id,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    gl_.TextureParameteri(t.hdr.id,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    gl_.TextureParameteri(t.hdr.id,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    gl_.TextureStorage2D(t.color.id,1,GL_SRGB8_ALPHA8,static_cast<GLsizei>(w),static_cast<GLsizei>(h));
    gl_.TextureParameteri(t.color.id,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    gl_.TextureParameteri(t.color.id,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    gl_.TextureParameteri(t.color.id,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    gl_.TextureParameteri(t.color.id,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    gl_.NamedRenderbufferStorage(t.depth.id,GL_DEPTH24_STENCIL8,static_cast<GLsizei>(w),static_cast<GLsizei>(h));
    gl_.NamedFramebufferTexture(t.frame.id,GL_COLOR_ATTACHMENT0,t.hdr.id,0);
    gl_.NamedFramebufferTexture(t.ldr_frame.id,GL_COLOR_ATTACHMENT0,t.color.id,0);
    gl_.NamedFramebufferRenderbuffer(t.frame.id,GL_DEPTH_STENCIL_ATTACHMENT,GL_RENDERBUFFER,t.depth.id);
    label(t.frame,"Stratum linear HDR target");label(t.hdr,"Stratum RGBA16F scene color");
    label(t.ldr_frame,"Stratum LDR resolve target");label(t.color,"Stratum offscreen sRGB");
    label(t.depth,"Stratum offscreen depth stencil");
    const bool complete=gl_.CheckNamedFramebufferStatus(t.frame.id,GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE &&
        gl_.CheckNamedFramebufferStatus(t.ldr_frame.id,GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    if(!check("Build offscreen FBO")||!complete) return std::nullopt;
    return t;
}
uint32_t Device::choose_samples(const Target& t,uint32_t aa) const noexcept {
    // 16 B/pixel base (HDR, depth/stencil, LDR) + 12 B per multisample.
    for(uint32_t n:{4u,2u}) if(aa>=n && (n==4?samples4_:samples2_) &&
        ValidExtent(t.width,t.height,info_.max_texture,16+12*n))return n;
    return 1;
}
std::optional<MultisampleTarget> Device::make_multisample(uint32_t w,uint32_t h,uint32_t n) {
    MultisampleTarget t{Name(gl_,GL_FRAMEBUFFER),Name(gl_,GL_RENDERBUFFER),Name(gl_,GL_RENDERBUFFER),n};
    gl_.CreateFramebuffers(1,&t.frame.id);gl_.CreateRenderbuffers(1,&t.color.id);gl_.CreateRenderbuffers(1,&t.depth.id);
    if(!t.frame.id||!t.color.id||!t.depth.id)return std::nullopt;
    gl_.NamedRenderbufferStorageMultisample(t.color.id,n,GL_RGBA16F,w,h);
    gl_.NamedRenderbufferStorageMultisample(t.depth.id,n,GL_DEPTH24_STENCIL8,w,h);
    gl_.NamedFramebufferRenderbuffer(t.frame.id,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,t.color.id);
    gl_.NamedFramebufferRenderbuffer(t.frame.id,GL_DEPTH_STENCIL_ATTACHMENT,GL_RENDERBUFFER,t.depth.id);
    const bool complete=gl_.CheckNamedFramebufferStatus(t.frame.id,GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    if(!check("Build multisample FBO")||!complete)return std::nullopt;
    return t;
}
StratumResult Device::target(uint32_t w,uint32_t h,StratumRenderHandle* out) {
    if(active_) return STRATUM_WRONG_STATE;
    if(!out || !ValidExtent(w,h,info_.max_texture,16)) return STRATUM_INVALID;
    auto candidate=make_target(w,h);
    if(!candidate) return STRATUM_FAILED;
    *out=targets_.insert(std::move(*candidate));
    return STRATUM_OK;
}
StratumResult Device::resize(StratumRenderHandle h,uint32_t width,uint32_t height) {
    if(active_) return STRATUM_WRONG_STATE;
    auto* t=targets_.get(h);
    if(!t) return STRATUM_NOT_FOUND;
    if(!ValidExtent(width,height,info_.max_texture,16)) return STRATUM_INVALID;
    if(t->width==width && t->height==height) return STRATUM_OK;
    auto candidate=make_target(width,height);
    if(!candidate) return STRATUM_FAILED;
    *t=std::move(*candidate);
    return STRATUM_OK;
}
StratumResult Device::destroy(StratumRenderHandle h) {
    if(active_) return STRATUM_WRONG_STATE;
    switch(Kind(h)){
    case STRATUM_VERTEX_BUFFER:
    case STRATUM_INDEX_BUFFER: {
        const bool index=Kind(h)==STRATUM_INDEX_BUFFER;
        auto* b=index?indices_.get(h):vertices_.get(h);
        if(!b) break;
        if(b->references) return STRATUM_BUSY;
        (void)(index?indices_.erase(h):vertices_.erase(h));
        return STRATUM_OK;
    }
    case STRATUM_MESH:
        if(auto* m=meshes_.get(h)){
            --vertices_.get(m->vertices)->references;
            if(m->indices) --indices_.get(m->indices)->references;
            meshes_.erase(h);
            return STRATUM_OK;
        }
        break;
    case STRATUM_TEXTURE: if(textures_.erase(h)) return STRATUM_OK; break;
    case STRATUM_PROGRAM: if(programs_.erase(h)) return STRATUM_OK; break;
    case STRATUM_TARGET: if(targets_.erase(h)) return STRATUM_OK; break;
    }
    return STRATUM_NOT_FOUND;
}
}
