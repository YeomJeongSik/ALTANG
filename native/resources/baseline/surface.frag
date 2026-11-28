#version 330 core
in vec3 vNormal;
uniform vec3 uColor;
uniform bool uLit;
out vec4 color;
void main(){float light=uLit?0.35+0.65*max(dot(normalize(vNormal),normalize(vec3(4,9,6))),0):1;color=vec4(uColor*light,1);}
