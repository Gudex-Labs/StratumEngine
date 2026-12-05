#version 450
layout(location=0) in vec4 tint;
layout(location=0) out vec4 pixel;
layout(push_constant) uniform Post {float exposure; int fxaa; int preview; int encode;} post;
void main(){
    // The shared overlay palette is authored in display space. On an sRGB
    // attachment the hardware encodes once; on UNORM pass through unchanged.
    vec3 c=clamp(tint.rgb,0,1);
    if(post.encode==0)c=mix(pow((c+.055)/1.055,vec3(2.4)),c/12.92,lessThanEqual(c,vec3(.04045)));
    pixel=vec4(c,tint.a);
}
