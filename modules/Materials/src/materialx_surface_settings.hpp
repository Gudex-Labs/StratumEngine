#pragma once
#include <MaterialXCore/Document.h>
#include <charconv>
#include <cmath>
#include <stdexcept>
#include <string>

namespace stratum::materials::mxasset {
struct SurfaceSettings {
    enum Blend { opaque, masked, translucent, additive };
    Blend blend=opaque;
    float cutoff=.5f;
    bool twoSided=false;
};
inline bool hasOpacity(const MaterialX::NodePtr& surface){
    const auto input=surface?surface->getInput("opacity"):nullptr;
    const auto value=input?input->getValue():nullptr;
    return input&&(input->hasAttribute("nodename")||
        (value&&(!value->isA<MaterialX::Color3>()||value->asA<MaterialX::Color3>()!=MaterialX::Color3(1.f))));
}
inline SurfaceSettings surfaceSettings(const MaterialX::DocumentPtr& doc,const MaterialX::NodePtr& surface){
    SurfaceSettings settings;
    const auto mode=doc->getAttribute("stratumBlend");
    if(!doc->hasAttribute("stratumBlend"))settings.blend=hasOpacity(surface)?SurfaceSettings::translucent:SurfaceSettings::opaque;
    else if(mode=="masked")settings.blend=SurfaceSettings::masked;
    else if(mode=="translucent")settings.blend=SurfaceSettings::translucent;
    else if(mode=="additive")settings.blend=SurfaceSettings::additive;
    else if(mode!="opaque")throw std::invalid_argument("Unknown MaterialX blend mode");
    if(doc->hasAttribute("stratumOpacityCutoff")){
        const auto value=doc->getAttribute("stratumOpacityCutoff");
        const auto end=value.data()+value.size();
        const auto parsed=std::from_chars(value.data(),end,settings.cutoff);
        if(parsed.ec!=std::errc{}||parsed.ptr!=end||!std::isfinite(settings.cutoff)||settings.cutoff<0||settings.cutoff>1)
            throw std::invalid_argument("MaterialX mask cutoff must be between zero and one");
    }
    if(doc->hasAttribute("stratumTwoSided")){
        const auto value=doc->getAttribute("stratumTwoSided");
        if(value!="true"&&value!="false")throw std::invalid_argument("MaterialX two-sided setting must be true or false");
        settings.twoSided=value=="true";
    }
    return settings;
}
inline void maskedColor(std::string& source){
    // ShaderGen outputs premultiplied color for transparency. Surviving
    // cutout fragments write fully covered color and depth.
    const auto alpha=source.find("float outAlpha =");
    const auto colorStart=source.find(" = vec4(",alpha);
    const auto colorEnd=source.find(", outAlpha);",colorStart);
    if(alpha==source.npos||colorStart==source.npos||colorEnd==source.npos)
        throw std::runtime_error("MaterialX opacity output integration changed");
    const auto start=colorStart+std::string_view(" = vec4(").size();
    const auto alphaColor=source.substr(start,colorEnd-start);
    source.replace(start,colorEnd+std::string_view(", outAlpha);").size()-start,
        alphaColor+" / max(outAlpha, 1e-6), 1.0);");
}
}
