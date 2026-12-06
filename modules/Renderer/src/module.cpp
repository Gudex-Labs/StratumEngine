#include "graphics_backend.hpp"
#include <stratum/viewport_texture.h>
#include <stratum/core/module_sdk.hpp>

namespace {
using stratum::render::Device;
template<auto Method> using Call=stratum::render::GraphicsCall<Method>;
constexpr StratumRendererFunctions renderer{
    Call<&Device::buffer>::run,Call<&Device::update>::run,Call<&Device::mesh>::run,Call<&Device::texture>::run,
    Call<&Device::program>::run,Call<&Device::target>::run,Call<&Device::resize>::run,Call<&Device::destroy>::run,
    Call<&Device::begin>::run,Call<&Device::draw>::run,Call<&Device::end>::run,Call<&Device::read>::run,
    Call<&Device::info>::run,Call<&Device::stats>::run,Call<&Device::gpu_time>::run};

constexpr StratumMaterialXGraphicsFunctions materialx{Call<&Device::mx_mesh>::run,Call<&Device::mx_program>::run,Call<&Device::mx_draw>::run};
constexpr StratumMaterialXShadowFunctions maskedShadow{Call<&Device::mx_prepare_shadow>::run};
constexpr StratumViewportTextureFunctions viewport{Call<&Device::viewport_texture>::run};
constexpr StratumEditorGridFunctions grid{Call<&Device::editor_grid>::run};
constexpr StratumRenderPipelineFunctions pipeline{Call<&Device::pipeline_configure>::run,Call<&Device::pipeline_info>::run};
constexpr StratumEditorLightingFunctions lighting{Call<&Device::lighting_configure>::run,Call<&Device::lighting_prepare>::run,Call<&Device::lighting_info>::run};

std::string_view fault(char (&buf)[32]) noexcept {
    const auto count=GetEnvironmentVariableA("STRATUM_RENDER_QA_FAULT",buf,sizeof(buf));
    return count && count<sizeof(buf)?std::string_view(buf,count):std::string_view{};
}
StratumResult init(void* ptr) noexcept {
    auto& self=*static_cast<Device*>(ptr);
    const auto* host=self.host();
    return stratum::sdk::guard(host,[&]() -> StratumResult {
        StratumService s{};
        s.size=sizeof(s);
        if(host->query_service(host->context,STRATUM_GL_WINDOW_ID,1,&s)!=STRATUM_OK ||
           s.functions_size!=sizeof(StratumGlWindowFunctions))
            throw std::runtime_error("Platform OpenGL v1 unavailable");
        const auto& platform=*static_cast<const StratumGlWindowFunctions*>(s.functions);
#ifdef NDEBUG
        constexpr uint32_t debug=0;
#else
        constexpr uint32_t debug=1;
#endif
        const StratumGlWindowOptions opt{sizeof(opt),1,"Stratum Engine | Renderer 0.1.0",1280,720,debug};
        if(platform.acquire(s.context,&opt)!=STRATUM_OK || platform.make_current(s.context)!=STRATUM_OK)
            throw std::runtime_error("Platform could not make OpenGL 4.5 Core current");
        char mode[32]{};
        self.initialize(platform,s.context,fault(mode));
        const StratumService service{sizeof(service),1,&renderer,&self,sizeof(renderer)};
        StratumToken token{};
        const auto result=host->register_service(host->context,STRATUM_RENDERER_ID,&service,&token);
        if(result!=STRATUM_OK) return result;
        const StratumService ui{sizeof(ui),1,&viewport,&self,sizeof(viewport)};
        const auto uiResult=host->register_service(host->context,STRATUM_VIEWPORT_TEXTURE_ID,&ui,&token);
        if(uiResult!=STRATUM_OK)return uiResult;
        const StratumService gridService{sizeof(gridService),STRATUM_EDITOR_GRID_VERSION,&grid,&self,sizeof(grid)};
        const auto gr=host->register_service(host->context,STRATUM_EDITOR_GRID_ID,&gridService,&token);
        if(gr!=STRATUM_OK)return gr;
        const StratumService pipelineService{sizeof(pipelineService),STRATUM_RENDER_PIPELINE_VERSION,&pipeline,&self,sizeof(pipeline)};
        const auto pr=host->register_service(host->context,STRATUM_RENDER_PIPELINE_ID,&pipelineService,&token);
        if(pr!=STRATUM_OK)return pr;
        const StratumService lightingService{sizeof(lightingService),STRATUM_EDITOR_LIGHTING_VERSION,&lighting,&self,sizeof(lighting)};
        const auto lr=host->register_service(host->context,STRATUM_EDITOR_LIGHTING_ID,&lightingService,&token);
        if(lr!=STRATUM_OK)return lr;
        const StratumService mxService{sizeof(mxService),1,&materialx,&self,sizeof(materialx)};
        const auto mx=host->register_service(host->context,STRATUM_MATERIALX_GRAPHICS_ID,&mxService,&token);
        if(mx!=STRATUM_OK)return mx;
        const auto mxScene=host->register_service(host->context,STRATUM_MATERIALX_SCENE_ID,&mxService,&token);
        if(mxScene!=STRATUM_OK)return mxScene;
        const StratumService shadowService{sizeof(shadowService),1,&maskedShadow,&self,sizeof(maskedShadow)};
        const auto mask=host->register_service(host->context,STRATUM_MATERIALX_SHADOW_ID,&shadowService,&token);
        if(mask!=STRATUM_OK)return mask;
        const StratumService graphicsService{sizeof(graphicsService),STRATUM_GRAPHICS_VERSION,&stratum::render::graphics_functions,&self,sizeof(StratumGraphicsFunctions)};
        return host->register_service(host->context,STRATUM_GRAPHICS_ID,&graphicsService,&token);
    });
}
StratumResult start(void* ptr) noexcept {
    char mode[32]{};
    if(fault(mode)=="start"){
        stratum::sdk::log(static_cast<Device*>(ptr)->host(),STRATUM_ERROR,"Injected Renderer Start failure");
        return STRATUM_FAILED;
    }
    return STRATUM_OK;
}
void stop(void*) noexcept {}
void shutdown(void* ptr) noexcept {static_cast<Device*>(ptr)->shutdown();}
}

extern "C" STRATUM_EXPORT StratumResult STRATUM_CALL
StratumQueryModule(uint32_t abi,StratumModuleApi* out) noexcept {
    if(abi!=STRATUM_ABI_VERSION || !out || out->size!=sizeof(*out)) return STRATUM_INVALID;
    *out={sizeof(*out),STRATUM_ABI_VERSION,STRATUM_RENDERER_ID,"0.1.0",STRATUM_BUILD_CONFIG,
          stratum::sdk::create<Device>,init,start,nullptr,stop,shutdown,stratum::sdk::destroy<Device>};
    return STRATUM_OK;
}
