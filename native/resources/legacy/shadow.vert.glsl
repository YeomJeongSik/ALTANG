#version 330 core
layout(location=0) in vec3 aPosition;
layout(location=4) in mat4 aInstanceModel;
uniform mat4 uModel, uLightViewProjection;
uniform bool uInstanced;
void main(){mat4 model=uInstanced?aInstanceModel:uModel;gl_Position=uLightViewProjection*model*vec4(aPosition,1.0);}
