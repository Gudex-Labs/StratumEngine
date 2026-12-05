#version 450 core
in vec2 vUv;
layout(location=0) out vec4 outColor;
uniform mat4 uVP;
uniform vec3 uLight;
void main(){
    mat4 inv=uVP; // Inverse view-projection computed once on CPU.
    vec4 a=inv*vec4(vUv*2.0-1.0,-1,1), b=inv*vec4(vUv*2.0-1.0,1,1);
    vec3 ray=normalize(b.xyz/b.w-a.xyz/a.w);
    // Restrained daylight, no proprietary sky texture or atmosphere simulation.
    vec3 horizon=vec3(.43,.48,.51), zenith=vec3(.10,.21,.37);
    vec3 color=mix(horizon,zenith,pow(clamp(ray.z,0.0,1.0),.55));
    color=mix(color,vec3(.12,.13,.14),smoothstep(0.0,.65,-ray.z));
    float s=max(dot(ray,uLight),0.0);
    color+=vec3(1.0,.90,.73)*(.12*pow(s,32.0)+1.7*smoothstep(.9997,.99995,s));
    outColor=vec4(color,1);
}
