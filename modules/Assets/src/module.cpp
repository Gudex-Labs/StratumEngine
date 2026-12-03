#include "assets.hpp"
#include <stratum/assets.h>
#include <stratum/core/module_sdk.hpp>

#include <thread>

namespace {
using stratum::assets::Json;
struct State {
    explicit State(const StratumHostApi* api):host(api){}
    const StratumHostApi* host;
    std::thread::id owner=std::this_thread::get_id();
    stratum::assets::Registry registry;
};
StratumResult request(void* ctx,const char* bytes,uint32_t size,StratumAssetReply write,void* output) noexcept {
    auto& state=*static_cast<State*>(ctx);
    if(state.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    if(!bytes||!size||size>32768||!write)return STRATUM_INVALID;
    return stratum::sdk::guard(state.host,[&]() -> StratumResult {
        Json response;
        try{
            const auto input=Json::parse(bytes,bytes+size);
            response={{"ok",true},{"result",state.registry.request(input.at("command").get<std::string>(),
                                                                  input.value("args",Json::object()))}};
        }catch(const std::exception& e){response={{"ok",false},{"error",e.what()}};}
        const auto text=response.dump(-1,' ',false,Json::error_handler_t::replace);
        if(text.size()>2000000)return STRATUM_FAILED;
        return write(output,text.data(),static_cast<uint32_t>(text.size()));
    });
}
constexpr StratumAssetsFunctions service_api{request};
StratumResult init(void* ctx) noexcept {
    auto& s=*static_cast<State*>(ctx);
    const StratumService service{sizeof(service),STRATUM_ASSETS_VERSION,&service_api,&s,sizeof(service_api)};
    StratumToken token{};
    return s.host->register_service(s.host->context,STRATUM_ASSETS_ID,&service,&token);
}
StratumResult start(void*) noexcept {return STRATUM_OK;}
void stop(void*) noexcept {}
}
extern "C" STRATUM_EXPORT StratumResult STRATUM_CALL StratumQueryModule(uint32_t abi,StratumModuleApi* out) noexcept {
    if(abi!=STRATUM_ABI_VERSION||!out||out->size!=sizeof(*out))return STRATUM_INVALID;
    *out={sizeof(*out),STRATUM_ABI_VERSION,STRATUM_ASSETS_ID,"0.1.0",STRATUM_BUILD_CONFIG,
          stratum::sdk::create<State>,init,start,nullptr,stop,stop,stratum::sdk::destroy<State>};
    return STRATUM_OK;
}
