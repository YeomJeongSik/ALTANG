#include "RenderMath.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <charconv>
#include <stdexcept>
namespace altang {
glm::mat4 sceneShadowMatrix(glm::vec3 direction,std::span<const std::array<glm::vec3,2>> receivers,std::span<const std::array<glm::vec3,2>> casters){
    for(float value:{direction.x,direction.y,direction.z})if(!std::isfinite(value))throw std::runtime_error("SCENE_SHADOW_DIRECTION");
    if(glm::length(direction)<1e-6f)throw std::runtime_error("SCENE_SHADOW_DIRECTION");
    direction=glm::normalize(direction);auto view=glm::lookAt(direction,glm::vec3(0),std::abs(direction.y)>.999f?glm::vec3(0,0,1):glm::vec3(0,1,0));
    auto bounds=[&](const std::array<glm::vec3,2>& box){
        for(int i=0;i<3;i++)if(!std::isfinite(box[0][i])||!std::isfinite(box[1][i])||box[0][i]>box[1][i])throw std::runtime_error("SCENE_SHADOW_BOUNDS");
        std::array<glm::vec3,2> result{glm::vec3(INFINITY),glm::vec3(-INFINITY)};
        for(int corner=0;corner<8;corner++){const auto point=glm::vec3(view*glm::vec4(box[corner&1].x,box[(corner>>1)&1].y,box[(corner>>2)&1].z,1));result[0]=glm::min(result[0],point);result[1]=glm::max(result[1],point);}return result;
    };
    glm::vec3 low(receivers.empty()?-1.f:INFINITY),high(receivers.empty()?1.f:-INFINITY);
    for(const auto& box:receivers){const auto b=bounds(box);low=glm::min(low,b[0]);high=glm::max(high,b[1]);}
    float minZ=low.z,maxZ=high.z;
    for(const auto& box:casters){const auto b=bounds(box);if(receivers.empty()||b[0].x>high.x+.01f||b[1].x<low.x-.01f||b[0].y>high.y+.01f||b[1].y<low.y-.01f||b[1].z<low.z-.01f)continue;minZ=std::min(minZ,b[0].z);maxZ=std::max(maxZ,b[1].z);}
    // Rebase the existing light view so the nearest receiver retains a depth margin.
    const float depth=std::max(maxZ-minZ+2.f,glm::length(glm::vec2(high-low))*2.f+20.f);view[3][2]-=maxZ+1.f;
    return glm::ortho(low.x-.01f,high.x+.01f,low.y-.01f,high.y+.01f,.01f,depth)*view;
}
glm::mat4 shadowMatrix(){
    const auto light=glm::lookAt(glm::vec3(4,9,6),glm::vec3(0),glm::vec3(0,1,0));glm::vec2 minimum(INFINITY),maximum(-INFINITY);
    for(float x:{-4.85f,4.85f})for(float y:{-.18f,.6f})for(float z:{-3.05f,3.05f}){const glm::vec2 p(light*glm::vec4(x,y,z,1));minimum=glm::min(minimum,p);maximum=glm::max(maximum,p);}
    minimum-=.1f;maximum+=.1f;return glm::ortho(minimum.x,maximum.x,minimum.y,maximum.y,.1f,24.f)*light;
}
std::pair<glm::mat4,glm::mat4> viewMatrices(const SceneView& v,int w,int h){
    if(w<=0||h<=0||!std::isfinite(v.span)||v.span<=0||glm::length(v.eye-v.target)<.001f||!std::isfinite(v.nearPlane)||!std::isfinite(v.farPlane)||v.nearPlane<=0||v.farPlane<=v.nearPlane||!std::isfinite(v.fov)||v.fov<=0||v.fov>=179||!std::isfinite(v.offset))throw std::runtime_error("CAMERA_INVALID");
    for(int i=0;i<3;i++)if(!std::isfinite(v.eye[i])||!std::isfinite(v.target[i]))throw std::runtime_error("CAMERA_NONFINITE");
    const float aspect=float(w)/float(h);const auto direction=glm::normalize(v.eye-v.target);
    const glm::vec3 up=v.cameraUp.value_or(std::abs(direction.y)>.999f?glm::vec3(0,0,-1):glm::vec3(0,1,0));
    if(!std::isfinite(up.x)||!std::isfinite(up.y)||!std::isfinite(up.z)||glm::length(glm::cross(direction,up))<1e-5f)throw std::runtime_error("CAMERA_UP");
    auto projection=v.orthographic?glm::ortho(-v.span/2,v.span/2,-v.span/aspect/2,v.span/aspect/2,v.nearPlane,v.farPlane):glm::perspective(glm::radians(v.fov),aspect,v.nearPlane,v.farPlane);
    if(!v.orthographic)projection[2][1]=v.offset;
    return {projection,glm::lookAt(v.eye,v.target,up)};
}
SceneView frameCamera(SceneView view,const Json& camera,int width,int height){
    const auto vector=[&](const char* key){const auto& row=camera.at(key);if(!row.is_array()||row.size()!=3)throw std::runtime_error("CAMERA_VECTOR");glm::vec3 value;
        for(int i=0;i<3;i++){const double n=row[i].get<double>();if(!std::isfinite(n)||std::abs(n)>100000)throw std::runtime_error("CAMERA_VECTOR");value[i]=float(n);}return value;};
    view.eye=vector("eye");view.target=vector("target");view.cameraUp=vector("up");view.fov=camera.at("fov").get<float>();view.offset=camera.at("offset").get<float>();view.orthographic=false;
    if(std::abs(view.offset)>2)throw std::runtime_error("CAMERA_OFFSET");
    (void)viewMatrices(view,width,height);return view;
}
SceneView topViewTransition(const SceneView& destination,int height,double scale,double progress){
    if(height<1||!std::isfinite(scale)||scale<=0||scale>32||!std::isfinite(progress)||progress<0||progress>1)throw std::runtime_error("CAMERA_TRANSITION");
    if(progress==1)return destination;
    constexpr double pi=std::numbers::pi;
    const auto direction=glm::dvec3(destination.eye-destination.target);const double distance=glm::length(direction);
    if(distance<.001)throw std::runtime_error("CAMERA_TRANSITION_DISTANCE");
    const double yaw=std::atan2(direction.z,direction.x),delta=std::remainder(yaw-pi/2,2*pi);
    const double elevation=pi/2+(std::asin(std::clamp(direction.y/distance,-1.,1.))-pi/2)*progress,angle=pi/2+delta*progress;
    const double topHeight=height/(200*scale*std::tan(glm::radians(double(destination.fov))*.5));
    const auto eye=glm::mix(glm::dvec3(0,topHeight,0),glm::dvec3(destination.eye),progress);
    const glm::dvec3 out{std::cos(angle)*std::cos(elevation),std::sin(elevation),std::sin(angle)*std::cos(elevation)};
    SceneView result=destination;result.eye=glm::vec3(eye);result.target=glm::vec3(eye-out*(topHeight+(distance-topHeight)*progress));result.offset=float(destination.offset*progress);
    result.cameraUp=glm::vec3(-std::sin(elevation)*std::cos(angle),std::cos(elevation),-std::sin(elevation)*std::sin(angle));return result;
}
ModelAsset sphereMesh(unsigned slices,unsigned stacks){
    if(slices<3||stacks<2||slices>256||stacks>256)throw std::runtime_error("SPHERE_TESSELLATION");ModelAsset m;m.hasUV0=true;m.hasTangentFrame=true;m.sourceName="native-unit-sphere";m.materials={"Surface"};constexpr float pi=std::numbers::pi_v<float>;
    for(unsigned y=0;y<=stacks;y++)for(unsigned x=0;x<=slices;x++){float a=pi*float(y)/stacks,b=2*pi*float(x)/slices;SurfaceVertex v;v.position={std::sin(a)*std::cos(b),std::cos(a),std::sin(a)*std::sin(b)};v.normal=v.position;v.uv={float(x)/slices,float(y)/stacks};v.tangent={-std::sin(b),0,std::cos(b),1};m.vertices.push_back(v);}
    for(unsigned y=0;y<stacks;y++)for(unsigned x=0;x<slices;x++){auto a=y*(slices+1)+x,b=a+slices+1;if(y!=0){m.indices.insert(m.indices.end(),{a,a+1,b});m.triangleSlots.push_back(0);}if(y!=stacks-1){m.indices.insert(m.indices.end(),{a+1,b+1,b});m.triangleSlots.push_back(0);}}return m;
}
ModelAsset planeMesh(){ModelAsset m;m.hasUV0=true;m.hasTangentFrame=true;m.sourceName="native-unit-plane";m.materials={"Surface"};m.vertices={{{-1,0,-1},{0,1,0},{0,0},{1,0,0,-1}},{{-1,0,1},{0,1,0},{0,1},{1,0,0,-1}},{{1,0,1},{0,1,0},{1,1},{1,0,0,-1}},{{1,0,-1},{0,1,0},{1,0},{1,0,0,-1}}};m.indices={0,1,2,0,2,3};m.triangleSlots={0,0};return m;}
glm::mat4 srt(glm::vec3 translation,glm::vec3 degrees,glm::vec3 scale){for(int i=0;i<3;i++)if(!std::isfinite(translation[i])||!std::isfinite(degrees[i])||!std::isfinite(scale[i])||std::abs(scale[i])<.00001f)throw std::runtime_error("SRT_INVALID");auto m=glm::translate(glm::mat4(1),translation);m=glm::rotate(m,glm::radians(degrees.z),glm::vec3(0,0,1));m=glm::rotate(m,glm::radians(degrees.y),glm::vec3(0,1,0));m=glm::rotate(m,glm::radians(degrees.x),glm::vec3(1,0,0));auto result=glm::scale(m,scale);validatedNormalMatrix(result);return result;}
glm::mat3 validatedNormalMatrix(const glm::mat4& matrix){
    for(int c=0;c<4;c++)for(int r=0;r<4;r++)if(!std::isfinite(matrix[c][r]))throw std::runtime_error("MODEL_NONFINITE");const glm::dmat3 m(matrix);const auto determinant=glm::determinant(m);if(!std::isfinite(determinant)||determinant==0)throw std::runtime_error("MODEL_SINGULAR");const auto inverse=glm::inverse(m);double norm=0,inverseNorm=0;for(int r=0;r<3;r++){double sum=0,inverseSum=0;for(int c=0;c<3;c++){sum+=std::abs(m[c][r]);inverseSum+=std::abs(inverse[c][r]);}norm=std::max(norm,sum);inverseNorm=std::max(inverseNorm,inverseSum);}if(!std::isfinite(norm*inverseNorm)||norm*inverseNorm>1e8)throw std::runtime_error("MODEL_CONDITION_LIMIT");const glm::mat3 normal(glm::transpose(inverse));for(int c=0;c<3;c++)for(int r=0;r<3;r++)if(!std::isfinite(normal[c][r]))throw std::runtime_error("MODEL_NORMAL_FLOAT");return normal;
}
glm::vec4 linearColor(std::string_view hex,float alpha){
    if(hex.empty()||hex[0]!='#'||(hex.size()!=4&&hex.size()!=7)||!std::isfinite(alpha)||alpha<0||alpha>1)throw std::runtime_error("COLOR_HEX");glm::vec4 result(0,0,0,alpha);for(int i=0;i<3;i++){char digits[2];if(hex.size()==4)digits[0]=digits[1]=hex[i+1];else{digits[0]=hex[1+i*2];digits[1]=hex[2+i*2];}unsigned value=0;const auto parsed=std::from_chars(digits,digits+2,value,16);if(parsed.ec!=std::errc{}||parsed.ptr!=digits+2)throw std::runtime_error("COLOR_HEX");const double c=double(value)/255;result[i]=float(c<=.04045?c/12.92:std::pow((c+.055)/1.055,2.4));}return result;
}
double projectedStoneDiameter(const SceneView& view,int width,int height,const glm::mat4& model){
    const auto [p,v]=viewMatrices(view,width,height);const auto vp=p*v;const auto clip=vp*model;double minX=INFINITY,maxX=-INFINITY,minY=INFINITY,maxY=-INFINITY;std::array<glm::vec4,8> points;
    for(unsigned i=0;i<8;i++){points[i]=clip*glm::vec4(i&1?1.f:-1.f,i&2?.6f:0.f,i&4?1.f:-1.f,1);}
    for(int axis=0;axis<3;axis++)for(int sign:{-1,1}){bool outside=true;for(auto q:points)if(sign*q[axis]+q.w>=-1e-6f){outside=false;break;}if(outside)return 0;}
    for(auto q:points){if(q.w<=0)return INFINITY;const double x=q.x/q.w,y=q.y/q.w;minX=std::min(minX,x);maxX=std::max(maxX,x);minY=std::min(minY,y);maxY=std::max(maxY,y);}
    return std::max((std::min(1.0,maxX)-std::max(-1.0,minX))*width/2,(std::min(1.0,maxY)-std::max(-1.0,minY))*height/2);
}
bool lowStone(double diameter,int height,bool previousLow,bool actor,double lodDistance){if(height<=0||!std::isfinite(lodDistance)||lodDistance<=0)throw std::runtime_error("LOD_SETTING");const double scale=double(height)/1080/lodDistance;return !actor&&(previousLow?diameter<=88*scale:diameter<72*scale);}
glm::vec3 boardRay(const SceneView& view,int width,int height,float x,float y){const auto [p,v]=viewMatrices(view,width,height);if(x<0||y<0||x>width||y>height)throw std::runtime_error("AIM_OUTSIDE_VIEWPORT");auto inv=glm::inverse(p*v);auto a=inv*glm::vec4(2*x/width-1,1-2*y/height,-1,1),b=inv*glm::vec4(2*x/width-1,1-2*y/height,1,1);a/=a.w;b/=b.w;auto d=glm::vec3(b-a);if(std::abs(d.y)<1e-7f)throw std::runtime_error("AIM_RAY_PARALLEL");const auto t=-a.y/d.y;if(t<0||t>1)throw std::runtime_error("AIM_RAY_BEHIND");auto hit=glm::vec3(a)+d*t;if(!std::isfinite(hit.x)||!std::isfinite(hit.z))throw std::runtime_error("AIM_RAY_INVALID");return hit;}
std::optional<glm::vec2> screenPoint(const SceneView& view,int width,int height,glm::vec3 world){const auto [p,v]=viewMatrices(view,width,height);const auto clip=p*v*glm::vec4(world,1);if(clip.w<=0)return {};const auto ndc=glm::vec3(clip)/clip.w;if(ndc.z< -1||ndc.z>1)return {};return glm::vec2((ndc.x+1)*width/2,(1-ndc.y)*height/2);}
glm::vec3 gameWorld(double x,double y,double height){if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(height))throw std::runtime_error("GAME_WORLD_NONFINITE");return {float((x-480)*.01),float(height),float((y-300)*.01)};}
glm::mat4 stoneModel(const Json& u,bool reduced){
    const double radius=u.at("r").get<double>()*.01,vx=u.value("vx",0.0),vy=u.value("vy",0.0),speed=std::hypot(vx,vy),stretch=reduced?0:std::min(.25,speed/3000);
    if(!std::isfinite(radius)||radius<=0||!std::isfinite(speed))throw std::runtime_error("STONE_MODEL_INVALID");glm::mat4 m(1);m[0][0]=m[1][1]=m[2][2]=float(radius);m[3]=glm::vec4(gameWorld(u.at("x").get<double>(),u.at("y").get<double>()),1);
    if(speed&&stretch){const double x=vx/speed,z=vy/speed;m[0][0]=float(radius*(1+stretch*x*x));m[0][2]=m[2][0]=float(radius*stretch*x*z);m[2][2]=float(radius*(1+stretch*z*z));}return m;
}
glm::mat4 stoneDeformation(const Json& unit,bool reduced){
    auto model=stoneModel(unit,reduced);const float radius=float(unit.at("r").get<double>()*.01);
    // Authored Scene transforms already contain model scale and elevation; retain only world-space motion stretch.
    for(int column=0;column<3;++column)model[column]/=radius;
    model[3]=glm::vec4(0,0,0,1);return model;
}
ModelAsset stoneMesh(bool medium){
    ModelAsset model;model.hasUV0=true;model.hasTangentFrame=true;model.sourceName=medium?"original-stone-Medium396":"original-stone-High792";model.materials={"Surface"};
    auto vertex=[&](unsigned latitude,unsigned j,unsigned columns){const double p=latitude*std::numbers::pi/14,a=j*2*std::numbers::pi/columns,sp=std::sin(p),cp=std::cos(p),c=std::cos(a),s=std::sin(a);const auto n=glm::normalize(glm::dvec3(sp*c,cp/.3,sp*s));SurfaceVertex v;v.position={float(sp*c),float(.3+.3*cp),float(sp*s)};v.normal={float(n.x),float(n.y),float(n.z)};v.uv={float(double(j)/columns),float(1-double(latitude)/14)};v.tangent={float(-s),0,float(c),1};model.vertices.push_back(v);};
    if(!medium){const unsigned latitudes[]={0,1,2,3,4,5,6,7,8,9,10,12,14};for(auto latitude:latitudes)for(unsigned j=0;j<=36;j++)vertex(latitude,j,36);for(unsigned i=0;i<12;i++)for(unsigned j=0;j<36;j++){const auto a=i*37+j,b=a+37;if(i>0)model.indices.insert(model.indices.end(),{a,b,a+1});if(i<11)model.indices.insert(model.indices.end(),{a+1,b,b+1});}}
    else{for(unsigned latitude:{0,2,4,5,6,7})for(unsigned j=0;j<=36;j++)vertex(latitude,j,36);for(unsigned i=0;i<5;i++)for(unsigned j=0;j<36;j++){const auto a=i*37+j,b=a+37;if(i>0)model.indices.insert(model.indices.end(),{a,b,a+1});model.indices.insert(model.indices.end(),{a+1,b,b+1});}const auto lower=static_cast<unsigned>(model.vertices.size());for(unsigned j=0;j<=18;j++)vertex(10,j,18);for(unsigned j=0;j<18;j++){const auto a=5*37+j*2,b=lower+j;model.indices.insert(model.indices.end(),{a,b,a+1,a+1,b,b+1,a+1,b+1,a+2});}const auto pole=static_cast<unsigned>(model.vertices.size());for(unsigned j=0;j<=18;j++)vertex(14,j,18);for(unsigned j=0;j<18;j++)model.indices.insert(model.indices.end(),{lower+j,pole+j,lower+j+1});}
    // The front faces must follow the outward normals for single-sided transparent stones.
    for(std::size_t i=0;i<model.indices.size();i+=3)std::swap(model.indices[i+1],model.indices[i+2]);
    model.triangleSlots.resize(model.indices.size()/3);return model;
}
ModelAsset boxMesh(){
    const std::array<glm::vec3,6> normals={glm::vec3(0,1,0),glm::vec3(0,-1,0),glm::vec3(1,0,0),glm::vec3(-1,0,0),glm::vec3(0,0,1),glm::vec3(0,0,-1)};
    constexpr float coordinates[6][4][3]={{{-1,0,-1},{-1,0,1},{1,0,1},{1,0,-1}},{{-1,-1,1},{-1,-1,-1},{1,-1,-1},{1,-1,1}},{{1,0,-1},{1,0,1},{1,-1,1},{1,-1,-1}},{{-1,0,1},{-1,0,-1},{-1,-1,-1},{-1,-1,1}},{{-1,0,1},{-1,-1,1},{1,-1,1},{1,0,1}},{{1,0,-1},{1,-1,-1},{-1,-1,-1},{-1,0,-1}}};
    ModelAsset model;model.hasUV0=true;model.hasTangentFrame=true;model.sourceName="original-field-box";model.materials={"Surface"};const std::array<std::array<float,2>,4> uv={{{0,0},{0,1},{1,1},{1,0}}};
    for(std::size_t f=0;f<6;f++){std::array<glm::vec3,4> points;for(std::size_t i=0;i<4;i++)points[i]={coordinates[f][i][0],coordinates[f][i][1],coordinates[f][i][2]};const auto tangent=glm::normalize(points[3]-points[0]),bitangent=glm::normalize(points[1]-points[0]);const float hand=glm::dot(glm::cross(normals[f],tangent),bitangent)<0?-1.f:1.f;const auto base=static_cast<std::uint32_t>(model.vertices.size());for(std::size_t i=0;i<4;i++){SurfaceVertex v;v.position={points[i].x,points[i].y,points[i].z};v.normal={normals[f].x,normals[f].y,normals[f].z};v.uv=uv[i];v.tangent={tangent.x,tangent.y,tangent.z,hand};model.vertices.push_back(v);}model.indices.insert(model.indices.end(),{base,base+1,base+2,base,base+2,base+3});}model.triangleSlots.resize(12);return model;
}
SceneView GameCamera::update(const Json& state,double delta,bool paused,bool snap,bool reduced,std::optional<BossCamera> boss,double aspect){
    if(!std::isfinite(delta)||delta<0||!std::isfinite(aspect)||aspect<=0)throw std::runtime_error("CAMERA_DELTA");const Json* actor=nullptr;for(const auto& unit:state.at("units"))if(unit.at("id")==state.at("actorId")){actor=&unit;break;}
    const bool aim=!boss&&actor&&actor->at("side")=="P"&&(state.at("phase")=="prepare"||state.at("phase")=="aim");constexpr double pi=std::numbers::pi;auto wrap=[&](double angle){auto a=std::fmod(angle+pi,2*pi);if(a<0)a+=2*pi;return a-pi;};
    double theta=(aim?state.value("angle",270.0):270)*pi/180,distance=std::max(10.4,6.4/aspect),elevation=65*pi/180,offset=.07;glm::dvec3 center(0);std::string key="overview";
    if(aim){const double radius=actor->at("r").get<double>();center={(actor->at("x").get<double>()-480)*.01,radius*.003,(actor->at("y").get<double>()-300)*.01};distance=std::max(2.4,12*radius*.01);elevation=30*pi/180;offset=.3;key="aim:"+actor->at("id").dump();}
    if(boss){center={(boss->x-480)*.01,boss->radius*.003,(boss->y-300)*.01};distance=std::max(1.5,boss->radius*.055);elevation=40*pi/180;theta=initialized_?theta_:theta;offset=.07;key="boss:"+std::to_string(boss->id);}
    key+=':'+state.at("stage").dump();const bool turnYaw=aim&&!snap&&!reduced&&initialized_&&(turning_||key_.starts_with("boss:"));
    if(!initialized_||snap||reduced){center_=center;distance_=distance;elevation_=elevation;theta_=theta;offset_=offset;initialized_=true;}
    else if(!paused){const double t=std::min(1.0,delta/.22),weight=1-std::pow(1-t,3);center_+=(center-center_)*weight;distance_+=(distance-distance_)*weight;elevation_+=(elevation-elevation_)*weight;offset_+=(offset-offset_)*weight;theta_=aim&&!turnYaw?theta:theta_+wrap(theta-theta_)*weight;}
    if(aim&&!turnYaw&&(!paused||snap))theta_=theta;key_=key;turning_=turnYaw&&std::abs(wrap(theta-theta_))>1e-4;
    const auto eye=center_+glm::dvec3(-std::cos(theta_)*distance_*std::cos(elevation_),distance_*std::sin(elevation_),-std::sin(theta_)*distance_*std::cos(elevation_));SceneView view;view.eye=glm::vec3(eye);view.target=glm::vec3(center_);view.offset=float(offset_);view.orthographic=false;return view;
}
}
