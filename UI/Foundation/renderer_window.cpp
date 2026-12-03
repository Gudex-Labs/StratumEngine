#include <stratum/ui/renderer_window.hpp>
#include <stratum/ui/editor_shell.hpp>
#include <memory>
#include <stratum/core/module_manager.hpp>
#include <stratum/gl_window.h>
#include <stratum/render_demo.h>
#include <stratum/window.h>

#include <algorithm>
#include <charconv>
#include <iostream>
#include <thread>

namespace stratum::ui {
namespace {
using namespace std::chrono_literals;

struct Options {
    Command command;
    std::optional<uint64_t> frames;
    uint32_t mode{STRATUM_LIT},ortho{};
    int32_t vsync{1};
    bool render_test{};
};
Options parse(std::span<const std::string> args) {
    Options o;
    std::vector<std::string> core;
    bool has_mode{},has_vsync{};
    for(size_t i=0;i<args.size();++i){
        const auto& key=args[i];
        const auto value=[&]() -> std::string_view {
            if(++i==args.size()) throw std::invalid_argument("Missing value for "+key);
            return args[i];
        };
        if(key=="--frames"&&!o.frames){
            const auto input=value();
            uint64_t n{};
            const auto [end,ec]=std::from_chars(input.data(),input.data()+input.size(),n);
            if(ec!=std::errc{} || end!=input.data()+input.size() || !n || n>10000000)
                throw std::invalid_argument("--frames expects 1..10000000");
            o.frames=n;
        } else if(key=="--mode"&&!has_mode){
            has_mode=true;
            const auto input=value();
            if(input=="lit") o.mode=STRATUM_LIT;
            else if(input=="unlit") o.mode=STRATUM_UNLIT;
            else if(input=="wireframe") o.mode=STRATUM_WIREFRAME;
            else throw std::invalid_argument("--mode expects lit, unlit or wireframe");
        } else if(key=="--vsync"&&!has_vsync){
            has_vsync=true;
            const auto input=value();
            if(input!="0"&&input!="1") throw std::invalid_argument("--vsync expects 0 or 1");
            o.vsync=input=="1"?1:0;
        } else if(key=="--render-test"&&!o.render_test) o.render_test=true;
        else if(key=="--ortho"&&!o.ortho) o.ortho=1;
        else core.push_back(key);
    }
    o.command=parse_command(core);
    return o;
}
template<class T> struct Service {
    void* context;
    const T* functions;
    const T& api() const noexcept {return *functions;}
};
template<class T> Service<T> get(ModuleManager& modules,const char* id) {
    StratumService s{};s.size=sizeof(s);
    if(modules.query(id,1,s)!=STRATUM_OK || s.functions_size!=sizeof(T))
        throw std::runtime_error(std::string("Unavailable v1 service ")+id);
    return {s.context,static_cast<const T*>(s.functions)};
}
void checked(StratumResult status,const char* what) {
    if(status!=STRATUM_OK) throw std::runtime_error(std::string(what)+" code="+std::to_string(status));
}
struct View {
    Logger& log;
    uint32_t mode,ortho;
    bool stop{},editor_ui{};
    static StratumResult event(void* ctx,const StratumEvent* e) noexcept {
        auto& self=*static_cast<View*>(ctx);
        try{
            if(std::string_view(e->id)==STRATUM_KEY_EVENT_ID){
                if(e->payload_size!=sizeof(StratumWindowKey)) return STRATUM_INVALID;
                if(self.editor_ui) return STRATUM_OK;
                const auto key=static_cast<const StratumWindowKey*>(e->payload)->key;
                switch(key){
                case '1':self.mode=STRATUM_LIT;break;
                case '2':self.mode=STRATUM_UNLIT;break;
                case '3':self.mode=STRATUM_WIREFRAME;break;
                case 'o':self.ortho=1-self.ortho;break;
                case 'r':self.mode=STRATUM_LIT;self.ortho=0;break;
                case 27:self.stop=true;break;
                default:return STRATUM_OK;
                }
                self.log.write(Level::info,"renderer.window","mode="+std::to_string(self.mode)+
                                " ortho="+std::to_string(self.ortho));
            } else {
                if(e->payload_size!=sizeof(StratumWindowEvent)) return STRATUM_INVALID;
                const auto& w=*static_cast<const StratumWindowEvent*>(e->payload);
                std::string_view action;
                switch(w.kind){
                case STRATUM_WINDOW_RESIZED:action="Resized";break;
                case STRATUM_WINDOW_DPI_CHANGED:action="DPI changed";break;
                case STRATUM_WINDOW_MINIMIZED:action="Minimized";break;
                case STRATUM_WINDOW_RESTORED:action="Restored";break;
                case STRATUM_WINDOW_CLOSE:action="Close requested";self.stop=true;break;
                default:return STRATUM_INVALID;
                }
                self.log.write(Level::info,"renderer.window",std::string(action)+" pixels="+
                    std::to_string(w.pixel_width)+"x"+std::to_string(w.pixel_height)+
                    " scale="+std::to_string(w.scale));
            }
            return STRATUM_OK;
        }catch(...){return STRATUM_FAILED;}
    }
};

int render(Settings settings,const Options& opt) {
    Logger log(settings.log_dir,settings.log_level);
    View view{log,opt.mode,opt.ortho};
    view.editor_ui=!opt.render_test;
    SteadyClock clock;
    ModuleManager modules(log,settings.workers,[&]{view.stop=true;},clock);
    try{
        modules.start(settings.module_dir,Profile::editor);
        auto graphics=get<StratumGlWindowFunctions>(modules,STRATUM_GL_WINDOW_ID);
        const auto window_events=modules.subscribe(STRATUM_WINDOW_EVENT_ID,1,sizeof(StratumWindowEvent),View::event,&view);
        const auto key_events=modules.subscribe(STRATUM_KEY_EVENT_ID,1,sizeof(StratumWindowKey),View::event,&view);
        std::unique_ptr<EditorShell> shell;
        if(view.editor_ui) shell=std::make_unique<EditorShell>(modules,log,settings.log_dir,
            executable_directory()/L"assets"/L"renderer",user_directory()/L"editor-layout-v5.ini",!opt.frames);
        checked(graphics.api().show(graphics.context),"Show graphics window");
        int32_t actual{};
        const auto swap_mode=graphics.api().swap_interval(graphics.context,opt.vsync,&actual);
        const bool capped=swap_mode!=STRATUM_OK || actual!=1;
        log.write(Level::info,"renderer.window","Swap interval requested="+std::to_string(opt.vsync)+
                  " actual="+std::to_string(actual)+(capped?" software cap=120Hz":" VSync"));
        const auto step=Nanoseconds(1s)/settings.tick_hz;
        FixedClock fixed(clock,step,std::chrono::milliseconds(settings.max_frame_ms),settings.max_catch_up);
        uint64_t ticks{},presented{};
        auto last_presented=clock.now();
        auto last_iteration=last_presented;
        bool paused=false;
        while(!view.stop){
            const auto started=clock.now();
            const auto dt=std::clamp(started-last_iteration,Nanoseconds{},Nanoseconds(250ms));
            last_iteration=started;
            const auto window=get<StratumWindowFunctions>(modules,STRATUM_WINDOW_ID);
            checked(window.api().pump(window.context),"Poll SDL events");
            if(view.stop) break;
            const auto scheduled=fixed.advance();
            for(uint32_t i=0;i<scheduled.steps&&!view.stop;++i){
                modules.tick(++ticks,static_cast<uint64_t>(step.count()));
                if(settings.ticks && ticks>=*settings.ticks) view.stop=true;
            }
            if(view.stop) break;
            graphics=get<StratumGlWindowFunctions>(modules,STRATUM_GL_WINDOW_ID);
            StratumDrawable d{};d.size=sizeof(d);
            checked(graphics.api().drawable(graphics.context,&d),"Get pixel drawable");
            if(d.minimized || d.width<=0 || d.height<=0){
                if(!paused){
                    paused=true;
                    log.write(Level::info,"renderer.window","Presentation suspended on minimized/zero drawable");
                    log.flush();
                }
                if(opt.frames && started-last_presented>15s)
                    throw std::runtime_error("Timed out waiting for a drawable within --frames run");
                std::this_thread::sleep_for(32ms);
                continue;
            }
            if(paused){paused=false;log.write(Level::info,"renderer.window","Presentation resumed");}
            const auto renderer=get<StratumRendererFunctions>(modules,STRATUM_RENDERER_ID);
            const auto demo=get<StratumRenderDemoFunctions>(modules,STRATUM_RENDER_DEMO_ID);
            StratumGpuTime gpu{};
            if(!shell) while(renderer.api().gpu_time(renderer.context,&gpu)==STRATUM_OK){}
            const auto w=static_cast<uint32_t>(d.width),h=static_cast<uint32_t>(d.height);
            if(shell){
                if(shell->frame(w,h,d.scale,view.mode,view.ortho,presented+1)) view.stop=true;
            }else{
                const StratumDemoFrame request{sizeof(request),w,h,w,h,view.mode,view.ortho,0,presented+1};
                StratumRenderHandle frame{};
                checked(demo.api().frame(demo.context,&request,&frame),"Draw deterministic scene");
            }
            checked(graphics.api().swap(graphics.context),"Present frame");
            ++presented;
            last_presented=clock.now();
            if(presented==1){
                log.write(Level::info,"renderer.window","First frame pixels="+std::to_string(w)+"x"+
                          std::to_string(h)+" dt_ns="+std::to_string(dt.count()));
                log.flush();
            }
            if(opt.frames && presented>=*opt.frames) break;
            if(capped){
                const auto remaining=Nanoseconds(1s)/120-(clock.now()-started);
                if(remaining>Nanoseconds{}) std::this_thread::sleep_for(remaining);
            }
        }
        if(opt.frames && presented<*opt.frames) throw std::runtime_error("Window closed before requested --frames");
        shell.reset(); // UI backends and GL resources must stop before Renderer/PlatformSDL.
        modules.unsubscribe(key_events);modules.unsubscribe(window_events);
        const auto renderer=get<StratumRendererFunctions>(modules,STRATUM_RENDERER_ID);
        StratumRenderStats stats{};stats.size=sizeof(stats);
        checked(renderer.api().stats(renderer.context,&stats),"Final renderer counters");
        log.write(Level::info,"renderer.window","Stopped ticks="+std::to_string(ticks)+
                  " submitted="+std::to_string(stats.submitted_frames)+" presented="+std::to_string(presented)+
                  " swaps="+std::to_string(presented)+" errors="+std::to_string(stats.gl_errors));
        modules.stop();
        log.flush();
        return stats.gl_errors || stats.debug_high || stats.debug_medium!=stats.debug_medium_performance ? 1 : 0;
    }catch(const std::exception& e){
        modules.stop();
        log.write(Level::error,"renderer.window",e.what());
        log.flush();
        return 1;
    }
}
}

int run_renderer_window(int argc,wchar_t** argv) {
    try{
        const auto options=parse(arguments(argc,argv));
        if(options.command.help){
            print_help("StratumEditor");
            std::cout<<"  [--frames N] [--mode lit|unlit|wireframe] [--ortho] [--vsync 0|1] [--render-test]\n";
            return 0;
        }
        if(options.command.version){
            std::cout<<"StratumEditor 0.1.0-editor.2-ui.4 ("<<build_config<<")\n";
            return 0;
        }
        auto settings=resolve_settings(Profile::editor,options.command,executable_directory(),user_directory());
        if(settings.profile!=Profile::editor){
            if(options.frames) throw std::invalid_argument("--frames requires editor profile");
            return Application(settings).run();
        }
        return render(std::move(settings),options);
    }catch(const std::exception& e){
        std::cerr<<"StratumEditor: "<<e.what()<<'\n';
        return 2;
    }
}
}
