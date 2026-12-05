#pragma once
#include <stratum/shader_graph.hpp>
namespace stratum::materials::shader {
// The native scene shader owns lighting, shadowing, diagnostics and color management.
// Graph v1 has at most one sample; connected PBR pins opt into the shared BRDF.
inline std::string scene_fragment(const Program& p,std::string_view scene){
    require(p.bindings.size()<=1,"Scene graph requires more than one texture binding");
    const auto body=function_source(p,ShaderTarget::openGL,SampleSource::sceneOpenGL);
    std::string result(scene);
    constexpr std::string_view main="void main() {";
    constexpr std::string_view base="vec4 base = uTint * vColor * (uTextured != 0 ? (uWorldMapping!=0?vec4(surfaceAlbedo(normalize(vNormal)),1.0):texture(uTexture,vUv)) : vec4(1.0));";
    auto pos=result.find(base);require(pos!=std::string::npos&&result.find(base,pos+base.size())==std::string::npos,"Scene shader base-color interface changed");
    result.replace(pos,base.size(),"vec4 base = uTint * vColor * vec4(materialBaseColor(vUv),1.0);");
    pos=result.find(main);require(pos!=std::string::npos&&result.find(main,pos+main.size())==std::string::npos,"Scene shader main interface changed");
    result.insert(pos,"vec3 graphSample(vec2 uv) { return uTextured != 0 ? (uWorldMapping != 0 ? surfaceAlbedo(normalize(vNormal)) : texture(uTexture,uv).rgb) : vec3(1.0); }\n"+body);
    if(!p.surfaceOutputs.empty()){
        constexpr std::string_view legacy="    if(uPreview!=0){";
        pos=result.find(legacy);require(pos!=std::string::npos&&result.find(legacy,pos+legacy.size())==std::string::npos,"Scene shader lighting interface changed");
        result.insert(pos,R"GLSL(    vec3 ambient=uPreview!=0?mix(vec3(.16,.15,.14),vec3(.32,.37,.43),clamp(n.z*.5+.5,0.0,1.0)):vec3(.24);
    vec3 daylight=uPreview!=0?vec3(1,.91,.79)*.82:vec3(.68);
    outColor=vec4(stratumPbrShade(base.rgb,materialPbr(vUv),n,v,uLight,h,ambient,daylight,sunVisibility(n,diffuse)),base.a);
    return;
)GLSL");
    }
    return result;
}
}
