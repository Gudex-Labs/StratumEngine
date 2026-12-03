#include "device.hpp"
#include <stratum/viewport_texture.h>
#include <stratum/core/module_sdk.hpp>

namespace {
using stratum::render::Device;
template<auto Method> struct Call;
template<class... Args,StratumResult(Device::*Method)(Args...)>
struct Call<Method> {
    static StratumResult STRATUM_CALL run(void* ptr,Args... args) noexcept {
        auto& self=*static_cast<Device*>(ptr);
        if(!self.ready()) return STRATUM_WRONG_STATE;
        return stratum::sdk::guard(self.host(),[&]() -> StratumResult {
            try { return (self.*Method)(args...); }
            catch(const std::invalid_argument& e) {
                stratum::sdk::log(self.host(),STRATUM_ERROR,e.what());
                return STRATUM_INVALID;
            }
        });
    }
};
constexpr StratumRendererFunctions renderer{
    Call<&Device::buffer>::run,Call<&Device::update>::run,Call<&Device::mesh>::run,Call<&Device::texture>::run,
    Call<&Device::program>::run,Call<&Device::target>::run,Call<&Device::resize>::run,Call<&Device::destroy>::run,
    Call<&Device::begin>::run,Call<&Device::draw>::run,Call<&Device::end>::run,Call<&Device::read>::run,
    Call<&Device::info>::run,Call<&Device::stats>::run,Call<&Device::gpu_time>::run};

constexpr StratumViewportTextureFunctions viewport{Call<&Device::viewport_texture>::run};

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
        return host->register_service(host->context,STRATUM_VIEWPORT_TEXTURE_ID,&ui,&token);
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
