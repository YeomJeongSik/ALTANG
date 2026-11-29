#version 330 core
in vec3 v_World,v_Normal,v_Tangent;
in float v_Hand;
in vec2 v_UV;
uniform vec3 u_CameraPosition;
uniform float u_Time;
uniform vec2 u_Resolution;
uniform bool u_HasUV0,u_HasTangentFrame;
uniform float u_TextureLODBias;
uniform mat4 u_LightViewProjection;
uniform sampler2DShadow u_ShadowMap;
uniform bool u_ShadowEnabled;
uniform vec2 u_ShadowTexel;
uniform float m_4D4D5F5374616E646172645042525F616F;
uniform sampler2D m_4D4D5F5374616E646172645042525F616F5F6D6170;
uniform sampler2D m_4D4D5F5374616E646172645042525F626173655F6D6170;
uniform vec4 m_4D4D5F5374616E646172645042525F636F6C6F72;
uniform vec4 m_4D4D5F5374616E646172645042525F656D697373697665;
uniform sampler2D m_4D4D5F5374616E646172645042525F656D6973736976655F6D6170;
uniform bool m_4D4D5F5374616E646172645042525F677265656E5F666C6970;
uniform float m_4D4D5F5374616E646172645042525F6865696768745F62696173;
uniform sampler2D m_4D4D5F5374616E646172645042525F6865696768745F6D6170;
uniform float m_4D4D5F5374616E646172645042525F6865696768745F7363616C65;
uniform float m_4D4D5F5374616E646172645042525F6D6574616C6C6963;
uniform sampler2D m_4D4D5F5374616E646172645042525F6D6574616C6C69635F6D6170;
uniform sampler2D m_4D4D5F5374616E646172645042525F6E6F726D616C5F6D6170;
uniform float m_4D4D5F5374616E646172645042525F6E6F726D616C5F737472656E677468;
uniform vec2 m_4D4D5F5374616E646172645042525F6F6666736574;
uniform float m_4D4D5F5374616E646172645042525F726F7567686E657373;
uniform sampler2D m_4D4D5F5374616E646172645042525F726F7567686E6573735F6D6170;
uniform vec2 m_4D4D5F5374616E646172645042525F74696C696E67;
uniform vec3 u_AmbientColor;
uniform vec3 u_DirectionalDirection;
uniform vec3 u_DirectionalColor;
uniform vec3 u_PointPosition0;
uniform vec3 u_PointColor0;
uniform float u_PointRange0;
uniform vec3 u_PointPosition1;
uniform vec3 u_PointColor1;
uniform float u_PointRange1;
uniform vec3 u_PointPosition2;
uniform vec3 u_PointColor2;
uniform float u_PointRange2;
uniform vec3 u_PointPosition3;
uniform vec3 u_PointColor3;
uniform float u_PointRange3;
vec3 safeNormal(vec3 v,vec3 fallback){float n=length(v);return n<0.000001?fallback:v/n;}
mat3 tangentFrame(){vec3 n=safeNormal(v_Normal,vec3(0,1,0));vec3 t=safeNormal(v_Tangent-n*dot(n,v_Tangent),vec3(1,0,0));return mat3(t,cross(n,t)*v_Hand,n);}
vec3 tangentWorld(vec3 n){return u_HasTangentFrame?safeNormal(tangentFrame()*n,safeNormal(v_Normal,vec3(0,1,0))):safeNormal(v_Normal,vec3(0,1,0));}
vec3 worldTangent(vec3 n){return u_HasTangentFrame?safeNormal(transpose(tangentFrame())*n,vec3(0,0,1)):vec3(0,0,1);}
float safeDivide(float a,float b){return a/(abs(b)<0.000001?(b<0.0?-0.000001:0.000001):b);}
float safePower(float a,float b){return a<0.0||(abs(a)<0.000001&&b<0.0)?0.0:pow(a,b);}
float shadowVisibility(vec3 n,vec3 l){if(!u_ShadowEnabled)return 1.0;vec4 q=u_LightViewProjection*vec4(v_World,1.0);if(q.w<=0.0)return 1.0;vec3 p=q.xyz/q.w*0.5+0.5;if(any(lessThan(p,vec3(0)))||any(greaterThan(p,vec3(1))))return 1.0;float result=0.0,bias=max(0.00035,0.0015*(1.0-max(dot(n,l),0.0)));for(int x=-1;x<=1;x++)for(int y=-1;y<=1;y++)result+=float(2-abs(x))*float(2-abs(y))*texture(u_ShadowMap,vec3(p.xy+vec2(x,y)*u_ShadowTexel*1.25,p.z-bias));return result/16.0;}
float safeNormalize(float a){return abs(a)<0.000001?0.0:sign(a);}
vec3 brdf(vec3 base,float metallic,float rough,vec3 n,vec3 v,vec3 l,vec3 radiance){
 vec3 h=safeNormal(v+l,n);float nv=max(dot(n,v),0.000001),nl=max(dot(n,l),0.0),nh=max(dot(n,h),0.0),hv=max(dot(h,v),0.0),r=clamp(rough,0.04,1.0),a=r*r,a2=a*a,d=a2/(3.14159265359*pow(nh*nh*(a2-1.0)+1.0,2.0));
 float k=(r+1.0)*(r+1.0)/8.0,g=(nv/(nv*(1.0-k)+k))*(nl/(nl*(1.0-k)+k));vec3 f0=mix(vec3(0.04),base,metallic),f=f0+(1.0-f0)*pow(1.0-hv,5.0);
 return ((1.0-f)*(1.0-metallic)*base/3.14159265359+d*g*f/(4.0*nv*max(nl,0.000001)))*nl*radiance;
}
vec3 pointBRDF(vec3 base,float metal,float rough,vec3 n,vec3 v,vec3 position,vec3 color,float range){vec3 delta=position-v_World;float distance=length(delta),fall=range>0.0?pow(clamp(1.0-distance/range,0.0,1.0),2.0)/max(distance*distance,0.01):0.0;return brdf(base,metal,rough,n,v,safeNormal(delta,n),color*fall);}
vec3 shadePBR(vec3 base,float metallic,float rough,vec3 normal,float ao,vec3 emission){vec3 n=tangentWorld(normal),v=safeNormal(u_CameraPosition-v_World,n);vec3 result=base*u_AmbientColor*ao+brdf(base,metallic,rough,n,v,safeNormal(u_DirectionalDirection,n),u_DirectionalColor)*shadowVisibility(n,safeNormal(u_DirectionalDirection,n))+emission;
result+=pointBRDF(base,metallic,rough,n,v,u_PointPosition0,u_PointColor0,u_PointRange0);
result+=pointBRDF(base,metallic,rough,n,v,u_PointPosition1,u_PointColor1,u_PointRange1);
result+=pointBRDF(base,metallic,rough,n,v,u_PointPosition2,u_PointColor2,u_PointRange2);
result+=pointBRDF(base,metallic,rough,n,v,u_PointPosition3,u_PointColor3,u_PointRange3);
return result;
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
vec2 v0=(u_HasUV0?v_UV:vec2(0));
float v2=m_4D4D5F5374616E646172645042525F6D6574616C6C6963;
vec2 v4=m_4D4D5F5374616E646172645042525F74696C696E67;
float v5=m_4D4D5F5374616E646172645042525F726F7567686E657373;
float v7=m_4D4D5F5374616E646172645042525F616F;
vec2 v9=m_4D4D5F5374616E646172645042525F6F6666736574;
vec4 v10=m_4D4D5F5374616E646172645042525F656D697373697665;
vec3 v11=v10.xyz;
vec2 v13=(v0*v4+v9);
vec4 v14=texture(m_4D4D5F5374616E646172645042525F6D6574616C6C69635F6D6170,v13,u_TextureLODBias);
float v15=v14.x;
float v16=(v15*v2);
vec4 v17=texture(m_4D4D5F5374616E646172645042525F726F7567686E6573735F6D6170,v13,u_TextureLODBias);
float v18=v17.x;
float v19=(v18*v5);
vec4 v20=texture(m_4D4D5F5374616E646172645042525F616F5F6D6170,v13,u_TextureLODBias);
float v21=v20.x;
float v22=(v21*v7);
vec4 v23=texture(m_4D4D5F5374616E646172645042525F656D6973736976655F6D6170,v13,u_TextureLODBias);
vec3 v24=v23.xyz;
vec3 v25=(v24*v11);
vec4 v26=texture(m_4D4D5F5374616E646172645042525F6E6F726D616C5F6D6170,v13,u_TextureLODBias);
vec3 v27=v26.xyz;
vec3 v28=safeNormal(v27*2.0-1.0,vec3(0,0,1));
bool v29=m_4D4D5F5374616E646172645042525F677265656E5F666C6970;
vec3 v30=(v28*vec3(1,v29?-1.0:1.0,1));
float v31=m_4D4D5F5374616E646172645042525F6E6F726D616C5F737472656E677468;
vec3 v32=safeNormal(vec3(v30.xy*v31,v30.z),vec3(0,0,1));
vec4 v37=texture(m_4D4D5F5374616E646172645042525F626173655F6D6170,v13,u_TextureLODBias);
float v38=v37.w;
vec4 v39=m_4D4D5F5374616E646172645042525F636F6C6F72;
float v40=v39.w;
float v41=(v38*v40);
vec3 v42=v37.xyz;
vec3 v43=v39.xyz;
vec3 v44=(v42*v43);
float graphAlpha=clamp(v41,0.0,1.0);
o_Color=vec4(clamp(shadePBR(clamp(v44,0.0,1.0),clamp(v16,0.0,1.0),v19,v32,clamp(v22,0.0,1.0),v25),0.0,1.0),1.0);
}