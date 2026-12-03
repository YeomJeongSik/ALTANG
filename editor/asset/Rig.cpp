#include "ModelImport.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>

namespace altang {
namespace {
void require(bool value,const char* code){if(!value)throw std::runtime_error(code);}
bool finite(const glm::mat4& m){for(int c=0;c<4;c++)for(int r=0;r<4;r++)if(!std::isfinite(m[c][r])||std::abs(m[c][r])>1e8f)return false;return true;}
float magnitude(const glm::mat3& m){float n=0;for(int c=0;c<3;c++){float sum=0;for(int r=0;r<3;r++)sum+=std::abs(m[c][r]);n=std::max(n,sum);}return n;}
void invertible(const glm::mat4& m){
    require(finite(m)&&m[0][3]==0&&m[1][3]==0&&m[2][3]==0&&m[3][3]==1,"RIG_MATRIX_AFFINE");
    const auto a=glm::mat3(m);const auto d=glm::determinant(a);require(std::isfinite(d)&&d!=0,"RIG_SINGULAR_MATRIX");
    const auto inverse=glm::inverse(a);const float condition=magnitude(a)*magnitude(inverse);
    require(std::isfinite(condition)&&condition<=1e8f,"RIG_MATRIX_CONDITION");
}
Json matrixJson(const glm::mat4& m){Json out=Json::array();for(int c=0;c<4;c++)for(int r=0;r<4;r++)out.push_back(m[c][r]);return out;}
glm::mat4 matrix(const Json& data){require(data.is_array()&&data.size()==16,"RIG_MATRIX_SIZE");glm::mat4 m;for(int c=0;c<4;c++)for(int r=0;r<4;r++)m[c][r]=data.at(c*4+r).get<float>();invertible(m);return m;}
glm::vec3 vector3(const Json& data,float limit){
    require(data.is_array()&&data.size()==3,"RIG_SRT_SIZE");glm::vec3 v;
    for(int i=0;i<3;i++){v[i]=data.at(i).get<float>();require(std::isfinite(v[i])&&std::abs(v[i])<=limit,"RIG_SRT_RANGE");}return v;
}
glm::mat4 deltaMatrix(const Json& data){
    if(data.is_array())return matrix(data); // Preserve the source editor's exact Euler/TRS composition.
    require(data.is_object()&&data.size()==3,"RIG_SRT_FIELDS");const auto t=vector3(data.at("translation"),1e6f),r=glm::radians(vector3(data.at("rotation"),360000.f)),s=vector3(data.at("scale"),1e4f);
    for(int i=0;i<3;i++)require(std::abs(s[i])>=1e-6f,"RIG_SCALE_ZERO");
    auto m=glm::translate(glm::mat4(1),t);m=glm::rotate(m,r.z,{0,0,1});m=glm::rotate(m,r.y,{0,1,0});m=glm::rotate(m,r.x,{1,0,0});m=glm::scale(m,s);invertible(m);return m;
}
glm::mat4 blend(const SkinWeights& v,const RigPose& pose){glm::mat4 m(0);float sum=0;for(int i=0;i<8;i++)if(v.weights[i]>0){m+=pose.palette.at(v.joints[i])*v.weights[i];sum+=v.weights[i];}if(sum==0)return glm::mat4(1);m[0][3]=m[1][3]=m[2][3]=0;m[3][3]=1;return m;}
}
Json identityRigSrt(){return {{"translation",{0,0,0}},{"rotation",{0,0,0}},{"scale",{1,1,1}}};}
Json rigJson(const RigAsset& rig){
    Json out={{"version",1},{"bones",Json::array()},{"vertices",Json::array()}};
    for(const auto& b:rig.bones)out["bones"].push_back({{"id",b.id},{"name",b.name},{"parent",b.parent},{"bindLocal",matrixJson(b.bindLocal)},{"inverseBind",matrixJson(b.inverseBind)},{"tip",{b.tip.x,b.tip.y,b.tip.z}}});
    for(const auto& v:rig.vertices)out["vertices"].push_back({{"joints",v.joints},{"weights",v.weights}});return out;
}
RigAsset rigFromJson(const Json& data){
    require(data.at("version")==1&&data.at("bones").is_array()&&!data.at("bones").empty()&&data.at("bones").size()<=128,"RIG_BONE_LIMIT");
    require(data.at("vertices").is_array()&&data.at("vertices").size()<=2000000,"RIG_VERTEX_LIMIT");RigAsset rig;
    for(const auto& row:data.at("bones")){
        require(row.at("parent").is_number_integer()&&(!row.at("parent").is_number_unsigned()||row.at("parent").get<std::uint64_t>()<=127),"RIG_PARENT_INTEGER");const auto parent=row.at("parent").get<std::int64_t>();require(parent>=-1&&parent<static_cast<std::int64_t>(rig.bones.size()),"RIG_PARENT_ORDER");
        RigBone b;b.id=row.at("id").get<std::string>();b.name=row.at("name").get<std::string>();b.parent=static_cast<int>(parent);b.bindLocal=matrix(row.at("bindLocal"));b.inverseBind=matrix(row.at("inverseBind"));b.tip=vector3(row.at("tip"),1e8f);rig.bones.push_back(std::move(b));
    }
    for(const auto& row:data.at("vertices")){
        require(row.at("joints").is_array()&&row.at("joints").size()==8&&row.at("weights").is_array()&&row.at("weights").size()==8,"RIG_WEIGHT_SIZE");SkinWeights v;
        for(int i=0;i<8;i++){const auto& joint=row.at("joints").at(i);require(joint.is_number_integer()&&(!joint.is_number_unsigned()||joint.get<std::uint64_t>()<=127),"RIG_JOINT_INTEGER");const auto j=joint.get<std::int64_t>();require(j>=0&&j<static_cast<std::int64_t>(rig.bones.size()),"RIG_JOINT_RANGE");v.joints[i]=static_cast<std::uint16_t>(j);v.weights[i]=row.at("weights").at(i).get<float>();}rig.vertices.push_back(v);
    }return rig;
}
void validateRig(ModelAsset& model){
    if(!model.rig)return;auto& rig=*model.rig;require(!rig.bones.empty()&&rig.bones.size()<=128,"RIG_BONE_LIMIT");require(rig.vertices.size()==model.vertices.size(),"RIG_VERTEX_COUNT");
    std::set<std::string> ids;std::vector<glm::mat4> world;
    for(std::size_t i=0;i<rig.bones.size();i++){
        const auto& b=rig.bones[i];require(!b.id.empty()&&b.id.size()<=128&&b.name.size()<=1024&&ids.insert(b.id).second,"RIG_BONE_ID");require(b.parent>=-1&&b.parent<static_cast<int>(i),"RIG_PARENT_ORDER");invertible(b.bindLocal);invertible(b.inverseBind);
        const auto m=(b.parent<0?glm::mat4(1):world.at(b.parent))*b.bindLocal;invertible(m);const auto identity=m*b.inverseBind;
        for(int c=0;c<4;c++)for(int r=0;r<4;r++)require(std::abs(identity[c][r]-(c==r?1.f:0.f))<=.002f,"RIG_BIND_MISMATCH");
        for(int c=0;c<3;c++)require(std::isfinite(b.tip[c])&&std::abs(b.tip[c])<=1e8f,"RIG_TIP_FINITE");world.push_back(m);
    }
    rig.groups.clear();std::map<std::array<std::uint32_t,16>,std::size_t> groups;
    for(std::size_t i=0;i<rig.vertices.size();i++){
        const auto& frame=model.vertices[i];const glm::vec3 n(frame.normal[0],frame.normal[1],frame.normal[2]),t(frame.tangent[0],frame.tangent[1],frame.tangent[2]);const auto n2=glm::dot(n,n),t2=glm::dot(t,t);
        require(std::isfinite(n2)&&std::isfinite(t2)&&n2>=1e-12f&&t2>=1e-12f&&n2<=1e12f&&t2<=1e12f&&std::abs(glm::dot(n,t))<=.001f*std::sqrt(n2*t2)&&std::abs(frame.tangent[3])==1,"RIG_BASE_FRAME");
        const auto& v=rig.vertices[i];float sum=0;std::set<std::uint16_t> used;std::array<std::uint32_t,16> key{};
        for(int j=0;j<8;j++){require(v.joints[j]<rig.bones.size()&&std::isfinite(v.weights[j])&&v.weights[j]>=0&&v.weights[j]<=1,"RIG_WEIGHT_RANGE");if(v.weights[j]>0)require(used.insert(v.joints[j]).second,"RIG_WEIGHT_DUPLICATE");sum+=v.weights[j];key[j]=v.joints[j];key[8+j]=std::bit_cast<std::uint32_t>(v.weights[j]);}
        require(sum==0||std::abs(sum-1.f)<=1e-5f,"RIG_WEIGHT_SUM");const auto& a=model.vertices[i].position;const glm::vec3 p(a[0],a[1],a[2]);auto [found,inserted]=groups.emplace(key,rig.groups.size());
        if(inserted)rig.groups.push_back({v,{p,p}});else{auto& box=rig.groups.at(found->second).bounds;box[0]=glm::min(box[0],p);box[1]=glm::max(box[1],p);}
    }
    (void)evaluateRig(model);
}
RigPose evaluateRig(const ModelAsset& model,const Json& deltas){
    require(bool(model.rig),"RIG_REQUIRED");const auto& rig=*model.rig;require(deltas.is_object()&&deltas.size()<=rig.bones.size(),"RIG_POSE_OBJECT");std::set<std::string> used;RigPose pose;pose.bounds={glm::vec3(1e30f),glm::vec3(-1e30f)};
    for(const auto& b:rig.bones){auto m=(b.parent<0?glm::mat4(1):pose.world.at(b.parent))*b.bindLocal;if(deltas.contains(b.id)){m*=deltaMatrix(deltas.at(b.id));used.insert(b.id);}invertible(m);pose.world.push_back(m);auto p=m*b.inverseBind;p[0][3]=p[1][3]=p[2][3]=0;p[3][3]=1;invertible(p);pose.palette.push_back(p);}
    require(used.size()==deltas.size(),"RIG_POSE_BONE_REFERENCE");require(!rig.groups.empty(),"RIG_GROUPS_REQUIRED");
    bool positive=false,negative=false;
    for(const auto& group:rig.groups){const auto m=blend(group.influence,pose);invertible(m);if(glm::determinant(glm::mat3(m))<0)negative=true;else positive=true;for(int mask=0;mask<8;mask++){const auto& b=group.bounds;const auto p=m*glm::vec4(b[mask&1?1:0].x,b[mask&2?1:0].y,b[mask&4?1:0].z,1);for(int c=0;c<3;c++)require(std::isfinite(p[c])&&std::abs(p[c])<=1e8f,"RIG_POSITION_RANGE");pose.bounds[0]=glm::min(pose.bounds[0],glm::vec3(p));pose.bounds[1]=glm::max(pose.bounds[1],glm::vec3(p));}}
    pose.windingParity=positive&&negative?0:negative?-1:1;return pose;
}
std::vector<glm::vec3> deformRigPositions(const ModelAsset& model,const RigPose& pose){
    require(model.rig&&pose.palette.size()==model.rig->bones.size(),"RIG_PALETTE_COUNT");std::vector<glm::vec3> positions;positions.reserve(model.vertices.size());
    for(std::size_t i=0;i<model.vertices.size();i++){
        const auto& p=model.vertices[i].position;positions.emplace_back(blend(model.rig->vertices.at(i),pose)*glm::vec4(p[0],p[1],p[2],1));
    }return positions;
}
std::vector<SurfaceVertex> deformRig(const ModelAsset& model,const RigPose& pose){
    require(model.rig&&pose.palette.size()==model.rig->bones.size(),"RIG_PALETTE_COUNT");std::vector<SurfaceVertex> vertices=model.vertices;
    for(std::size_t i=0;i<vertices.size();i++){
        auto& v=vertices[i];const auto m=blend(model.rig->vertices.at(i),pose);const auto linear=glm::mat3(m);const auto position=m*glm::vec4(v.position[0],v.position[1],v.position[2],1);
        auto normal=glm::transpose(glm::inverse(linear))*glm::vec3(v.normal[0],v.normal[1],v.normal[2]);auto tangent=linear*glm::vec3(v.tangent[0],v.tangent[1],v.tangent[2]);
        const auto n2=glm::dot(normal,normal);require(std::isfinite(n2)&&n2>1e-30f,"RIG_NORMAL_DEGENERATE");normal=glm::normalize(normal);tangent-=normal*glm::dot(normal,tangent);const auto t2=glm::dot(tangent,tangent);require(std::isfinite(t2)&&t2>1e-30f,"RIG_TANGENT_DEGENERATE");tangent=glm::normalize(tangent);
        v.position={position.x,position.y,position.z};v.normal={normal.x,normal.y,normal.z};v.tangent={tangent.x,tangent.y,tangent.z,v.tangent[3]*(glm::determinant(linear)<0?-1.f:1.f)};
    }return vertices;
}
}
