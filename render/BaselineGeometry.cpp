#include "render/BaselineScene.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <numbers>
#include <stdexcept>
namespace altang {
ModelAsset stoneMesh(bool medium){
    ModelAsset model;model.hasUV0=true;model.hasTangentFrame=true;model.sourceName=medium?"original-stone-Medium396":"original-stone-High792";model.materials={"Surface"};
    auto vertex=[&](unsigned latitude,unsigned j,unsigned columns){const double p=latitude*std::numbers::pi/14,a=j*2*std::numbers::pi/columns,sp=std::sin(p),cp=std::cos(p),c=std::cos(a),s=std::sin(a);const auto n=glm::normalize(glm::dvec3(sp*c,cp/.3,sp*s));SurfaceVertex v;v.position={float(sp*c),float(.3+.3*cp),float(sp*s)};v.normal={float(n.x),float(n.y),float(n.z)};v.uv={float(double(j)/columns),float(1-double(latitude)/14)};v.tangent={float(-s),0,float(c),1};model.vertices.push_back(v);};
    if(!medium){const unsigned latitudes[]={0,1,2,3,4,5,6,7,8,9,10,12,14};for(auto latitude:latitudes)for(unsigned j=0;j<=36;j++)vertex(latitude,j,36);for(unsigned i=0;i<12;i++)for(unsigned j=0;j<36;j++){const auto a=i*37+j,b=a+37;if(i>0)model.indices.insert(model.indices.end(),{a,b,a+1});if(i<11)model.indices.insert(model.indices.end(),{a+1,b,b+1});}}
    else{for(unsigned latitude:{0,2,4,5,6,7})for(unsigned j=0;j<=36;j++)vertex(latitude,j,36);for(unsigned i=0;i<5;i++)for(unsigned j=0;j<36;j++){const auto a=i*37+j,b=a+37;if(i>0)model.indices.insert(model.indices.end(),{a,b,a+1});model.indices.insert(model.indices.end(),{a+1,b,b+1});}const auto lower=static_cast<unsigned>(model.vertices.size());for(unsigned j=0;j<=18;j++)vertex(10,j,18);for(unsigned j=0;j<18;j++){const auto a=5*37+j*2,b=lower+j;model.indices.insert(model.indices.end(),{a,b,a+1,a+1,b,b+1,a+1,b+1,a+2});}const auto pole=static_cast<unsigned>(model.vertices.size());for(unsigned j=0;j<=18;j++)vertex(14,j,18);for(unsigned j=0;j<18;j++)model.indices.insert(model.indices.end(),{lower+j,pole+j,lower+j+1});}
    model.triangleSlots.resize(model.indices.size()/3);return model;
}
ModelAsset boxMesh(){
    const std::array<glm::vec3,6> normals={glm::vec3(0,1,0),glm::vec3(0,-1,0),glm::vec3(1,0,0),glm::vec3(-1,0,0),glm::vec3(0,0,1),glm::vec3(0,0,-1)};
    constexpr float coordinates[6][4][3]={{{-1,0,-1},{-1,0,1},{1,0,1},{1,0,-1}},{{-1,-1,1},{-1,-1,-1},{1,-1,-1},{1,-1,1}},{{1,0,-1},{1,0,1},{1,-1,1},{1,-1,-1}},{{-1,0,1},{-1,0,-1},{-1,-1,-1},{-1,-1,1}},{{-1,0,1},{-1,-1,1},{1,-1,1},{1,0,1}},{{1,0,-1},{1,-1,-1},{-1,-1,-1},{-1,0,-1}}};
    ModelAsset model;model.hasUV0=true;model.hasTangentFrame=true;model.sourceName="original-field-box";model.materials={"Surface"};const std::array<std::array<float,2>,4> uv={{{0,0},{0,1},{1,1},{1,0}}};
    for(std::size_t f=0;f<6;f++){std::array<glm::vec3,4> points;for(std::size_t i=0;i<4;i++)points[i]={coordinates[f][i][0],coordinates[f][i][1],coordinates[f][i][2]};const auto tangent=glm::normalize(points[3]-points[0]),bitangent=glm::normalize(points[1]-points[0]);const float hand=glm::dot(glm::cross(normals[f],tangent),bitangent)<0?-1.f:1.f;const auto base=static_cast<std::uint32_t>(model.vertices.size());for(std::size_t i=0;i<4;i++){SurfaceVertex v;v.position={points[i].x,points[i].y,points[i].z};v.normal={normals[f].x,normals[f].y,normals[f].z};v.uv=uv[i];v.tangent={tangent.x,tangent.y,tangent.z,hand};model.vertices.push_back(v);}model.indices.insert(model.indices.end(),{base,base+1,base+2,base,base+2,base+3});}model.triangleSlots.resize(12);return model;
}
glm::vec3 gameWorld(double x,double y,double height){if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(height))throw std::runtime_error("GAME_WORLD_NONFINITE");return {float((x-480)*.01),float(height),float((y-300)*.01)};}
}
