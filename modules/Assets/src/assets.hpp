#pragma once

#include "texture_import.hpp"
#include <json.hpp>
#include <filesystem>
#include <map>
#include <vector>
#include <stratum/texture_asset.h>
#include <stratum/materialx_asset.hpp>

namespace stratum::assets {
using Json=nlohmann::json;
namespace fs=std::filesystem;
class Registry {
public:
    Json request(std::string_view command,const Json& args);
    uint64_t texture_revision() const noexcept {return textureRevision_;}
    uint64_t material_revision() const noexcept {return materialRevision_;}
    StratumResult texture(const char*,StratumTextureReply,void*);
    StratumResult image(const char*,StratumTextureImageReply,void*,uint32_t version=STRATUM_TEXTURE_IMAGE_VERSION);
    StratumResult texture_settings(const char*,StratumTextureSettings*);
private:
    struct Record {std::string id;bool folder{};};
    fs::path root_,content_,maps_;
    std::string project_;
    uint32_t next_=1;
    uint64_t textureRevision_=1,materialRevision_=1;
    using AssetStamps=std::map<std::string,std::pair<std::filesystem::file_time_type,uintmax_t>>;
    AssetStamps textureStamps_,materialStamps_;
    std::map<std::pair<std::string,uint32_t>,TextureImage> textureCache_;
    size_t textureCacheBytes_=0;
    std::map<std::string,Record> records_;
    std::unique_ptr<materials::mxasset::Library> materialx_;
    std::string mxGeneratedXml_;
    Json mxGeneratedReport_;
    materials::mxasset::Library& materialx();
    Json materialx_request(std::string_view,const Json&);
    void check_materialx_textures(const Json&) const;
    void bind(const Json&);
    void flush() const;
    Json scan(bool refreshTextures=false,bool refreshMaterials=false);
    Json resolve(const Json&) const;
    Json operation(std::string_view command,const Json&);
};
}
