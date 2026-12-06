#pragma once
#include <stdexcept>
#include <string>
#include <string_view>

namespace stratum::materials::mxasset {
inline void addCascadeShadows(std::string& fragment,bool vulkan){
    // The pinned ShaderGen light loop is the only integration point. Keep the
    // graph, BSDF, emission and environment lighting as generated upstream.
    const auto helper=fragment.find("void sampleLightSource(");
    const auto call=fragment.find("sampleLightSource(u_lightData[activeLightIndex], ",helper);
    const auto end=fragment.find(", lightShader);",call);
    if(helper==std::string::npos||call==std::string::npos||end==std::string::npos)
        throw std::runtime_error("MaterialX directional light integration changed");
    const auto start=call+std::string_view("sampleLightSource(u_lightData[activeLightIndex], ").size();
    const auto position=fragment.substr(start,end-start);
    fragment.insert(end+std::string_view(", lightShader);").size(),
        "\n        lightShader.intensity *= stratumSunVisibility("+position+", lightShader.direction);");

    std::string code=vulkan?R"GLSL(
layout(std140,set=1,binding=1) uniform Lighting {
    mat4 vp; mat4 inverseVp; mat4 lightVp[3]; vec4 params[3];
    vec4 eyeShadow; vec4 forwardSky; vec4 sunGrid; vec4 gridOptions; vec4 gridDisplay;
} stratumLighting;
layout(set=1,binding=2) uniform sampler2DArray stratumShadowDepth;
#define STRATUM_LIGHT_VP stratumLighting.lightVp
#define STRATUM_CASCADE_PARAMS stratumLighting.params
#define STRATUM_CASCADE_COUNT (stratumLighting.eyeShadow.w > 0.5 ? 3 : 0)
#define STRATUM_EYE stratumLighting.eyeShadow.xyz
#define STRATUM_FORWARD stratumLighting.forwardSky.xyz
vec3 stratumShadowUV(vec4 clip) { vec3 p=clip.xyz/clip.w; return vec3(p.xy*.5+.5,p.z); }
vec2 stratumShadowTexel() { return 1.0/vec2(textureSize(stratumShadowDepth,0).xy); }
float stratumDepthAt(int cascade,vec2 uv) { return textureLod(stratumShadowDepth,vec3(uv,float(cascade)),0.0).r; }
)GLSL":R"GLSL(
uniform int uCascadeCount;
uniform mat4 uCascadeVP[3];
uniform vec4 uCascadeParams[3];
uniform vec3 uShadowForward;
uniform sampler2D uShadowDepth, uShadowDepth2, uShadowDepth3;
#define STRATUM_LIGHT_VP uCascadeVP
#define STRATUM_CASCADE_PARAMS uCascadeParams
#define STRATUM_CASCADE_COUNT uCascadeCount
#define STRATUM_EYE u_viewPosition
#define STRATUM_FORWARD uShadowForward
vec3 stratumShadowUV(vec4 clip) { return clip.xyz/clip.w*.5+.5; }
vec2 stratumShadowTexel() { return 1.0/vec2(textureSize(uShadowDepth,0)); }
float stratumDepthAt(int cascade,vec2 uv) {
    if(cascade==0)return textureLod(uShadowDepth,uv,0.0).r;
    if(cascade==1)return textureLod(uShadowDepth2,uv,0.0).r;
    return textureLod(uShadowDepth3,uv,0.0).r;
}
)GLSL";
    code+=R"GLSL(
float stratumSampleCascade(int cascade,vec3 position,float slope) {
    vec3 p=stratumShadowUV(STRATUM_LIGHT_VP[cascade]*vec4(position,1.0));
    if(any(lessThan(p,vec3(0)))||any(greaterThan(p,vec3(1))))return 1.0;
    vec2 texel=stratumShadowTexel();
    vec4 params=STRATUM_CASCADE_PARAMS[cascade];
    float bias=.000035+1.5*params.z/params.w*min(slope,4.0);
    float visible=0.0;
    for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x)
        visible+=p.z-bias<=stratumDepthAt(cascade,p.xy+vec2(x,y)*texel)?1.0:0.0;
    return visible/9.0;
}
float stratumSunVisibility(vec3 position,vec3 direction) {
    int count=STRATUM_CASCADE_COUNT;
    if(count==0)return 1.0;
    vec3 normal=cross(dFdx(position),dFdy(position));
    float ndl=clamp(abs(dot(normal,normalize(direction)))*inversesqrt(max(dot(normal,normal),1e-20)),0.0,1.0);
    float slope=sqrt(max(1.0-ndl*ndl,0.0))/max(ndl,.2);
    float depth=dot(position-STRATUM_EYE,STRATUM_FORWARD);
    int cascade=count>2&&depth>STRATUM_CASCADE_PARAMS[1].x?2:count>1&&depth>STRATUM_CASCADE_PARAMS[0].x?1:0;
    float visible=stratumSampleCascade(cascade,position,slope);
    vec4 split=STRATUM_CASCADE_PARAMS[cascade];
    float blend=smoothstep(split.y,split.x,depth);
    if(blend<=0.0)return visible;
    return mix(visible,cascade+1<count?stratumSampleCascade(cascade+1,position,slope):1.0,blend);
}
)GLSL";
    fragment.insert(helper,"\n#ifndef STRATUM_MASK_SHADOW_PASS\n"+code+
        "\n#else\nfloat stratumSunVisibility(vec3 position,vec3 direction) { return 1.0; }\n#endif\n");
}
}
