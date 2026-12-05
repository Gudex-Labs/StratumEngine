#version 450
#extension GL_GOOGLE_include_directive : require
#include "lighting.glsl"
layout(set=0,binding=2) uniform sampler2DArray shadowDepth;
layout(push_constant) uniform Camera { mat4 viewProjection; uint useTexture; } camera;
layout(set=0,binding=0) uniform sampler2DArray albedo;
layout(location=0) in vec3 worldNormal;
layout(location=1) in vec4 tint;
layout(location=2) in vec3 worldPosition;
layout(location=3) in vec2 texCoord;
layout(location=4) flat in vec3 matInfo;
layout(location=5) flat in vec2 phongInfo;
layout(location=0) out vec4 outputColor;
float sampleCascade(int c,float ndl){
    vec4 q=light.lightVp[c]*vec4(worldPosition,1);vec3 p=q.xyz/q.w;p.xy=p.xy*.5+.5;
    if(any(lessThan(p,vec3(0)))||any(greaterThan(p,vec3(1))))return 1;
    vec2 texel=1.0/vec2(textureSize(shadowDepth,0).xy);
    float slope=sqrt(max(1-ndl*ndl,0))/max(ndl,.2);
    float bias=.000035+1.5*light.params[c].z/light.params[c].w*min(slope,4);
    float visibility=0;for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x)visibility+=p.z-bias<=textureLod(shadowDepth,vec3(p.xy+vec2(x,y)*texel,float(c)),0).r?1:0;
    return visibility/9;
}
float sunVisibility(float ndl){
    if(light.eyeShadow.w<.5||ndl<=0)return 1;
    float depth=dot(worldPosition-light.eyeShadow.xyz,light.forwardSky.xyz);
    int c=depth>light.params[1].x?2:depth>light.params[0].x?1:0;
    float v=sampleCascade(c,ndl),blend=smoothstep(light.params[c].y,light.params[c].x,depth);
    if(c<2)return blend>0?mix(v,sampleCascade(c+1,ndl),blend):v;
    return mix(v,1,blend);
}
void main() {
    // Diagnostic scene values in linear color, before the common sRGB output.
    if (matInfo.z == 2.0) { outputColor = vec4(normalize(worldNormal)*0.5+0.5,1.0); return; }
    if (matInfo.z == 3.0) {
        float depth = gl_FragCoord.w == 1.0 ? gl_FragCoord.z : clamp((1.0/gl_FragCoord.w-5.0)/8495.0,0.0,1.0);
        outputColor = vec4(vec3(depth),1.0); return;
    }

    vec3 n=normalize(worldNormal);
    vec3 sun=light.sunGrid.xyz;
    vec3 ambient=mix(vec3(.16,.15,.14),vec3(.32,.37,.43),n.z*0.5+0.5);
    float ndl=max(dot(n,sun),0.0);
    float visibility=sunVisibility(ndl);
    vec3 daylight=vec3(1,.91,.79)*.82;
    vec3 diffuse=daylight*ndl*visibility;
    vec3 towardEye=light.eyeShadow.xyz-worldPosition;
    vec3 v=towardEye*inversesqrt(max(dot(towardEye,towardEye),1e-20));
    vec3 halfAngle=sun+v;vec3 h=halfAngle*inversesqrt(max(dot(halfAngle,halfAngle),1e-20));
    float highlight=ndl>0?max(phongInfo.x,0)*pow(max(dot(n,h),0),max(phongInfo.y,1)):0;

    vec3 tex=vec3(1.0);
    if(camera.useTexture!=0u && matInfo.x>0.5){
        if(matInfo.y>0.5){vec3 w=pow(abs(n),vec3(8));w/=max(dot(w,vec3(1)),0.00001);
            vec3 p=worldPosition/200.0;
            tex=texture(albedo,vec3(p.yz,matInfo.x)).rgb*w.x+texture(albedo,vec3(p.xz,matInfo.x)).rgb*w.y+texture(albedo,vec3(p.xy,matInfo.x)).rgb*w.z;
        } else tex=texture(albedo,vec3(texCoord,matInfo.x)).rgb;
    }
    vec3 base=tint.rgb*tex;
    vec3 linearColor=matInfo.z>0.5?base:base*(ambient+diffuse)+daylight*highlight*.45*visibility;
    if(light.gridOptions.w>.5&&matInfo.z<.5)linearColor=base*(.24+.68*ndl)+vec3(highlight);
    outputColor=vec4(linearColor,1.0);
}
