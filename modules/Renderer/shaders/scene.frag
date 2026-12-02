#version 450 core
in vec3 vWorld;
in vec3 vNormal;
in vec2 vUv;
in vec4 vColor;
layout(location=0) out vec4 outColor;
uniform sampler2D uTexture;
uniform int uTextured;
uniform int uLit;
uniform vec4 uTint;
uniform vec3 uEye;
uniform vec3 uLight;
uniform float uSpecular;
uniform float uShininess;
void main() {
    vec4 base = uTint * vColor * (uTextured != 0 ? texture(uTexture, vUv) : vec4(1.0));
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
    outColor = vec4(base.rgb * (0.24 + 0.68 * diffuse) + vec3(highlight),base.a);
}
