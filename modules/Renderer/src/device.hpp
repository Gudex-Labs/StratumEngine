#pragma once
#include "dispatch.hpp"
#include "validation.hpp"
#include <stratum/math/math.hpp>

#include <array>
#include <atomic>
#include <filesystem>
#include <thread>

namespace stratum::render {
struct Name {
    Dispatch* gl{};
    GLenum type{};
    GLuint id{};
    Name() noexcept=default;
    Name(Dispatch& owner,GLenum kind) noexcept:gl(&owner),type(kind){}
    ~Name(){reset();}
    Name(const Name&)=delete;
    Name& operator=(const Name&)=delete;
    Name(Name&& other) noexcept { *this=std::move(other); }
    Name& operator=(Name&& other) noexcept {
        if(this!=&other){reset();gl=other.gl;type=other.type;id=std::exchange(other.id,0);}
        return *this;
    }
    void reset() noexcept;
};
struct Buffer { Name name; uint64_t bytes{}; bool dynamic{}; uint32_t references{}; std::vector<uint32_t> indices; };
struct Mesh { Name vao; StratumRenderHandle vertices{},indices{}; GLenum primitive{}; GLsizei count{}; bool color{}; };
struct Texture { Name name; uint64_t bytes{}; };
struct Target { Name frame,color,depth; uint32_t width{},height{}; Name ui_view; };
struct Program {
    Name name;
    GLint vp{},model{},normal{},colored{},texture{},textured{},lit{},tint{},eye{},light{},specular{},shininess{};
};
struct Timing { Name query; uint64_t tag{}; bool pending{}; };

class Device {
public:
    explicit Device(const StratumHostApi* host):host_(host),thread_(std::this_thread::get_id()){}
    void initialize(const StratumGlWindowFunctions&,void*,std::string_view);
    void shutdown() noexcept;
    bool ready() const noexcept {return ready_ && thread_==std::this_thread::get_id();}
    const StratumHostApi* host() const noexcept {return host_;}
    StratumResult buffer(const StratumBufferDesc*,StratumRenderHandle*);
    StratumResult update(StratumRenderHandle,uint64_t,const void*,uint64_t);
    StratumResult mesh(const StratumMeshDesc*,StratumRenderHandle*);
    StratumResult texture(const StratumTextureDesc*,StratumRenderHandle*);
    StratumResult program(const char*,const char*,StratumRenderHandle*);
    StratumResult target(uint32_t,uint32_t,StratumRenderHandle*);
    StratumResult resize(StratumRenderHandle,uint32_t,uint32_t);
    StratumResult destroy(StratumRenderHandle);
    StratumResult begin(const StratumRenderFrame*);
    StratumResult draw(const StratumDraw*);
    StratumResult end(uint32_t,uint32_t);
    StratumResult read(StratumRenderHandle,uint8_t*,uint64_t);
    StratumResult info(StratumGpuInfo*);
    StratumResult stats(StratumRenderStats*);
    StratumResult gpu_time(StratumGpuTime*);
    StratumResult viewport_texture(StratumRenderHandle,uint32_t*);

private:
    static void APIENTRY debug(GLenum,GLenum,GLuint,GLenum,GLsizei,const GLchar*,const void*) noexcept;
    bool check(const char*) noexcept;
    void label(const Name&,const char*) noexcept;
    Name compile(GLenum,const char*);
    Name link(const char*,const char*);
    Program scene_program(const char*,const char*);
    std::optional<Target> make_target(uint32_t,uint32_t);
    void reset_state() noexcept;
    void finish_query() noexcept;

    const StratumHostApi* host_;
    const std::thread::id thread_;
    Dispatch gl_;
    bool ready_{},callback_{};
    std::filesystem::path assets_;
    StratumGpuInfo info_{};
    StratumRenderStats stats_{};
    std::atomic_uint64_t high_{},medium_{},medium_performance_{};
    std::atomic_uint32_t messages_{};
    Pool<Buffer,STRATUM_VERTEX_BUFFER> vertices_;
    Pool<Buffer,STRATUM_INDEX_BUFFER> indices_;
    Pool<Mesh,STRATUM_MESH> meshes_;
    Pool<Texture,STRATUM_TEXTURE> textures_;
    Pool<Program,STRATUM_PROGRAM> programs_;
    Pool<Target,STRATUM_TARGET> targets_;
    Program material_;
    Name present_,empty_vao_;
    StratumRenderFrame frame_{};
    Target* active_{};
    uint32_t display_width_{},display_height_{};
    std::array<Timing,64> timing_;
    Timing* active_query_{};
};
}
