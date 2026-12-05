#version 450
layout(push_constant) uniform Camera { mat4 viewProjection; uint useTexture; } camera;
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 color;
layout(location=3) in vec2 uv;
layout(location=4) in vec3 material;
layout(location=5) in vec2 phong;
layout(location=0) out vec3 worldNormal;
layout(location=1) out vec4 tint;
layout(location=2) out vec3 worldPosition;
layout(location=3) out vec2 texCoord;
layout(location=4) flat out vec3 matInfo;
layout(location=5) flat out vec2 phongInfo;
void main() {
    gl_Position=camera.viewProjection*vec4(position,1.0);
    worldNormal=normal; tint=color; worldPosition=position; texCoord=uv; matInfo=material; phongInfo=phong;
}
