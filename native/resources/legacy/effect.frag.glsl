#version 330 core
in vec3 vWorld;
in vec4 vColor;
in vec2 vUV;
uniform bool uClipField, uUseAtlas;
uniform sampler2D uAtlas;
layout(location=0) out vec4 outColor;
void main(){
    if(uClipField&&(abs(vWorld.x)>4.32||abs(vWorld.z)>2.52))discard;
    vec4 color=vColor;
    if(uUseAtlas)color.a*=texture(uAtlas,vUV).a;
    if(color.a<0.008)discard;
    outColor=color;
}
