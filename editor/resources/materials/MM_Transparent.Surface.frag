#version 330 core
in vec3 v_World,v_Normal,v_Tangent;
in float v_Hand;
in vec2 v_UV;
uniform vec3 u_CameraPosition;
uniform float u_Time;
uniform vec2 u_Resolution;
uniform bool u_HasUV0,u_HasTangentFrame;
uniform vec4 m_4D4D5F5472616E73706172656E745F636F6C6F72;
vec3 safeNormal(vec3 v,vec3 fallback){float n=length(v);return n<0.000001?fallback:v/n;}
mat3 tangentFrame(){vec3 n=safeNormal(v_Normal,vec3(0,1,0));vec3 t=safeNormal(v_Tangent-n*dot(n,v_Tangent),vec3(1,0,0));return mat3(t,cross(n,t)*v_Hand,n);}
vec3 tangentWorld(vec3 n){return u_HasTangentFrame?safeNormal(tangentFrame()*n,safeNormal(v_Normal,vec3(0,1,0))):safeNormal(v_Normal,vec3(0,1,0));}
vec3 worldTangent(vec3 n){return u_HasTangentFrame?safeNormal(transpose(tangentFrame())*n,vec3(0,0,1)):vec3(0,0,1);}
float safeDivide(float a,float b){return a/(abs(b)<0.000001?(b<0.0?-0.000001:0.000001):b);}
float safePower(float a,float b){return a<0.0||(abs(a)<0.000001&&b<0.0)?0.0:pow(a,b);}
float safeNormalize(float a){return abs(a)<0.000001?0.0:sign(a);}
vec3 shadePBR(vec3 base,float metallic,float rough,vec3 normal,float ao,vec3 emission){
 vec3 n=tangentWorld(normal),v=safeNormal(u_CameraPosition-v_World,n),l=normalize(vec3(4,9,6)),h=safeNormal(v+l,n);
 float nv=max(dot(n,v),0.000001),nl=max(dot(n,l),0.0),nh=max(dot(n,h),0.0),hv=max(dot(h,v),0.0),r=clamp(rough,0.04,1.0),a=r*r,a2=a*a,d=a2/(3.14159265359*pow(nh*nh*(a2-1.0)+1.0,2.0));
 float k=(r+1.0)*(r+1.0)/8.0,g=(nv/(nv*(1.0-k)+k))*(nl/(nl*(1.0-k)+k));vec3 f0=mix(vec3(0.04),base,metallic),f=f0+(1.0-f0)*pow(1.0-hv,5.0);
 return base*0.18*ao+((1.0-f)*(1.0-metallic)*base/3.14159265359+d*g*f/(4.0*nv*max(nl,0.000001)))*nl*vec3(1.0,0.94,0.83)*2.0+emission;
}
vec2 safeDivide(vec2 a,vec2 b){return vec2(safeDivide(a.x,b.x),safeDivide(a.y,b.y));}
vec2 safePower(vec2 a,vec2 b){return vec2(safePower(a.x,b.x),safePower(a.y,b.y));}
vec2 safeNormalize(vec2 a){float n=length(a);return n<0.000001?vec2(0):a/n;}
vec3 safeDivide(vec3 a,vec3 b){return vec3(safeDivide(a.x,b.x),safeDivide(a.y,b.y),safeDivide(a.z,b.z));}
vec3 safePower(vec3 a,vec3 b){return vec3(safePower(a.x,b.x),safePower(a.y,b.y),safePower(a.z,b.z));}
vec3 safeNormalize(vec3 a){float n=length(a);return n<0.000001?vec3(0):a/n;}
vec4 safeDivide(vec4 a,vec4 b){return vec4(safeDivide(a.x,b.x),safeDivide(a.y,b.y),safeDivide(a.z,b.z),safeDivide(a.w,b.w));}
vec4 safePower(vec4 a,vec4 b){return vec4(safePower(a.x,b.x),safePower(a.y,b.y),safePower(a.z,b.z),safePower(a.w,b.w));}
vec4 safeNormalize(vec4 a){float n=length(a);return n<0.000001?vec4(0):a/n;}
layout(location=0) out vec4 o_Color;
void main(){
vec4 v0=m_4D4D5F5472616E73706172656E745F636F6C6F72;
float v1=0.44999998807907104;
vec3 v2=v0.xyz;
float graphAlpha=clamp(v1,0.0,1.0);
o_Color=vec4(clamp(v2,0.0,1.0),graphAlpha);
}