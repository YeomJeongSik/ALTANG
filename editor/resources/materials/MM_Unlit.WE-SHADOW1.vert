#version 330 core
layout(location=0) in vec3 a_Position;
layout(location=1) in vec3 a_Normal;
layout(location=2) in vec2 a_UV0;
layout(location=3) in vec4 a_Tangent;
uniform mat4 u_Model,u_View,u_Projection,u_LightViewProjection;
uniform mat3 u_NormalMatrix;
uniform float u_ModelParity;
out vec3 v_World,v_Normal,v_Tangent;
out float v_Hand;
out vec2 v_UV;
void main(){vec4 world=u_Model*vec4(a_Position,1.0);v_World=world.xyz;v_Normal=u_NormalMatrix*a_Normal;v_Tangent=mat3(u_Model)*a_Tangent.xyz;v_Hand=a_Tangent.w*u_ModelParity;v_UV=a_UV0;gl_Position=u_LightViewProjection*world;}