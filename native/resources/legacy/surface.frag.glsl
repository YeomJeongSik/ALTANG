#version 330 core
in vec3 vWorld, vNormal, vTangent;
in float vHandedness;
in vec2 vUV;
in vec4 vShadow;
uniform vec4 uBaseColor;
uniform vec3 uCameraPosition, uLightDirection, uLightColor, uEmissive;
uniform float uSpecularStrength, uShininess, uReflectionStrength, uNormalScale;
uniform bool uUseNormalMap, uShadowEnabled, uWood;
uniform sampler2D uBaseColorMap, uNormalMap;
uniform sampler2DShadow uShadowMap;
uniform int uDebugMode, uDebugMipCount, uTextureQuality, uLightCount;
uniform float uMipBias;
uniform vec3 uDebugColor, uWireColor;
layout(location=0) out vec4 outColor;
vec3 debugPalette(float level){
    vec3 colors[15]=vec3[15](vec3(0.0202886,0.2422811,1.0000000),vec3(0.0395462,0.6938718,0.2232280),vec3(0.8879231,0.7230551,0.0544803),vec3(1.0000000,0.3139887,0.0497066),vec3(0.8549926,0.0648033,0.1412633),vec3(0.5088813,0.1169707,0.8631572),vec3(0.0544803,0.8069523,0.9046612),vec3(0.5840784,0.8713671,0.0722719),vec3(1.0000000,0.1274377,0.5711248),vec3(0.6583748,0.3467041,0.1247718),vec3(0.2663556,0.3277781,1.0000000),vec3(0.0060488,0.2541521,0.2195262),vec3(0.2663556,0.0595112,0.0168074),vec3(0.3005438,0.1169707,0.1119324),vec3(0.9301109,0.9301109,0.9301109));
    return colors[int(clamp(floor(level+.5),0.0,14.0))];
}
void main() {
    if(uDebugMode==1){outColor=vec4(uDebugColor,1.0);return;}
    if(uDebugMode==2){
        if(uDebugMipCount<1){outColor=vec4(vec3(.1845,.2122,.2747),1.0);return;}
        vec2 texels=vUV*vec2(textureSize(uBaseColorMap,0));
        float footprint=max(length(dFdx(texels)),length(dFdy(texels)));
        float level=clamp(log2(max(footprint,1.0))+uMipBias,0.0,float(uDebugMipCount-1));
        outColor=vec4(debugPalette(level),1.0);return;
    }
    // Light complexity counts affecting direct lights, not brightness or shadow taps.
    if(uDebugMode==4){
        vec3 colors[6]=vec3[6](vec3(0.0),vec3(0.0,.21586,0.0),vec3(.21586,.21586,0.0),vec3(1.0,.21586,0.0),vec3(1.0,.05127,0.0),vec3(1.0,0.0,0.0));
        outColor=vec4(colors[clamp(uLightCount,0,5)],1.0);return;
    }
    if(uDebugMode==5){outColor=vec4(uWireColor,1.0);return;}
    vec3 n = normalize(vNormal);
    if (uUseNormalMap) {
        vec3 t = normalize(vTangent - n * dot(n, vTangent));
        vec3 b = cross(n, t) * vHandedness;
        vec3 mapN = texture(uNormalMap, vUV).xyz * 2.0 - 1.0;
        mapN.xy *= uNormalScale;
        n = normalize(mat3(t, b, n) * mapN);
    }
    vec3 albedo = uBaseColor.rgb * texture(uBaseColorMap, vUV, uMipBias).rgb;
    if (uWood) {
        float grain = uTextureQuality==0 ? 0.0 : sin(vWorld.z * (uTextureQuality==2?54.0:32.0) + (uTextureQuality==2?sin(vWorld.x * 4.0) * 2.5:0.0));
        float plank = uTextureQuality==0 ? 1.0 : smoothstep(0.0, 0.035, abs(fract(vWorld.x * 1.6) - 0.5));
        albedo *= (0.90 + 0.08 * grain) * mix(0.73, 1.0, plank);
    }
    if(uDebugMode==3){outColor=vec4(albedo,uBaseColor.a);return;}
    vec3 l = normalize(-uLightDirection), v = normalize(uCameraPosition - vWorld);
    float diffuse = max(dot(n, l), 0.0), shadow = 1.0;
    vec3 p = vShadow.xyz / vShadow.w * 0.5 + 0.5;
    if (uShadowEnabled && p.z > 0.0 && p.z < 1.0 && all(greaterThanEqual(p.xy, vec2(0.0))) && all(lessThanEqual(p.xy, vec2(1.0)))) {
        float bias = max(0.0003, 0.0012 * (1.0 - diffuse));
        vec2 stepUV = 1.0 / vec2(textureSize(uShadowMap, 0));
        shadow = 0.0;
        for (int x=-1; x<=1; x++) for (int y=-1; y<=1; y++) {
            float weight = float(2-abs(x)) * float(2-abs(y));
            shadow += weight * texture(uShadowMap, vec3(p.xy + vec2(float(x),float(y)) * stepUV * 1.25, p.z - bias));
        }
        shadow /= 16.0;
    }
    vec3 ambient = mix(vec3(0.29,0.31,0.30), vec3(0.51,0.56,0.61), n.y * 0.5 + 0.5);
    float spec = pow(max(dot(n, normalize(l+v)), 0.0), uShininess) * uSpecularStrength * shadow;
    float fresnel = pow(1.0 - max(dot(n,v),0.0), 5.0) * uReflectionStrength;
    vec3 environment = mix(vec3(0.13,0.18,0.14),vec3(0.65,0.75,0.84),clamp(reflect(-v,n).y * 0.5 + 0.5,0.0,1.0));
    outColor = vec4(clamp(albedo * (ambient + diffuse * shadow * uLightColor * 0.66) + spec * uLightColor + fresnel * environment + uEmissive,0.0,1.0),uBaseColor.a);
}
