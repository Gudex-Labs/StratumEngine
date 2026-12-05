#include "device.hpp"
#include <stratum/scene_shader.hpp>
#include <stratum/core/module_sdk.hpp>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <string>

namespace stratum::render {
namespace {
namespace fs=std::filesystem;
fs::path asset_root() {
    std::wstring text(32768,L'\0');
    const auto length=GetModuleFileNameW(nullptr,text.data(),static_cast<DWORD>(text.size()));
    if(!length || length>=text.size()) throw std::runtime_error("Cannot determine executable asset root");
    text.resize(length);
    return fs::canonical(fs::path(text).parent_path()/L"assets"/L"renderer");
}
std::string source(const fs::path& root,std::string_view name,std::string_view ext) {
    if(name.size()<=ext.size() || name.size()>=96 || !name.ends_with(ext) ||
       name.find("..")!=name.npos || !std::ranges::all_of(name,[](char c){
           return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.';
       })) throw std::invalid_argument("Expected shader filename within assets/renderer");
    const auto path=root/std::string(name);
    const auto attrs=GetFileAttributesW(path.c_str());
    if(attrs==INVALID_FILE_ATTRIBUTES || (attrs&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))
        throw std::runtime_error("Missing or nonregular shader assets/renderer/"+std::string(name));
    const auto n=fs::file_size(path);
    if(!n || n>1024*1024) throw std::runtime_error("Invalid shader length: "+std::string(name));
    std::ifstream file(path,std::ios::binary);
    std::string text(static_cast<size_t>(n),'\0');
    if(!file.read(text.data(),static_cast<std::streamsize>(n)))
        throw std::runtime_error("Cannot read shader: "+std::string(name));
    return text;
}
template<size_t N> void gpu_string(Dispatch& gl,GLenum id,char (&dest)[N]) {
    const auto* ptr=reinterpret_cast<const char*>(gl.GetString(id));
    if(!ptr||!*ptr) throw std::runtime_error("Missing OpenGL driver string");
    strncpy_s(dest,N,ptr,_TRUNCATE);
}
}

void Name::reset() noexcept {
    if(!id) return;
    switch(type){
    case GL_BUFFER: gl->DeleteBuffers(1,&id); break;
    case GL_VERTEX_ARRAY: gl->DeleteVertexArrays(1,&id); break;
    case GL_TEXTURE: gl->DeleteTextures(1,&id); break;
    case GL_FRAMEBUFFER: gl->DeleteFramebuffers(1,&id); break;
    case GL_RENDERBUFFER: gl->DeleteRenderbuffers(1,&id); break;
    case GL_SHADER: gl->DeleteShader(id); break;
    case GL_PROGRAM: gl->DeleteProgram(id); break;
    case GL_QUERY: gl->DeleteQueries(1,&id); break;
    default: std::terminate();
    }
    id=0;
}
void APIENTRY Device::debug(GLenum,GLenum type,GLuint id,GLenum severity,GLsizei length,
                           const GLchar* message,const void* user) noexcept {
    auto& self=*static_cast<Device*>(const_cast<void*>(user));
    if(severity==GL_DEBUG_SEVERITY_HIGH) ++self.high_;
    if(severity==GL_DEBUG_SEVERITY_MEDIUM) {
        ++self.medium_;
        if(type==GL_DEBUG_TYPE_PERFORMANCE) ++self.medium_performance_;
    }
    if(severity==GL_DEBUG_SEVERITY_NOTIFICATION || self.messages_.fetch_add(1)>=64) return;
    char line[768]{};
    std::snprintf(line,sizeof(line),"GL debug id=%u type=0x%x severity=0x%x: %.*s",id,type,severity,
                  std::clamp(static_cast<int>(length),0,600),message);
    sdk::log(self.host_,severity==GL_DEBUG_SEVERITY_HIGH?STRATUM_ERROR:STRATUM_WARN,line);
}
bool Device::check(const char* context) noexcept {
    GLenum error=gl_.GetError();
    if(error==GL_NO_ERROR) return true;
    for(int i=0;error!=GL_NO_ERROR&&i<16;++i,error=gl_.GetError()){
        ++stats_.gl_errors;
        char msg[200]{};
        std::snprintf(msg,sizeof(msg),"%s: glGetError=0x%x",context,error);
        sdk::log(host_,STRATUM_ERROR,msg);
    }
    return false;
}
void Device::label(const Name& n,const char* text) noexcept {
    if(n.id) gl_.ObjectLabel(n.type,n.id,-1,text);
}

void Device::initialize(const StratumGlWindowFunctions& api,void* window,std::string_view fault) {
    const auto entry=api.proc(window,"glGetIntegerv");
    if(!entry) throw std::runtime_error("Missing OpenGL entry point glGetIntegerv");
    PFNGLGETINTEGERVPROC get{};
    static_assert(sizeof(get)==sizeof(entry));
    std::memcpy(&get,&entry,sizeof(get));
    GLint major{},minor{},profile{},flags{};
    get(GL_MAJOR_VERSION,&major);get(GL_MINOR_VERSION,&minor);
    get(GL_CONTEXT_PROFILE_MASK,&profile);get(GL_CONTEXT_FLAGS,&flags);
    if(fault=="version") throw std::runtime_error("Injected unsupported version: OpenGL 4.5 Core required");
    if(major<4||(major==4&&minor<5)||!(profile&GL_CONTEXT_CORE_PROFILE_BIT))
        throw std::runtime_error("OpenGL 4.5 Core required, actual "+std::to_string(major)+"."+
                                 std::to_string(minor)+" profile="+std::to_string(profile));
    if(const auto missing=gl_.load(api,window,fault=="dispatch"))
        throw std::runtime_error(std::string("Missing OpenGL entry point ")+missing);
    const auto limit=[&](GLenum key)->uint32_t {
        GLint n{};gl_.GetIntegerv(key,&n);return static_cast<uint32_t>(std::max(0,n));
    };
    info_.size=sizeof(info_);
    info_.gl_major=static_cast<uint32_t>(major);info_.gl_minor=static_cast<uint32_t>(minor);
    info_.profile_mask=static_cast<uint32_t>(profile);info_.flags=static_cast<uint32_t>(flags);
    info_.max_texture=limit(GL_MAX_TEXTURE_SIZE);info_.max_attributes=limit(GL_MAX_VERTEX_ATTRIBS);
    info_.max_samples=limit(GL_MAX_SAMPLES);info_.max_ubo_bindings=limit(GL_MAX_UNIFORM_BUFFER_BINDINGS);
    info_.max_ubo_size=limit(GL_MAX_UNIFORM_BLOCK_SIZE);
    GLint encoding{};
    gl_.GetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_BACK_LEFT,
                                             GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING,&encoding);
    info_.default_srgb=encoding==GL_SRGB?1u:0u;
    gpu_string(gl_,GL_VENDOR,info_.vendor);gpu_string(gl_,GL_RENDERER,info_.renderer);
    gpu_string(gl_,GL_VERSION,info_.version);gpu_string(gl_,GL_SHADING_LANGUAGE_VERSION,info_.glsl);
    if(info_.max_texture<2048 || info_.max_attributes<4 || (encoding!=GL_SRGB&&encoding!=GL_LINEAR) ||
       !check("Query OpenGL capabilities")) throw std::runtime_error("Insufficient OpenGL capabilities");
    const auto line=std::string(info_.vendor)+" | "+info_.renderer+" | GL "+info_.version+" | GLSL "+info_.glsl+
        " | profile="+std::to_string(profile)+" flags="+std::to_string(flags)+
        " default="+(info_.default_srgb?"sRGB":"linear");
    sdk::log(host_,STRATUM_INFO,line.c_str());
    char caps[160]{};
    std::snprintf(caps,sizeof(caps),"GL limits texture=%u attribs=%u samples=%u UBO bindings=%u bytes=%u",
        info_.max_texture,info_.max_attributes,info_.max_samples,info_.max_ubo_bindings,info_.max_ubo_size);
    sdk::log(host_,STRATUM_INFO,caps);

    gl_.Enable(GL_DEBUG_OUTPUT);gl_.Enable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    gl_.DebugMessageCallback(debug,this);
    callback_=true;
    assets_=asset_root();
    material_=scene_program("scene.vert","scene.frag");
    present_=link("present.vert","present.frag");
    const auto sampler=gl_.GetUniformLocation(present_.id,"uImage");
    const auto encode=gl_.GetUniformLocation(present_.id,"uEncode");
    if(sampler<0||encode<0) throw std::runtime_error("Presentation shader uniform interface");
    gl_.ProgramUniform1i(present_.id,sampler,0);
    gl_.ProgramUniform1i(present_.id,encode,info_.default_srgb?0:1);
    resolve_=link("present.vert","resolve.frag");
    const auto resolve_sampler=gl_.GetUniformLocation(resolve_.id,"uImage");
    resolve_exposure_=gl_.GetUniformLocation(resolve_.id,"uExposure");
    resolve_fxaa_=gl_.GetUniformLocation(resolve_.id,"uFxaa");
    if(resolve_sampler<0||resolve_exposure_<0||resolve_fxaa_<0)throw std::runtime_error("HDR resolve shader uniform interface");
    gl_.ProgramUniform1i(resolve_.id,resolve_sampler,0);
    resolve_preview_=gl_.GetUniformLocation(resolve_.id,"uPreview");
    if(resolve_preview_<0)throw std::runtime_error("Lighting resolve interface");
    const auto supported=[&](GLenum format,GLint samples){
        GLint count{};gl_.GetInternalformativ(GL_RENDERBUFFER,format,GL_NUM_SAMPLE_COUNTS,1,&count);
        if(count<=0||count>64)return false;
        std::array<GLint,64> values{};gl_.GetInternalformativ(GL_RENDERBUFFER,format,GL_SAMPLES,count,values.data());
        return std::find(values.begin(),values.begin()+count,samples)!=values.begin()+count;
    };
    samples2_=info_.max_samples>=2&&supported(GL_RGBA16F,2)&&supported(GL_DEPTH24_STENCIL8,2);
    samples4_=info_.max_samples>=4&&supported(GL_RGBA16F,4)&&supported(GL_DEPTH24_STENCIL8,4);
    empty_vao_=Name(gl_,GL_VERTEX_ARRAY);
    gl_.CreateVertexArrays(1,&empty_vao_.id);
    label(empty_vao_,"Stratum fullscreen triangle");
    for(auto& slot:timing_){
        slot.query=Name(gl_,GL_QUERY);
        gl_.CreateQueries(GL_TIME_ELAPSED,1,&slot.query.id);
        if(!slot.query.id) throw std::runtime_error("Cannot allocate GPU timer query");
        label(slot.query,"Stratum frame timer");
    }
    if(!empty_vao_.id || !check("Create renderer defaults")) throw std::runtime_error("Renderer resources");
    if(fault=="init") throw std::runtime_error("Injected Renderer Initialize failure after GL allocations");
    stats_.size=sizeof(stats_);
    ready_=true;
}
void Device::shutdown() noexcept {
    if(!callback_) {gl_={};return;}
    finish_query();
    reset_state();
    active_=nullptr;
    meshes_.clear();vertices_.clear();indices_.clear();targets_.clear();textures_.clear();programs_.clear();
    graph_cache_={};graph_scene_source_.clear();
    material_.name.reset();present_.reset();resolve_.reset();grid_.reset();empty_vao_.reset();
    for(auto& f:shadow_frames_)f.reset();for(auto& t:shadow_depths_)t.reset();
    shadow_program_.reset();sky_program_.reset();shadow_size_=cascade_count_=0;prepared_=false;
    for(auto& slot:timing_) slot.query.reset();
    check("Renderer teardown");
    gl_.DebugMessageCallback(nullptr,nullptr);
    gl_.Disable(GL_DEBUG_OUTPUT_SYNCHRONOUS);gl_.Disable(GL_DEBUG_OUTPUT);
    const auto live=meshes_.count()+vertices_.count()+indices_.count()+targets_.count()+textures_.count()+
        programs_.count()+(material_.name.id!=0)+(present_.id!=0)+(resolve_.id!=0)+(grid_.id!=0)+(empty_vao_.id!=0)+
        static_cast<uint32_t>(std::ranges::count_if(timing_,[](const auto& slot){return slot.query.id!=0;}));
    char line[180]{};
    std::snprintf(line,sizeof(line),"Renderer teardown live=%u callback=unregistered errors=%llu high=%llu medium=%llu medium_performance=%llu",live,
        static_cast<unsigned long long>(stats_.gl_errors),static_cast<unsigned long long>(high_.load()),
        static_cast<unsigned long long>(medium_.load()),static_cast<unsigned long long>(medium_performance_.load()));
    sdk::log(host_,STRATUM_INFO,line);
    ready_=callback_=false;
    gl_={};
}

Name Device::compile(GLenum stage,const char* path) {
    const bool vertex=stage==GL_VERTEX_SHADER;
    return compile_text(stage,path,source(assets_,path,vertex?".vert":".frag"));
}
Name Device::compile_text(GLenum stage,const char* path,const std::string& text) {
    const bool vertex=stage==GL_VERTEX_SHADER;
    Name shader(gl_,GL_SHADER);
    shader.id=gl_.CreateShader(stage);
    if(!shader.id) throw std::runtime_error("glCreateShader returned 0");
    label(shader,path);
    const char* input=text.data();
    const auto length=static_cast<GLint>(text.size());
    gl_.ShaderSource(shader.id,1,&input,&length);gl_.CompileShader(shader.id);
    GLint status{},length_log{};
    gl_.GetShaderiv(shader.id,GL_COMPILE_STATUS,&status);gl_.GetShaderiv(shader.id,GL_INFO_LOG_LENGTH,&length_log);
    std::string log(static_cast<size_t>(std::max(length_log,1)),'\0');
    GLsizei copied{};
    if(length_log>1) gl_.GetShaderInfoLog(shader.id,length_log,&copied,log.data());
    log.resize(static_cast<size_t>(copied));
    const auto name=std::string(vertex?"vertex ":"fragment ")+path;
    if(!status) throw std::runtime_error("GLSL compile "+name+": "+log);
    if(!log.empty()) sdk::log(host_,STRATUM_WARN,("GLSL "+name+": "+log).c_str());
    return shader;
}
Name Device::link(const char* vs,const char* fs_path,const std::string* generated) {
    auto vertex=compile(GL_VERTEX_SHADER,vs);
    auto fragment=generated?compile_text(GL_FRAGMENT_SHADER,fs_path,*generated):compile(GL_FRAGMENT_SHADER,fs_path);
    Name p(gl_,GL_PROGRAM);
    p.id=gl_.CreateProgram();
    if(!p.id) throw std::runtime_error("glCreateProgram returned 0");
    gl_.AttachShader(p.id,vertex.id);gl_.AttachShader(p.id,fragment.id);gl_.LinkProgram(p.id);
    GLint status{},length_log{};
    gl_.GetProgramiv(p.id,GL_LINK_STATUS,&status);gl_.GetProgramiv(p.id,GL_INFO_LOG_LENGTH,&length_log);
    std::string log(static_cast<size_t>(std::max(length_log,1)),'\0');
    GLsizei copied{};
    if(length_log>1) gl_.GetProgramInfoLog(p.id,length_log,&copied,log.data());
    log.resize(static_cast<size_t>(copied));
    gl_.DetachShader(p.id,vertex.id);gl_.DetachShader(p.id,fragment.id);
    const auto name=std::string(vs)+" + "+fs_path;
    if(!status) throw std::runtime_error("GLSL link "+name+": "+log);
    if(!log.empty()) sdk::log(host_,STRATUM_WARN,("GLSL link "+name+": "+log).c_str());
    label(p,vs);
    return p;
}
Program Device::scene_program(const char* vs,const char* fs_path,const std::string* generated,bool graph_mapping) {
    const bool worldMapped=generated?graph_mapping:std::string_view(vs)=="scene.vert"&&std::string_view(fs_path)=="preview_material.frag";
    Program p{link(vs,generated?fs_path:worldMapped?"scene.frag":fs_path,generated)};
    p.world_mapping=worldMapped;p.graph_program=generated!=nullptr;
    const bool pbr=generated&&generated->find("struct StratumPbr")!=std::string::npos;
    const auto mapping=gl_.GetUniformLocation(p.name.id,"uWorldMapping");
    if(mapping>=0)gl_.ProgramUniform1i(p.name.id,mapping,worldMapped?1:0);
    constexpr std::array attrs{"aPosition","aNormal","aUv","aColor"};
    for(GLint i=0;i<static_cast<GLint>(attrs.size());++i)
        {const auto location=gl_.GetAttribLocation(p.name.id,attrs[static_cast<size_t>(i)]);
        // Constant graphs may remove UV; PBR with a black base can remove vertex color.
        if(location!=i&&!(generated&&location==-1&&(i==2||(pbr&&i==3))))throw std::runtime_error("Scene shader vertex attribute interface");}
    const auto uniform=[&](const char* name){
        const auto location=gl_.GetUniformLocation(p.name.id,name);
        if(location<0) throw std::runtime_error(std::string("Scene shader missing uniform ")+name);
        return location;
    };
    p.vp=uniform("uViewProjection");p.model=uniform("uModel");p.normal=uniform("uNormal");
    p.colored=pbr?gl_.GetUniformLocation(p.name.id,"uHasColor"):uniform("uHasColor");p.texture=generated?gl_.GetUniformLocation(p.name.id,"uTexture"):uniform("uTexture");p.textured=generated?gl_.GetUniformLocation(p.name.id,"uTextured"):uniform("uTextured");
    p.lit=uniform("uLit");
    // PBR does not use legacy Phong uniforms. Constant-folded PBR variants
    // may also remove lighting and tint inputs. GL ignores uniform location -1.
    const auto lightingUniform=[&](const char* name){return pbr?gl_.GetUniformLocation(p.name.id,name):uniform(name);};
    p.tint=lightingUniform("uTint");p.eye=lightingUniform("uEye");p.light=lightingUniform("uLight");
    p.specular=lightingUniform("uSpecular");p.shininess=lightingUniform("uShininess");
    if(p.texture>=0)gl_.ProgramUniform1i(p.name.id,p.texture,0);
    // Optional extension for custom shaders retaining the original ABI.
    p.preview=gl_.GetUniformLocation(p.name.id,"uPreview");
    p.shadow=gl_.GetUniformLocation(p.name.id,"uShadowEnabled");
    p.light_vp=gl_.GetUniformLocation(p.name.id,"uLightVP");
    const auto depth=gl_.GetUniformLocation(p.name.id,"uShadowDepth");
    if(depth>=0)gl_.ProgramUniform1i(p.name.id,depth,1);
    p.cascade_count=gl_.GetUniformLocation(p.name.id,"uCascadeCount");
    p.cascade_vp=gl_.GetUniformLocation(p.name.id,"uCascadeVP[0]");
    p.cascade_params=gl_.GetUniformLocation(p.name.id,"uCascadeParams[0]");
    p.shadow_forward=gl_.GetUniformLocation(p.name.id,"uShadowForward");
    const auto depth2=gl_.GetUniformLocation(p.name.id,"uShadowDepth2"),depth3=gl_.GetUniformLocation(p.name.id,"uShadowDepth3");
    if(depth2>=0)gl_.ProgramUniform1i(p.name.id,depth2,2);
    if(depth3>=0)gl_.ProgramUniform1i(p.name.id,depth3,3);
    return p;
}
StratumResult Device::graph_batch(){
    if(active_)return STRATUM_WRONG_STATE;
    graph_cache_.begin();return STRATUM_OK;
}
StratumResult Device::graph_program(const char* bytes,uint32_t size,uint32_t mapping,StratumRenderHandle* out){
    if(active_||!graph_cache_.batch)return STRATUM_WRONG_STATE;
    if(!bytes||!size||size>STRATUM_GRAPH_PROGRAM_MAX_JSON||mapping>1||!out)return STRATUM_INVALID;
    *out=0;auto& cache=graph_cache_;const std::string_view graph(bytes,size);
    if(auto* hit=cache.exact(graph,mapping)){*out=cache.touch(*hit);return STRATUM_OK;}
    try{
        const auto ir=materials::shader::lower(materials::Json::parse(graph));
        if(graph_scene_source_.empty())graph_scene_source_=source(assets_,"scene.frag",".frag");
        auto fragment=materials::shader::scene_fragment(ir,graph_scene_source_);
        if(auto* hit=cache.semantic(fragment,mapping)){cache.remember(*hit,graph);*out=cache.touch(*hit);return STRATUM_OK;}
        auto* victim=cache.victim();
        if(cache.entries.size()>=cache.capacity&&!victim)return STRATUM_BUSY;
        // Prepare cache storage before creating a driver program. A failed
        // compile cannot evict the last valid entry or publish a handle.
        GraphProgramEntry entry{{std::string(graph)},std::move(fragment),mapping,0,cache.batch};
        if(!victim)cache.entries.reserve(cache.capacity);
        auto program=scene_program("scene.vert","generated_graph.frag",&entry.source,mapping!=0);
        program.graph_extra_textures=ir.bindings.empty()?0:static_cast<uint32_t>(ir.bindings.size()-1);
        if(!check("Allocate graph GLSL program")){++cache.failures;return STRATUM_FAILED;}
        entry.handle=programs_.insert(std::move(program));*out=entry.handle;
        if(victim){programs_.erase(victim->handle);*victim=std::move(entry);++cache.evictions;}
        else cache.entries.push_back(std::move(entry));
        ++cache.compiled;return STRATUM_OK;
    }catch(const std::exception& e){++cache.failures;sdk::log(host_,STRATUM_ERROR,e.what());return STRATUM_FAILED;}
}
StratumResult Device::graph_stats(StratumGraphProgramStats* out){
    if(!out||out->size!=sizeof(*out))return STRATUM_INVALID;
    const auto& c=graph_cache_;*out={sizeof(*out),static_cast<uint32_t>(c.entries.size()),c.compiled,c.hits,c.evictions,c.draws,c.failures};return STRATUM_OK;
}
}
