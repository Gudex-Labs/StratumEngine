#include "world.hpp"
#include <stratum/world_material_link.h>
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
StratumResult brush_surfaces(void* ctx,StratumBrushSurfaceReply cb,void* out) noexcept {
    auto& s=*static_cast<State*>(ctx);
    if(!s.ready||s.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    return stratum::sdk::guard(s.host,[&]{return s.world.brush_surface_batches(cb,out);});
}
constexpr StratumBrushSurfaceFunctions surface_api{brush_surfaces};
StratumResult preview_material(void* ctx,uint64_t entity,uint32_t* out) noexcept {
    auto& state=*static_cast<State*>(ctx);
    if(!state.ready||state.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    return stratum::sdk::guard(state.host,[&]{return state.world.preview_material(entity,out);});
}
constexpr StratumWorldPreviewMaterialFunctions material_api{preview_material};
StratumResult STRATUM_CALL mesh_texture(void* ctx,uint64_t entity,char* out,uint32_t n) noexcept {
    auto& s=*static_cast<State*>(ctx);if(!s.ready||s.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    return stratum::sdk::guard(s.host,[&]{return s.world.mesh_texture(entity,out,n);});
}
StratumResult STRATUM_CALL surface_texture(void* ctx,uint64_t serial,uint32_t index,char* out,uint32_t n) noexcept {
    auto& s=*static_cast<State*>(ctx);if(!s.ready||s.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    return stratum::sdk::guard(s.host,[&]{return s.world.surface_texture(serial,index,out,n);});
}
constexpr StratumWorldTextureFunctions texture_api{mesh_texture,surface_texture};
StratumResult STRATUM_CALL mesh_link(void* ctx,uint64_t entity,char* out,uint32_t n) noexcept {
    auto& s=*static_cast<State*>(ctx);if(!s.ready||s.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    return stratum::sdk::guard(s.host,[&]{return s.world.mesh_material_link(entity,out,n);});
}
StratumResult STRATUM_CALL surface_link(void* ctx,uint64_t serial,uint32_t index,char* out,uint32_t n) noexcept {
    auto& s=*static_cast<State*>(ctx);if(!s.ready||s.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    return stratum::sdk::guard(s.host,[&]{return s.world.surface_material_link(serial,index,out,n);});
}
constexpr StratumWorldMaterialLinkFunctions link_api{mesh_link,surface_link};
StratumResult init(void* ctx) noexcept {
    auto& s=*static_cast<State*>(ctx);
    const StratumService service{sizeof(service),STRATUM_WORLD_VERSION,&api,&s,sizeof(api)};
    StratumToken token{};
    const auto result=s.host->register_service(s.host->context,STRATUM_WORLD_ID,&service,&token);
    if(result!=STRATUM_OK)return result;
    const StratumService brush_service{sizeof(brush_service),1,&brush_api,&s,sizeof(brush_api)};
    const auto registered=s.host->register_service(s.host->context,STRATUM_WORLD_BRUSH_ID,&brush_service,&token);
    if(registered!=STRATUM_OK)return registered;
    const StratumService preview{sizeof(preview),STRATUM_WORLD_PREVIEW_MATERIAL_VERSION,&material_api,&s,sizeof(material_api)};
    const auto material=s.host->register_service(s.host->context,STRATUM_WORLD_PREVIEW_MATERIAL_ID,&preview,&token);
    if(material!=STRATUM_OK)return material;
    const StratumService surface{sizeof(surface),1,&surface_api,&s,sizeof(surface_api)};
    const auto registeredSurface=s.host->register_service(s.host->context,STRATUM_WORLD_BRUSH_SURFACE_ID,&surface,&token);
    if(registeredSurface!=STRATUM_OK)return registeredSurface;
    const StratumService texture{sizeof(texture),1,&texture_api,&s,sizeof(texture_api)};
    const auto registeredTexture=s.host->register_service(s.host->context,STRATUM_WORLD_TEXTURE_ID,&texture,&token);
    if(registeredTexture!=STRATUM_OK)return registeredTexture;
    const StratumService links{sizeof(links),1,&link_api,&s,sizeof(link_api)};
    const auto status=s.host->register_service(s.host->context,STRATUM_WORLD_MATERIAL_LINK_ID,&links,&token);s.ready=status==STRATUM_OK;return status;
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
