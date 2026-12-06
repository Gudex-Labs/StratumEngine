#pragma once
#include "dispatch.hpp"
#include "validation.hpp"
#include <stratum/materialx_graphics.h>
#include <stratum/editor_grid.h>
#include <stratum/render_pipeline.h>
#include <stratum/editor_lighting.h>
#include <stratum/math/math.hpp>

#include <array>
#include <atomic>
#include <filesystem>
#include <thread>
#include <vector>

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
struct Mesh { Name vao; StratumRenderHandle vertices{},indices{}; GLenum primitive{}; GLsizei count{}; bool color{},materialx{}; };
struct Texture { Name name; uint64_t bytes{}; };
struct MultisampleTarget { Name frame,color,depth; uint32_t samples{}; };
struct Target {
    Name frame,hdr,depth,ldr_frame,color; uint32_t width{},height{}; Name ui_view;
    MultisampleTarget msaa;
};
struct Program {
    Name name;
    GLint vp{},model{},normal{},colored{},texture{},textured{},lit{},tint{},eye{},light{},specular{},shininess{};
    bool world_mapping{}, materialx{};
    uint32_t mx_texture_count{};
    GLint mx_light_count{-1},mx_light_type{-1},mx_light_direction{-1},mx_light_color{-1},mx_light_intensity{-1};
    GLint mx_env_matrix{-1},mx_env_mips{-1},mx_env_samples{-1},mx_env_intensity{-1};
    GLint mx_cutoff{-1};
    GLint preview{-1},shadow{-1},light_vp{-1},cascade_count{-1},cascade_vp{-1},cascade_params{-1},shadow_forward{-1};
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
    StratumResult mx_mesh(const StratumMxMeshDesc*,StratumRenderHandle*);
    StratumResult mx_program(const StratumMxProgramDesc*,StratumRenderHandle*);
    StratumResult mx_draw(const StratumMxDraw*);
    StratumResult mx_prepare_shadow(const StratumMxDraw*,uint32_t);
    StratumResult target(uint32_t,uint32_t,StratumRenderHandle*);
    StratumResult resize(StratumRenderHandle,uint32_t,uint32_t);
    StratumResult destroy(StratumRenderHandle);
    StratumResult begin(const StratumRenderFrame*);
    StratumResult draw(const StratumDraw*);
    StratumResult end(uint32_t,uint32_t);
    StratumResult editor_grid(const StratumEditorGridDesc*);
    StratumResult read(StratumRenderHandle,uint8_t*,uint64_t);
    StratumResult info(StratumGpuInfo*);
    StratumResult stats(StratumRenderStats*);
    StratumResult gpu_time(StratumGpuTime*);
    StratumResult viewport_texture(StratumRenderHandle,uint32_t*);
    StratumResult pipeline_configure(const StratumPipelineOptions*);
    StratumResult pipeline_info(StratumPipelineInfo*);
    StratumResult lighting_configure(const StratumEditorLightingOptions*);
    StratumResult lighting_prepare(const StratumRenderFrame*,const float*,uint32_t,const StratumDraw*,uint32_t);
    StratumResult lighting_info(StratumEditorLightingInfo*);


private:
    static void APIENTRY debug(GLenum,GLenum,GLuint,GLenum,GLsizei,const GLchar*,const void*) noexcept;
    bool check(const char*) noexcept;
    void label(const Name&,const char*) noexcept;
    Name compile(GLenum,const char*);
    Name compile_text(GLenum,const char*,const std::string&);
    Name link(const char*,const char*,const std::string* generated=nullptr,const std::string* generatedVertex=nullptr);
    Program scene_program(const char*,const char*);
    std::optional<Target> make_target(uint32_t,uint32_t);
    std::optional<MultisampleTarget> make_multisample(uint32_t,uint32_t,uint32_t);
    uint32_t choose_samples(const Target&,uint32_t) const noexcept;
    void reset_state() noexcept;
    void finish_query() noexcept;
    void start_query(uint64_t tag) noexcept;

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
    Name present_,resolve_,empty_vao_,grid_;
    GLint resolve_exposure_{},resolve_fxaa_{},resolve_preview_{};
    Name shadow_program_,sky_program_;
    std::array<Name,3> shadow_frames_,shadow_depths_;
    GLint shadow_vp_{},shadow_model_{},sky_vp_{},sky_light_{};
    uint32_t shadow_size_{};
    uint64_t prepared_tag_{};
    bool prepared_{};
    std::array<float,16> sky_inverse_vp_{};
    std::array<float,48> light_vps_{};
    std::array<float,12> cascade_params_{};
    std::array<float,3> shadow_forward_{};
    std::vector<StratumMxDraw> masked_casters_;
    StratumResult mx_submit(const StratumMxDraw&,const StratumRenderFrame&,bool shadow);
    uint32_t cascade_count_{};
    StratumEditorLightingOptions lighting_{sizeof(StratumEditorLightingOptions),0,0,0};
    StratumEditorLightingInfo lighting_info_{sizeof(StratumEditorLightingInfo),0,0,0,0};
    bool samples2_{},samples4_{};
    StratumPipelineOptions pipeline_{sizeof(StratumPipelineOptions),STRATUM_AA_OFF,0};
    StratumPipelineInfo last_pipeline_{sizeof(StratumPipelineInfo),STRATUM_AA_OFF,STRATUM_AA_OFF,1,0};
    std::array<GLint,5> grid_uniforms_{};
    StratumRenderFrame frame_{};
    Target* active_{};
    uint32_t display_width_{},display_height_{};
    std::array<Timing,64> timing_;
    Timing* active_query_{};
};
}
