#pragma once
#include <json.hpp>
#include <stratum/texture_reference.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
#include <string_view>

namespace stratum::materials {
using Json = nlohmann::json;
inline constexpr std::array<std::string_view, 6> presets{"none", "concrete", "brick", "steel", "asphalt", "tile"};
inline void require(bool ok, const char* message) {
    if (!ok) throw std::invalid_argument(message);
}
// Strict, opaque preview-material descriptor. Tint uses the existing World mesh convention.
inline Json validate(const Json& value) {
    require(value.is_object() && (value.size() == 2 || (value.size()==3 && value.contains("texture"))) && value.contains("preset") && value.contains("tint"), "Invalid material properties");
    require(value.at("preset").is_string(), "Expected material preset");
    const auto preset = value.at("preset").get<std::string>();
    require(std::ranges::find(presets, std::string_view(preset)) != presets.end(), "Unknown material preset");
    const auto& tint = value.at("tint");
    require(tint.is_array() && tint.size() == 3, "Expected RGB material tint");
    Json rgb = Json::array();
    for (const auto& channel : tint) {
        require(channel.is_number(), "Expected numeric tint channel");
        const double n = channel.get<double>();
        require(std::isfinite(n) && n >= 0 && n <= 1, "Material tint out of range");
        rgb.push_back(n);
    }
    Json result={{"preset", preset}, {"tint", rgb}};
    const auto texture=value.value("texture",std::string{});
    require(valid_texture_id(texture),"Invalid texture asset ID");
    require(texture.empty()||preset=="none","Imported albedo requires preset none");
    if(!texture.empty())result["texture"]=texture;
    return result;
}
inline Json document(const Json& value) {
    return {{"format", "StratumMaterial"}, {"version", 1}, {"material", validate(value)}};
}
inline Json parse(const Json& data) {
    require(data.is_object() && data.size() == 3 && data.contains("format") && data.contains("version") && data.contains("material") &&
        data.at("format") == "StratumMaterial" && data.at("version").is_number_integer() && data.at("version") == 1,
        "Invalid material asset format or version");
    return validate(data.at("material"));
}
// Migration only: preserve the original graph document, display its stored
// descriptor without interpreting any legacy nodes or executing shaders.
inline Json read_legacy_descriptor(const Json& data) {
    if (data.is_object() && data.contains("version") && data.at("version")==1) return parse(data);
    require(data.is_object() && data.size()==4 && data.contains("format") && data.at("format")=="StratumMaterial" &&
        data.contains("version") && data.at("version").is_number_integer() && data.at("version")==2 &&
        data.contains("material") && data.contains("graph") && data.at("graph").is_object(),
        "Invalid material asset format or version");
    return validate(data.at("material"));
}
}
