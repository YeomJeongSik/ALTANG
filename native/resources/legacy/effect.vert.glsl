#version 330 core
layout(location=0) in vec3 aPosition;
layout(location=1) in vec4 aColor;
layout(location=2) in vec2 aUV;
uniform mat4 uView, uProjection;
out vec3 vWorld;
out vec4 vColor;
out vec2 vUV;
void main(){vWorld=aPosition;vColor=aColor;vUV=aUV;gl_Position=uProjection*uView*vec4(aPosition,1.0);}
