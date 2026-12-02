#version 450 core
layout(location=0) in vec3 aPosition;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUv;
layout(location=3) in vec4 aColor;
uniform mat4 uViewProjection;
uniform mat4 uModel;
uniform mat3 uNormal;
uniform int uHasColor;
out vec3 vWorld;
out vec3 vNormal;
out vec2 vUv;
out vec4 vColor;
void main() {
    vec4 p = uModel * vec4(aPosition,1.0);
    vWorld = p.xyz;
    vNormal = uNormal * aNormal;
    vUv = aUv;
    vColor = uHasColor != 0 ? aColor : vec4(1.0);
    gl_Position = uViewProjection * p;
}
