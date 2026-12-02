#pragma once
#include <stratum/core/module_manager.hpp>
#include <stratum/gl_window.h>
#include <stratum/render_demo.h>
#include <stratum/window.h>
#include <stratum/math/math.hpp>

namespace lab {
using namespace stratum;
using namespace stratum::math;

inline void require(bool value,std::string_view what) {
    if(!value) throw std::runtime_error(std::string(what));
}
inline void checked(StratumResult result,std::string_view what) {
    if(result!=STRATUM_OK) throw std::runtime_error(std::string(what)+" status="+std::to_string(result));
}
template<class T> struct Service { const T& api; void* context; };
template<class T> Service<T> get(ModuleManager& modules,const char* id) {
    StratumService s{}; s.size=sizeof(s);
    checked(modules.query(id,1,s),id);
    require(s.functions_size==sizeof(T),"Service table ABI size");
    return {*static_cast<const T*>(s.functions),s.context};
}
using Renderer=Service<StratumRendererFunctions>;
struct Session {
    Logger& log;
    SteadyClock clock;
    bool stop{};
    ModuleManager modules;
    explicit Session(Logger& logger):log(logger),modules(log,1,[&]{stop=true;},clock) {
        modules.start(executable_directory()/"modules",Profile::editor);
    }
    Renderer renderer(){return get<StratumRendererFunctions>(modules,STRATUM_RENDERER_ID);}
    Service<StratumGlWindowFunctions> window(){return get<StratumGlWindowFunctions>(modules,STRATUM_GL_WINDOW_ID);}
    void pump(){
        const auto w=get<StratumWindowFunctions>(modules,STRATUM_WINDOW_ID);
        checked(w.api.pump(w.context),"Pump diagnostic window");
    }
};

inline StratumRenderHandle scene(Session& s,uint32_t w,uint32_t h,uint32_t mode,uint32_t ortho,
                                 uint32_t stress,uint64_t tag,uint32_t dw=0,uint32_t dh=0) {
    const auto demo=get<StratumRenderDemoFunctions>(s.modules,STRATUM_RENDER_DEMO_ID);
    const StratumDemoFrame args{sizeof(args),w,h,dw,dh,mode,ortho,stress,tag};
    StratumRenderHandle target{};
    checked(demo.api.frame(demo.context,&args,&target),"Render deterministic demo");
    return target;
}
inline StratumRenderStats stats(Renderer r) {
    StratumRenderStats result{};result.size=sizeof(result);
    checked(r.api.stats(r.context,&result),"GL counters");
    return result;
}
inline void healthy(Renderer r) {
    const auto x=stats(r);
    require(x.gl_errors==0&&x.debug_high==0&&x.debug_medium==x.debug_medium_performance,"Unexpected GL error or debug severity");
}
inline std::vector<uint8_t> pixels(Renderer r,StratumRenderHandle target,uint32_t w,uint32_t h) {
    std::vector<uint8_t> data(static_cast<size_t>(w)*h*4);
    checked(r.api.read(r.context,target,data.data(),data.size()),"RGBA8 readback");
    return data;
}
void tga(const fs::path&,std::span<const uint8_t>,uint32_t,uint32_t);
void verify(Session&,const fs::path&);
}
