#pragma once
#include <stratum/shader_graph.hpp>
#include <string_view>
namespace stratum::vkpreview::graph {
inline constexpr size_t capacity=64;
inline void replaceOnce(std::string& text,std::string_view from,std::string_view to){
    const auto at=text.find(from);
    if(at==std::string::npos||text.find(from,at+from.size())!=std::string::npos)throw std::runtime_error("Vulkan scene shader interface changed");
    text.replace(at,from.size(),to);
}
// Keep approved texture array/triplanar sampling and diagnostics. Optional PBR
// uses the same generated BRDF as OpenGL.
// The graph receives the already-sampled linear RGB, not an arbitrary sampler.
inline std::string body(const materials::shader::Program& program){
    materials::require(program.bindings.size()<=1,"Vulkan scene graph binding limit");
    using namespace materials::shader;
    return function_source(program,ShaderTarget::vulkan,SampleSource::sceneVulkan);
}
inline std::string fragment(std::string_view scene,std::string_view lighting,std::string_view generated){
    std::string source(scene);
    replaceOnce(source,"#extension GL_GOOGLE_include_directive : require\n#include \"lighting.glsl\"",lighting);
    replaceOnce(source,"void main() {",std::string(generated)+"\nvoid main() {");
    replaceOnce(source,"vec3 base=tint.rgb*tex;","vec3 base=tint.rgb*materialBaseColor(tex);");
    if(generated.find("struct StratumPbr")!=std::string_view::npos){
        replaceOnce(source,"    outputColor=vec4(linearColor,1.0);",R"GLSL(    if(matInfo.z<.5){
        vec3 pbrAmbient=light.gridOptions.w>.5?vec3(.24):ambient;
        vec3 pbrDaylight=light.gridOptions.w>.5?vec3(.68):daylight;
        linearColor=stratumPbrShade(base,materialPbr(tex),n,v,sun,h,pbrAmbient,pbrDaylight,visibility);
    }
    outputColor=vec4(linearColor,1.0);)GLSL");
    }
    return source;
}
}
