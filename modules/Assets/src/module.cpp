#include "assets.hpp"
#include <stratum/material_asset_service.h>
#include <array>
#include <algorithm>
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
uint64_t STRATUM_CALL revision(void* ctx) noexcept {return static_cast<State*>(ctx)->registry.texture_revision();}
StratumResult STRATUM_CALL get_texture(void* ctx,const char* id,StratumTextureReply cb,void* user) noexcept {
    auto& s=*static_cast<State*>(ctx);if(s.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    return stratum::sdk::guard(s.host,[&]{return s.registry.texture(id,cb,user);});
}
constexpr StratumTextureAssetFunctions texture_api{revision,get_texture};
StratumResult STRATUM_CALL get_image(void* ctx,const char* id,StratumTextureImageReply cb,void* user) noexcept {
    auto& s=*static_cast<State*>(ctx);if(s.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    return stratum::sdk::guard(s.host,[&]{return s.registry.image(id,cb,user);});
}
constexpr StratumTextureImageFunctions image_api{revision,get_image};
StratumResult STRATUM_CALL get_data_image(void* ctx,const char* id,StratumTextureImageReply cb,void* user) noexcept {
    auto& s=*static_cast<State*>(ctx);if(s.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    return stratum::sdk::guard(s.host,[&]{return s.registry.image(id,cb,user,STRATUM_TEXTURE_DATA_VERSION);});
}
constexpr StratumTextureImageFunctions data_image_api{revision,get_data_image};
StratumResult STRATUM_CALL get_hdri(void* ctx,const char* id,StratumTextureImageReply cb,void* user) noexcept {
    auto& s=*static_cast<State*>(ctx);if(s.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    return stratum::sdk::guard(s.host,[&]{return s.registry.image(id,cb,user,STRATUM_TEXTURE_HDRI_VERSION);});
}
constexpr StratumTextureImageFunctions hdri_api{revision,get_hdri};
StratumResult STRATUM_CALL get_texture_settings(void* ctx,const char* id,StratumTextureSettings* out) noexcept {
    auto& s=*static_cast<State*>(ctx);if(s.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    return stratum::sdk::guard(s.host,[&]{return s.registry.texture_settings(id,out);});
}
constexpr StratumTextureSettingsFunctions settings_api{get_texture_settings};
StratumResult STRATUM_CALL get_material(void* ctx,const char* id,StratumMaterialValue* out) noexcept {
    auto& s=*static_cast<State*>(ctx);if(s.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    if(!id||!out)return STRATUM_INVALID;
    try {
        const auto asset=s.registry.request("resolve",{{"id",id}});
        if(asset.at("kind")!="material")return STRATUM_NOT_FOUND;
        const auto& m=asset.at("material");const auto preset=m.at("preset").get<std::string>();
        constexpr std::array<std::string_view,6> names{"none","concrete","brick","steel","asphalt","tile"};
        const auto it=std::ranges::find(names,preset);if(it==names.end())return STRATUM_INVALID;
        StratumMaterialValue v{};v.preset=static_cast<uint32_t>(it-names.begin());
        const auto rgb=m.at("tint").get<std::array<float,3>>();std::copy(rgb.begin(),rgb.end(),v.tint);v.tint[3]=1;
        const auto tex=m.value("texture",std::string{});if(tex.size()>=sizeof(v.texture))return STRATUM_INVALID;
        std::copy(tex.begin(),tex.end(),v.texture);*out=v;return STRATUM_OK;
    }catch(const std::exception&){return STRATUM_NOT_FOUND;}
}
uint64_t STRATUM_CALL material_revision(void* ctx) noexcept {return static_cast<State*>(ctx)->registry.material_revision();}
constexpr StratumMaterialAssetFunctions material_api{material_revision,get_material};
StratumResult STRATUM_CALL get_materialx(void* ctx,const char* id,StratumMaterialXReportReply reply,void* output) noexcept {
    auto& s=*static_cast<State*>(ctx);if(s.owner!=std::this_thread::get_id())return STRATUM_WRONG_STATE;
    if(!id||!reply||std::char_traits<char>::length(id)>63)return STRATUM_INVALID;
    try {if(s.registry.request("resolve",{{"id",id}}).at("kind")!="materialx")return STRATUM_NOT_FOUND;}
    catch(const std::exception&){return STRATUM_NOT_FOUND;}
    return stratum::sdk::guard(s.host,[&]() -> StratumResult {
        const auto report=s.registry.request("materialxGenerate",{{"id",id}}).dump();
        if(report.empty()||report.size()>1000000)return STRATUM_INVALID;
        return reply(output,report.data(),static_cast<uint32_t>(report.size()));
    });
}
constexpr StratumMaterialXAssetFunctions materialx_api{material_revision,get_materialx};
StratumResult init(void* ctx) noexcept {
    auto& s=*static_cast<State*>(ctx);
    const StratumService service{sizeof(service),STRATUM_ASSETS_VERSION,&service_api,&s,sizeof(service_api)};
    StratumToken token{};
    const auto status=s.host->register_service(s.host->context,STRATUM_ASSETS_ID,&service,&token);
    if(status!=STRATUM_OK)return status;
    const StratumService texture{sizeof(texture),1,&texture_api,&s,sizeof(texture_api)};
    const auto registered=s.host->register_service(s.host->context,STRATUM_TEXTURE_ASSET_ID,&texture,&token);
    if(registered!=STRATUM_OK)return registered;
    const StratumService image{sizeof(image),STRATUM_TEXTURE_IMAGE_VERSION,&image_api,&s,sizeof(image_api)};
    const auto imageRegistered=s.host->register_service(s.host->context,STRATUM_TEXTURE_ASSET_ID,&image,&token);
    if(imageRegistered!=STRATUM_OK)return imageRegistered;
    const StratumService dataImage{sizeof(dataImage),STRATUM_TEXTURE_DATA_VERSION,&data_image_api,&s,sizeof(data_image_api)};
    const auto dataRegistered=s.host->register_service(s.host->context,STRATUM_TEXTURE_ASSET_ID,&dataImage,&token);
    if(dataRegistered!=STRATUM_OK)return dataRegistered;
    const StratumService hdri{sizeof(hdri),STRATUM_TEXTURE_HDRI_VERSION,&hdri_api,&s,sizeof(hdri_api)};
    const auto hdriRegistered=s.host->register_service(s.host->context,STRATUM_TEXTURE_ASSET_ID,&hdri,&token);
    if(hdriRegistered!=STRATUM_OK)return hdriRegistered;
    const StratumService settings{sizeof(settings),1,&settings_api,&s,sizeof(settings_api)};
    const auto settingsRegistered=s.host->register_service(s.host->context,STRATUM_TEXTURE_SETTINGS_ID,&settings,&token);
    if(settingsRegistered!=STRATUM_OK)return settingsRegistered;
    const StratumService material{sizeof(material),1,&material_api,&s,sizeof(material_api)};
    const auto registeredMaterial=s.host->register_service(s.host->context,STRATUM_MATERIAL_ASSET_SERVICE_ID,&material,&token);
    if(registeredMaterial!=STRATUM_OK)return registeredMaterial;
    const StratumService mx{sizeof(mx),1,&materialx_api,&s,sizeof(materialx_api)};
    return s.host->register_service(s.host->context,STRATUM_MATERIALX_ASSET_SERVICE_ID,&mx,&token);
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
