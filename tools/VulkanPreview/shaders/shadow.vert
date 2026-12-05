#version 450
layout(location=0) in vec3 position;
layout(push_constant) uniform Shadow {mat4 vp;} shadow;
void main(){gl_Position=shadow.vp*vec4(position,1);}
