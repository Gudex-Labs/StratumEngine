#version 450 core
layout(location=0) in vec3 aPosition;
uniform mat4 uVP,uModel;
void main(){gl_Position=uVP*uModel*vec4(aPosition,1.0);}
