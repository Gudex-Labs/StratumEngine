#version 450 core
uniform mat4 uVP;
out vec4 vNear;
out vec4 vFar;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    mat4 invVP = inverse(uVP);
    vNear = invVP * vec4(p, -1.0, 1.0);
    vFar = invVP * vec4(p, 1.0, 1.0);
    gl_Position = vec4(p, 0.0, 1.0);
}
