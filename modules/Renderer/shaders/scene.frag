#version 450 core
in vec3 vWorld;
in vec3 vNormal;
in vec2 vUv;
in vec4 vColor;
layout(location=0) out vec4 outColor;
uniform sampler2D uTexture;
uniform int uTextured;
uniform int uWorldMapping;
uniform int uLit;
uniform vec4 uTint;
uniform vec3 uEye;
uniform vec3 uLight;
uniform float uSpecular;
uniform float uShininess;
uniform int uPreview,uShadowEnabled;
uniform int uCascadeCount;
uniform mat4 uCascadeVP[3];
uniform vec4 uCascadeParams[3];
uniform vec3 uShadowForward;
uniform sampler2D uShadowDepth,uShadowDepth2,uShadowDepth3;
float depthAt(int c,vec2 uv){
    if(c==0)return texture(uShadowDepth,uv).r;
    if(c==1)return texture(uShadowDepth2,uv).r;
    return texture(uShadowDepth3,uv).r;
}
float sampleCascade(int c,float ndl){
    vec4 clip=uCascadeVP[c]*vec4(vWorld,1.0);
    vec3 p=clip.xyz/clip.w*.5+.5;
    if(any(lessThan(p,vec3(0)))||any(greaterThan(p,vec3(1))))return 1.0;
    vec2 texel=1.0/vec2(textureSize(uShadowDepth,0));
    float slope=sqrt(max(1.0-ndl*ndl,0.0))/max(ndl,.2);
    float bias=.000035+1.5*uCascadeParams[c].z/uCascadeParams[c].w*min(slope,4.0);
    float visibility=0.0;
    for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x)
        visibility+=p.z-bias<=depthAt(c,p.xy+vec2(x,y)*texel)?1.0:0.0;
    return visibility/9.0;
}
float sunVisibility(vec3 n,float ndl){
    if(uShadowEnabled==0||uCascadeCount==0||ndl<=0.0)return 1.0;
    float depth=dot(vWorld-uEye,uShadowForward);
    int c=0;
    if(uCascadeCount>1&&depth>uCascadeParams[0].x)c=1;
    if(uCascadeCount>2&&depth>uCascadeParams[1].x)c=2;
    float visibility=sampleCascade(c,ndl);
    float blend=smoothstep(uCascadeParams[c].y,uCascadeParams[c].x,depth);
    if(c+1<uCascadeCount)return blend>0.0?mix(visibility,sampleCascade(c+1,ndl),blend):visibility;
    return mix(visibility,1.0,blend);
}
vec3 surfaceAlbedo(vec3 n){
    // World triplanar mapping, one tile per 2 metres. Stable under nonuniform scale.
    vec3 w=pow(abs(n),vec3(8.0));w/=max(w.x+w.y+w.z,1e-6);
    vec3 p=vWorld/200.0;
    return texture(uTexture,p.yz).rgb*w.x+texture(uTexture,p.xz).rgb*w.y+texture(uTexture,p.xy).rgb*w.z;
}
void main() {
    // Diagnostic scene values in linear color, before the common sRGB output.
    if (uLit == 2) { outColor = vec4(normalize(vNormal)*0.5+0.5,1.0); return; }
    if (uLit == 3) {
        float depth = gl_FragCoord.w == 1.0 ? gl_FragCoord.z : clamp((1.0/gl_FragCoord.w-5.0)/8495.0,0.0,1.0);
        outColor = vec4(vec3(depth),1.0); return;
    }

    vec4 base = uTint * vColor * (uTextured != 0 ? (uWorldMapping!=0?vec4(surfaceAlbedo(normalize(vNormal)),1.0):texture(uTexture,vUv)) : vec4(1.0));
    if (uLit == 0) {
        outColor = base;
        return;
    }
    vec3 n = vNormal * inversesqrt(max(dot(vNormal,vNormal),1e-20));
    vec3 towardEye = uEye - vWorld;
    vec3 v = towardEye * inversesqrt(max(dot(towardEye,towardEye),1e-20));
    vec3 halfAngle = uLight + v;
    vec3 h = halfAngle * inversesqrt(max(dot(halfAngle,halfAngle),1e-20));
    float diffuse = max(dot(n,uLight),0.0);
    float highlight = diffuse > 0.0 ? uSpecular * pow(max(dot(n,h),0.0),uShininess) : 0.0;
    if(uPreview!=0){
        // Source-era diffuse + subtle phong. Ambient hemisphere approximates sky/bounce,
        // not baked radiosity or a physically based IBL solution.
        vec3 ambient=mix(vec3(.16,.15,.14),vec3(.32,.37,.43),clamp(n.z*.5+.5,0.0,1.0));
        vec3 daylight=vec3(1.0,.91,.79)*.82;
        float visibility=sunVisibility(n,diffuse);
        outColor=vec4(base.rgb*(ambient+daylight*diffuse*visibility)+daylight*highlight*.45*visibility,base.a);
    }else outColor=vec4(base.rgb*(0.24+0.68*diffuse)+vec3(highlight),base.a);
}
