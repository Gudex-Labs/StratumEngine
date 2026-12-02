#version 450 core
in vec2 vUv;
layout(location=0) out vec4 outColor;
uniform sampler2D uImage;
uniform int uEncode;
vec3 srgb(vec3 linearColor) {
    vec3 x=clamp(linearColor,0.0,1.0);
    return mix(1.055*pow(x,vec3(1.0/2.4))-0.055,12.92*x,lessThanEqual(x,vec3(0.0031308)));
}
void main() {
    vec4 color=texture(uImage,vUv);
    outColor=vec4(uEncode != 0 ? srgb(color.rgb) : color.rgb,color.a);
}
