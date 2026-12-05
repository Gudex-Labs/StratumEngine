#include "brush_components.hpp"
#include <stratum/texture_reference.hpp>

#include <array>
#include <cmath>
#include <stdexcept>

namespace stratum::world {
namespace {
using Json=nlohmann::json;
using brush::DVec3;
double number(const Json& x,double low,double high) {
    if(!x.is_number())throw std::invalid_argument("Brush property must be numeric");
    const auto n=x.get<double>();
    if(!std::isfinite(n)||n<low||n>high)throw std::invalid_argument("Brush property out of range");
    return n;
}
DVec3 vector(const Json& x,double low,double high) {
    if(!x.is_array()||x.size()!=3)throw std::invalid_argument("Expected three brush dimensions");
    return {number(x.at(0),low,high),number(x.at(1),low,high),number(x.at(2),low,high)};
}
}

nlohmann::json validate_surface(const Json& value) {
    if(!value.is_object()||value.size()!=5+value.contains("texture")+value.contains("materialAsset"))throw std::invalid_argument("Invalid brush surface properties");
    const auto preset=value.at("preset").get<std::string>();
    constexpr std::array names{"none","concrete","brick","steel","asphalt","tile"};
    if(std::ranges::find(names,preset)==names.end())throw std::invalid_argument("Unknown brush surface preset");
    const auto tuple=[](const Json& a,size_t n,double lo,double hi){
        if(!a.is_array()||a.size()!=n)throw std::invalid_argument("Invalid surface vector");
        Json out=Json::array();for(const auto& v:a)out.push_back(number(v,lo,hi));return out;
    };
    Json result={{"preset",preset},{"tint",tuple(value.at("tint"),3,0,1)},
        {"repeat",tuple(value.at("repeat"),2,.01,100)},
        {"offset",tuple(value.at("offset"),2,-100,100)},
        {"rotation",number(value.at("rotation"),-360,360)}};
    const auto texture=value.value("texture",std::string{});
    if(!materials::valid_texture_id(texture)||(!texture.empty()&&preset!="none"))throw std::invalid_argument("Invalid face texture reference");
    if(!texture.empty())result["texture"]=texture;
    const auto link=value.value("materialAsset",std::string{});
    if(!materials::valid_texture_id(link))throw std::invalid_argument("Invalid material asset reference");
    if(!link.empty())result["materialAsset"]=link;
    return result;
}

nlohmann::json validate_brush(const Json& value) {
    const std::string type=value.at("primitive");
    constexpr std::array types{"box","wedge","cylinder","cone","sphere","staircase"};
    if(std::find(types.begin(),types.end(),type)==types.end())throw std::invalid_argument("Unknown brush type");
    const std::string op=value.at("operation");
    if(op!="add"&&op!="subtract"&&op!="intersect")throw std::invalid_argument("Unknown brush CSG operator");
    const auto size=vector(value.at("size"),1,50000);
    const auto segments=number(value.at("segments"),4,48);
    const auto order=number(value.value("order",Json(0)),-10000,10000);
    if(std::trunc(segments)!=segments||std::trunc(order)!=order)throw std::invalid_argument("Brush segments and order must be integers");
    const auto group=value.value("group",std::string("Geometry"));
    if(group.empty()||group.size()>64||std::ranges::any_of(group,[](unsigned char c){return c<32;}))
        throw std::invalid_argument("Invalid CSG group");
    const auto asset=value.value("asset",std::string{});
    if(asset.size()>64||std::ranges::any_of(asset,[](unsigned char c){
        return !((c>='0'&&c<='9')||(c>='a'&&c<='z')||c==':'||c=='-');
    }))throw std::invalid_argument("Invalid Brush asset reference");
    const auto edits=value.value("edits",Json::array());
    if(!edits.is_array()||edits.size()>32)throw std::invalid_argument("Brush edit history is too large");
    Json cleaned=Json::array();
    for(const auto& edit:edits) {
        const auto mode=edit.at("mode").get<std::string>();
        if(mode!="face"&&mode!="edge"&&mode!="vertex")throw std::invalid_argument("Invalid brush sub-object type");
        const auto index=number(edit.at("index"),0,8191);
        if(std::trunc(index)!=index)throw std::invalid_argument("Invalid brush sub-object index");
        const auto d=vector(edit.at("delta"),-50000,50000);
        const auto extrusion=number(edit.value("extrude",Json(0)),-50000,50000);
        const auto factor=number(edit.value("scale",Json(1)),0.01,100);
        cleaned.push_back({{"mode",mode},{"index",static_cast<uint32_t>(index)},{"delta",{d.x,d.y,d.z}},{"extrude",extrusion},{"scale",factor}});
    }
    Json result={{"primitive",type},{"operation",op},{"size",{size.x,size.y,size.z}},
        {"segments",static_cast<uint32_t>(segments)},{"order",static_cast<int32_t>(order)},
        {"group",group},{"asset",asset},{"edits",std::move(cleaned)}};
    const auto surfaces=value.value("surfaces",Json::array());
    if(!surfaces.is_array()||surfaces.size()>128)throw std::invalid_argument("Brush surface override budget exceeded");
    if(!surfaces.empty()) {
        const auto shape=generate_brush(result);
        Json saved=Json::array();std::array<bool,4096> seen{};
        for(const auto& item:surfaces){
            if(!item.is_object()||item.size()!=2||!item.at("face").is_number_integer())throw std::invalid_argument("Invalid source face");
            const auto face=number(item.at("face"),0,4095);
            const auto i=static_cast<size_t>(face);
            if(i>=shape.size()||seen[i])throw std::invalid_argument("Invalid or duplicate source face");
            seen[i]=true;saved.push_back({{"face",i},{"surface",validate_surface(item.at("surface"))}});
        }
        std::sort(saved.begin(),saved.end(),[](const Json& a,const Json& b){return a.at("face")<b.at("face");});
        result["surfaces"]=std::move(saved);
    }
    return result;
}

brush::Solid generate_brush(const Json& value) {
    const auto type=value.at("primitive").get<std::string>();
    using brush::Primitive;
    const auto primitive=type=="wedge"?Primitive::wedge:type=="cylinder"?Primitive::cylinder:
                         type=="cone"?Primitive::cone:type=="sphere"?Primitive::sphere:
                         type=="staircase"?Primitive::staircase:Primitive::box;
    auto result=brush::make(primitive,vector(value.at("size"),1,50000),value.at("segments").get<uint32_t>());
    for(const auto& edit:value.at("edits")) {
        const auto mode=edit.at("mode").get<std::string>();
        const auto element=mode=="face"?brush::Element::face:mode=="edge"?brush::Element::edge:brush::Element::vertex;
        result=brush::edit(result,element,edit.at("index").get<size_t>(),
                          vector(edit.at("delta"),-50000,50000),edit.at("extrude").get<double>(),edit.at("scale").get<double>());
    }
    return result;
}
}
