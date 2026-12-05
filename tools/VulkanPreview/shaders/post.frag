#version 450
layout(location=0) in vec2 vUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D uImage;
layout(push_constant) uniform Post {float exposure; int fxaa; int preview; int encode;} post;
#define uExposure post.exposure
#define uFxaa post.fxaa
#define uPreview post.preview
// Stage 07 reference transform: exposure and clipping, not filmic tone mapping.
vec3 mapColor(vec3 color) {
    // A malformed/custom shader must not propagate NaNs into the presentation target.
    color=mix(color,vec3(0.0),isnan(color));
    vec3 exposed=max(color,vec3(0))*exp2(uExposure);
    if(uPreview!=0){
        // Soft highlight shoulder, preserve midtones and channel ratios; not ACES.
        exposed=min(exposed,vec3(65504));
        float peak=max(exposed.r,max(exposed.g,exposed.b));
        if(peak>.65){float mapped=.65+.35*(1.0-exp(-(peak-.65)/.35));exposed*=mapped/peak;}
    }
    return clamp(exposed,0.0,1.0);
}
vec3 mapped(vec2 p) { return mapColor(texture(uImage,p).rgb); }
float luma(vec3 c) {
    // Perceptual contrast for edge detection, averaging remains linear.
    return dot(sqrt(max(c,vec3(0.0))),vec3(0.299,0.587,0.114));
}
void main() {
    vec4 src=texture(uImage,vUv);
    vec3 m=mapColor(src.rgb);
    if(uFxaa!=0) {
        vec2 px=1.0/vec2(textureSize(uImage,0));
        float nw=luma(mapped(vUv+px*vec2(-1,1)));
        float ne=luma(mapped(vUv+px*vec2(1,1)));
        float sw=luma(mapped(vUv+px*vec2(-1,-1)));
        float se=luma(mapped(vUv+px*vec2(1,-1)));
        float mid=luma(m);
        float lo=min(mid,min(min(nw,ne),min(sw,se)));
        float hi=max(mid,max(max(nw,ne),max(sw,se)));
        if(hi-lo>=max(0.035,hi*0.125)) {
            vec2 dir=vec2(-((nw+ne)-(sw+se)),(nw+sw)-(ne+se));
            float reduce=max((nw+ne+sw+se)*0.03125,1.0/128.0);
            dir=clamp(dir/(min(abs(dir.x),abs(dir.y))+reduce),vec2(-8),vec2(8))*px;
            vec3 a=0.5*(mapped(vUv-dir/6.0)+mapped(vUv+dir/6.0));
            vec3 b=0.5*a+0.25*(mapped(vUv-dir*0.5)+mapped(vUv+dir*0.5));
            float lb=luma(b);m=(lb<lo||lb>hi)?a:b;
        }
    }
    // GL_FRAMEBUFFER_SRGB handles the only LDR storage encoding.
    if(post.encode!=0) m=mix(1.055*pow(m,vec3(1.0/2.4))-0.055,12.92*m,lessThanEqual(m,vec3(0.0031308)));
    outColor=vec4(m,isnan(src.a)?1.0:clamp(src.a,0.0,1.0));
}
