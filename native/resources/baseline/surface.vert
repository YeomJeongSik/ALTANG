#version 330 core
layout(location=0) in vec3 aPosition;
layout(location=1) in vec3 aNormal;
uniform mat4 uMVP;
uniform mat3 uNormal;
out vec3 vNormal;
void main(){gl_Position=uMVP*vec4(aPosition,1);vNormal=uNormal*aNormal;}
