#version 330 core
layout(location=0) in vec3 aPosition;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUV;
layout(location=3) in vec4 aTangent;
uniform mat4 uModel, uView, uProjection, uLightViewProjection;
uniform mat3 uNormalMatrix;
out vec3 vWorld, vNormal, vTangent;
out float vHandedness;
out vec2 vUV;
out vec4 vShadow;
void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vWorld = world.xyz;
    vNormal = normalize(uNormalMatrix * aNormal);
    vTangent = normalize(mat3(uModel) * aTangent.xyz);
    vHandedness = aTangent.w;
    vUV = aUV;
    vShadow = uLightViewProjection * world;
    gl_Position = uProjection * uView * world;
}
