#version 450
#extension GL_GOOGLE_include_directive : require
#include "lighting.glsl"
layout(location=0) in vec2 vUv;
layout(location=0) out vec4 outColor;
void main(){
    vec4 a=light.inverseVp*vec4(vUv*2-1,0,1),b=light.inverseVp*vec4(vUv*2-1,1,1);
    vec3 ray=normalize(b.xyz/b.w-a.xyz/a.w);
    vec3 color=mix(vec3(.43,.48,.51),vec3(.10,.21,.37),pow(clamp(ray.z,0,1),.55));
    color=mix(color,vec3(.12,.13,.14),smoothstep(0,.65,-ray.z));
    float s=max(dot(ray,light.sunGrid.xyz),0);color+=vec3(1,.90,.73)*(.12*pow(s,32)+1.7*smoothstep(.9997,.99995,s));
    outColor=vec4(color,1);
}
