#include "world.hpp"
#include <stratum/core/module_sdk.hpp>

#include <thread>

namespace {
using stratum::world::Json;
struct State {
    explicit State(const StratumHostApi* api):host(api){}
    const StratumHostApi* host;
    std::thread::id owner=std::this_thread::get_id();
    stratum::world::World world;
    bool ready{};
};
StratumResult request(void* ctx,const char* bytes,uint32_t size,StratumWorldText write,void* output) noexcept {
    auto& state=*static_cast<State*>(ctx);
    if(!state.ready||state.owner!=std::this_thread::get_id()) return STRATUM_WRONG_STATE;
    if(!bytes||!size||size>STRATUM_WORLD_MAX_JSON||!write) return STRATUM_INVALID;
    return stratum::sdk::guard(state.host,[&]() -> StratumResult {
        Json reply;
        try {
            const auto req=Json::parse(bytes,bytes+size);
            reply={{"ok",true},{"result",state.world.request(req.at("command").get<std::string>(),
                                                           req.value("args",Json::object()))}};
        } catch(const std::exception& error) {
            reply={{"ok",false},{"error",error.what()}};
        }
        const auto text=reply.dump(-1,' ',false,Json::error_handler_t::replace);
        if(text.size()>STRATUM_WORLD_MAX_JSON) return STRATUM_FAILED;
        return write(output,text.data(),static_cast<uint32_t>(text.size()));
    });
}
StratumResult visit(void* ctx,StratumWorldVisitor draw,void* output) noexcept {
    auto& state=*static_cast<State*>(ctx);
    if(!draw) return STRATUM_INVALID;
    if(!state.ready||state.owner!=std::this_thread::get_id()) return STRATUM_WRONG_STATE;
    return stratum::sdk::guard(state.host,[&]{return state.world.visit(draw,output);});
}
constexpr StratumWorldFunctions api{request,visit};
StratumResult brush_mesh(void* ctx,StratumWorldBrushReply write,void* user) noexcept {
    auto& state=*static_cast<State*>(ctx);
    if(!write)return STRATUM_INVALID;
    if(!state.ready||state.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    return stratum::sdk::guard(state.host,[&]{return state.world.brush_mesh(write,user);});
}
constexpr StratumWorldBrushFunctions brush_api{brush_mesh};
StratumResult init(void* ctx) noexcept {
    auto& s=*static_cast<State*>(ctx);
    const StratumService service{sizeof(service),STRATUM_WORLD_VERSION,&api,&s,sizeof(api)};
    StratumToken token{};
    const auto result=s.host->register_service(s.host->context,STRATUM_WORLD_ID,&service,&token);
    if(result!=STRATUM_OK)return result;
    const StratumService brush_service{sizeof(brush_service),1,&brush_api,&s,sizeof(brush_api)};
    const auto registered=s.host->register_service(s.host->context,STRATUM_WORLD_BRUSH_ID,&brush_service,&token);
    s.ready=registered==STRATUM_OK;
    return registered;
}
StratumResult start(void*) noexcept {return STRATUM_OK;}
void stop(void*) noexcept {}
void shutdown(void* ctx) noexcept {static_cast<State*>(ctx)->ready=false;}
}

extern "C" STRATUM_EXPORT StratumResult STRATUM_CALL StratumQueryModule(uint32_t abi,StratumModuleApi* out) noexcept {
    if(abi!=STRATUM_ABI_VERSION||!out||out->size!=sizeof(*out)) return STRATUM_INVALID;
    *out={sizeof(*out),STRATUM_ABI_VERSION,STRATUM_WORLD_ID,"0.1.0",STRATUM_BUILD_CONFIG,
          stratum::sdk::create<State>,init,start,nullptr,stop,shutdown,stratum::sdk::destroy<State>};
    return STRATUM_OK;
}
