#version 330 core
in vec2 vUV;
uniform sampler2D uSceneColor;
layout(location=0) out vec4 outColor;
vec3 linearToSRGB(vec3 c){return mix(12.92*c,1.055*pow(max(c,vec3(0.0)),vec3(1.0/2.4))-0.055,step(vec3(0.0031308),c));}
void main(){outColor=vec4(linearToSRGB(texture(uSceneColor,vUV).rgb),1.0);}
