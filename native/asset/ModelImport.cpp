#include "ModelImport.h"
#include "ufbx.h"
#include <algorithm>
#include <bit>
#include <map>
#include <set>
#include <cmath>
#include <cstring>
#include <cctype>
#include <memory>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <functional>
#include <glm/gtc/type_ptr.hpp>

namespace altang {
namespace {
void require(bool condition,const char* code){if(!condition)throw std::runtime_error(code);}
std::vector<std::uint32_t> unsignedIndices(const Json& values){
    require(values.is_array(),"MODEL_INDEX_ARRAY");std::vector<std::uint32_t> result;result.reserve(values.size());
    for(const auto& value:values){
        require(value.is_number_integer(),"MODEL_INDEX_INTEGER");
        require(value.is_number_unsigned()||value.get<std::int64_t>()>=0,"MODEL_INDEX_UNSIGNED");
        const auto index=value.get<std::uint64_t>();require(index<=std::numeric_limits<std::uint32_t>::max(),"MODEL_INDEX_RANGE");result.push_back(static_cast<std::uint32_t>(index));
    }return result;
}
std::string text(ufbx_string value){return {value.data,value.length};}
struct V {double x{},y{},z{};};
V sub(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
V normal(V a){const double length=std::sqrt(dot(a,a));require(std::isfinite(length)&&length>1e-12,"DEGENERATE_NORMAL");return {a.x/length,a.y/length,a.z/length};}
V vec(ufbx_vec3 a){return {a.x,a.y,a.z};}
std::array<float,3> floats(V a){require(std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z)&&std::max({std::abs(a.x),std::abs(a.y),std::abs(a.z)})<=1e8,"MODEL_FLOAT_RANGE");return {float(a.x),float(a.y),float(a.z)};}
glm::mat4 matrix4(const ufbx_matrix& m){
    glm::mat4 out(1);for(int c=0;c<4;c++)for(int r=0;r<3;r++){const double v=m.cols[c].v[r];require(std::isfinite(v)&&std::abs(v)<=1e8,"RIG_IMPORT_MATRIX_RANGE");out[c][r]=static_cast<float>(v);}return out;
}
bool closeMatrix(const glm::mat4& a,const glm::mat4& b){for(int c=0;c<4;c++)for(int r=0;r<4;r++)if(std::abs(a[c][r]-b[c][r])>1e-4f*std::max({1.f,std::abs(a[c][r]),std::abs(b[c][r])}))return false;return true;}
std::map<const ufbx_node*,std::uint16_t> importRig(ModelAsset& model,const ufbx_scene& scene){
    std::map<const ufbx_node*,glm::mat4> bind;std::set<const ufbx_node*> required;
    for(const auto* node:scene.nodes){const auto* mesh=node->mesh;if(!mesh||!mesh->skin_deformers.count)continue;
        require(mesh->skin_deformers.count==1&&mesh->blend_deformers.count==0,"RIG_DEFORMER_UNSUPPORTED");const auto* skin=mesh->skin_deformers.data[0];
        require(skin->skinning_method==UFBX_SKINNING_METHOD_LINEAR||skin->skinning_method==UFBX_SKINNING_METHOD_RIGID,"RIG_SKINNING_METHOD_UNSUPPORTED");
        const auto meshInverse=glm::inverse(matrix4(node->geometry_to_world));
        for(const auto* cluster:skin->clusters){require(cluster->bone_node,"RIG_BONE_REFERENCE");const auto inverseBind=matrix4(cluster->geometry_to_bone)*meshInverse;const auto world=glm::inverse(inverseBind);const auto* bone=cluster->bone_node;
            if(bind.contains(bone))require(closeMatrix(bind.at(bone),world),"RIG_INCONSISTENT_BIND");else bind.emplace(bone,world);
            for(auto* parent=bone;parent&&!parent->is_root;parent=parent->parent)required.insert(parent);
        }
    }
    std::map<const ufbx_node*,std::uint16_t> indices;if(required.empty())return indices;require(required.size()<=128,"RIG_BONE_LIMIT");model.rig.emplace();
    std::function<void(const ufbx_node*)> add=[&](const ufbx_node* node){if(indices.contains(node))return;if(node->parent&&required.contains(node->parent))add(node->parent);
        const int parent=node->parent&&indices.contains(node->parent)?indices.at(node->parent):-1;const auto world=bind.contains(node)?bind.at(node):matrix4(node->node_to_world);const auto parentWorld=parent<0?glm::mat4(1):glm::inverse(model.rig->bones.at(parent).inverseBind);
        indices.emplace(node,static_cast<std::uint16_t>(model.rig->bones.size()));model.rig->bones.push_back({"bone_"+std::to_string(node->element_id),text(node->name),parent,glm::inverse(parentWorld)*world,glm::inverse(world),{0,.1f,0}});
    };
    // Scene order gives stable IDs and parent-before-child ordering across repeated imports.
    for(const auto* node:scene.nodes)if(required.contains(node))add(node);
    for(std::size_t i=0;i<model.rig->bones.size();i++){auto& bone=model.rig->bones[i];for(const auto& child:model.rig->bones)if(child.parent==static_cast<int>(i)){const auto tip=glm::vec3(bone.inverseBind*glm::inverse(child.inverseBind)*glm::vec4(0,0,0,1));if(glm::length(tip)>1e-6f){bone.tip=tip;break;}}}
    model.provenance["rig"]={{"profile","linear blend, 128 hierarchy bones, 8 normalized influences; bind world geometry"},{"sourcePreserved",true}};return indices;
}
SkinWeights importWeights(const ufbx_mesh& mesh,std::uint32_t index,const std::map<const ufbx_node*,std::uint16_t>& bones){
    SkinWeights out;if(!mesh.skin_deformers.count)return out;const auto* skin=mesh.skin_deformers.data[0];const auto vertex=mesh.vertex_indices.data[index];require(vertex<skin->vertices.count,"RIG_WEIGHT_VERTEX");const auto& range=skin->vertices.data[vertex];
    require(range.weight_begin<=skin->weights.count&&range.num_weights<=skin->weights.count-range.weight_begin,"RIG_WEIGHT_RANGE");std::map<std::uint16_t,double> merged;double total=0;
    for(std::uint32_t i=0;i<range.num_weights;i++){const auto& w=skin->weights.data[range.weight_begin+i];require(w.cluster_index<skin->clusters.count&&std::isfinite(w.weight)&&w.weight>=0,"RIG_IMPORT_WEIGHT");if(w.weight>0){const auto* bone=skin->clusters.data[w.cluster_index]->bone_node;require(bones.contains(bone),"RIG_BONE_REFERENCE");merged[bones.at(bone)]+=w.weight;total+=w.weight;}}
    require(merged.size()<=8&&std::isfinite(total),"RIG_INFLUENCE_LIMIT");std::vector<std::pair<std::uint16_t,double>> weights(merged.begin(),merged.end());std::sort(weights.begin(),weights.end(),[](const auto& a,const auto& b){return a.second!=b.second?a.second>b.second:a.first<b.first;});
    for(std::size_t i=0;i<weights.size();i++){out.joints[i]=weights[i].first;out.weights[i]=static_cast<float>(weights[i].second/total);}return out;
}
bool validateFace(const ufbx_mesh* mesh,ufbx_face face,bool allowNonPlanar=false){
    require(face.num_indices>=3&&face.num_indices<=4096,"MODEL_FACE_SIZE");std::vector<V> p;
    for(std::uint32_t i=0;i<face.num_indices;++i)p.push_back(vec(ufbx_get_vertex_vec3(&mesh->vertex_position,face.index_begin+i)));
    V sum{};for(std::size_t i=0;i<p.size();++i){auto c=cross(p[i],p[i+1==p.size()?0:i+1]);sum.x+=c.x;sum.y+=c.y;sum.z+=c.z;}
    const auto n=normal(sum);double extent=1;for(auto v:p)extent=std::max(extent,std::sqrt(dot(sub(v,p[0]),sub(v,p[0]))));
    bool nonPlanar=false;for(auto v:p)nonPlanar|=std::abs(dot(sub(v,p[0]),n))>1e-6*extent;require(!nonPlanar||allowNonPlanar,"NONPLANAR_FACE");
    const int axis=std::abs(n.x)>std::abs(n.y)?(std::abs(n.x)>std::abs(n.z)?0:2):(std::abs(n.y)>std::abs(n.z)?1:2);
    auto point=[&](V v){return axis==0?std::array{v.y,v.z}:axis==1?std::array{v.x,v.z}:std::array{v.x,v.y};};
    auto orientation=[](auto a,auto b,auto c){return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);};
    for(std::size_t i=0;i<p.size();++i)for(std::size_t j=i+1;j<p.size();++j){const auto ni=i+1==p.size()?0:i+1,nj=j+1==p.size()?0:j+1;if(i==j||ni==j||nj==i)continue;
        auto a=point(p[i]),b=point(p[ni]),c=point(p[j]),d=point(p[nj]);const auto abC=orientation(a,b,c),abD=orientation(a,b,d),cdA=orientation(c,d,a),cdB=orientation(c,d,b);
        const bool box=std::max(std::min(a[0],b[0]),std::min(c[0],d[0]))<=std::min(std::max(a[0],b[0]),std::max(c[0],d[0]))&&std::max(std::min(a[1],b[1]),std::min(c[1],d[1]))<=std::min(std::max(a[1],b[1]),std::max(c[1],d[1]));
        require(!(box&&abC*abD<=0&&cdA*cdB<=0),"SELF_INTERSECTING_FACE");
    }return nonPlanar;
}
}
ModelAsset importModel(std::span<const std::byte> bytes,std::string_view filename,const ObjImportOptions& obj,std::stop_token cancellation){
    auto checkCancelled=[&]{if(cancellation.stop_requested())throw std::runtime_error("MODEL_CANCELLED");};checkCancelled();
    require(std::isfinite(obj.scale)&&obj.scale>0,"OBJ_IMPORT_OPTIONS");
    require(!bytes.empty()&&bytes.size()<=64ull*1024*1024,"MODEL_BYTES_LIMIT");
    const auto extensionDot=filename.find_last_of('.');auto extension=extensionDot==std::string_view::npos?std::string{}:std::string(filename.substr(extensionDot));std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});require(extension==".obj"||extension==".fbx","MODEL_EXTENSION");
    require(extension==".obj"||(obj.scale==1&&!obj.zUp),"OBJ_OPTIONS_FOR_FBX");
    ufbx_load_opts options{};options.file_format=extension==".obj"||extension==".OBJ"?UFBX_FILE_FORMAT_OBJ:UFBX_FILE_FORMAT_FBX;
    if(extension==".obj"){options.obj_unit_meters=obj.scale;options.obj_axes=obj.zUp?ufbx_axes_right_handed_z_up:ufbx_axes_right_handed_y_up;}
    options.progress_cb.fn=[](void* user,const ufbx_progress*){return static_cast<const std::stop_token*>(user)->stop_requested()?UFBX_PROGRESS_CANCEL:UFBX_PROGRESS_CONTINUE;};options.progress_cb.user=&cancellation;
    options.generate_missing_normals=true;options.load_external_files=false;options.target_axes=ufbx_axes_right_handed_y_up;options.target_unit_meters=1.0;
    options.temp_allocator.memory_limit=128ull*1024*1024;options.result_allocator.memory_limit=128ull*1024*1024;
    ufbx_error error{};std::unique_ptr<ufbx_scene,decltype(&ufbx_free_scene)> scene(ufbx_load_memory(bytes.data(),bytes.size(),&options,&error),ufbx_free_scene);
    checkCancelled();if(!scene){char description[1024]{};ufbx_format_error(description,sizeof(description),&error);throw std::runtime_error(std::string("MODEL_PARSE: ")+description);}
    ModelAsset model;model.sourceName=std::string(filename);model.sourceBytes.assign(reinterpret_cast<const char*>(bytes.data()),bytes.size());model.sourceSHA256=sha256(model.sourceBytes);
    model.provenance={{"normalization","right-handed +Y up, 1 meter; geometry_to_world applied once"},{"originalUnitMeters",scene->settings.unit_meters},{"nodeTransforms",Json::array()},{"logicalControlPoints",0},{"sourceFaces",0}};
    if(extension==".obj")model.provenance["objOptions"]={{"scale",obj.scale},{"upAxis",obj.zUp?"Z":"Y"}};
    const auto bones=importRig(model,*scene);
    std::size_t controlPoints=0,faces=0,nonPlanarFaces=0;model.hasUV0=true;model.hasTangentFrame=true;
    for(std::size_t nodeIndex=0;nodeIndex<scene->nodes.count;++nodeIndex){checkCancelled();const auto* node=scene->nodes.data[nodeIndex];const auto* mesh=node->mesh;if(!mesh)continue;
        require(mesh->num_triangles<=(2000000-model.vertices.size())/3&&mesh->num_indices<=3000000,"MODEL_GEOMETRY_LIMIT");
        controlPoints+=mesh->num_vertices;faces+=mesh->num_faces;
        const auto& m=node->geometry_to_world;const auto nm=ufbx_matrix_for_normals(&m);const auto determinant=dot(vec(m.cols[0]),cross(vec(m.cols[1]),vec(m.cols[2])));require(std::abs(determinant)>1e-12,"SINGULAR_MODEL_TRANSFORM");
        model.hasUV0&=mesh->vertex_uv.exists;
        Json transform=Json::array();for(int column=0;column<4;++column){transform.push_back(m.cols[column].x);transform.push_back(m.cols[column].y);transform.push_back(m.cols[column].z);}model.provenance["nodeTransforms"].push_back({{"nodeId",node->element_id},{"matrix3x4",transform},{"name",text(node->name)}});
        const auto slotBase=static_cast<std::uint32_t>(model.materials.size());
        if(node->materials.count==0)model.materials.push_back("Default");else for(std::size_t i=0;i<node->materials.count;++i)model.materials.push_back(text(node->materials.data[i]->name));
        std::vector<std::uint32_t> triangles(std::max<std::size_t>(3,mesh->max_face_triangles*3));
        for(std::size_t faceIndex=0;faceIndex<mesh->faces.count;++faceIndex){checkCancelled();const auto face=mesh->faces.data[faceIndex];if(validateFace(mesh,face,bool(model.rig)))++nonPlanarFaces;const auto count=ufbx_triangulate_face(triangles.data(),triangles.size(),mesh,face);require(count==face.num_indices-2,"TRIANGULATION_FAILED");
            for(std::uint32_t triangle=0;triangle<count;++triangle){checkCancelled();std::array<SurfaceVertex,3> vertices;std::array<SkinWeights,3> influences;
                for(int corner=0;corner<3;++corner){const int winding=determinant<0?(corner==1?2:corner==2?1:0):corner;const auto sourceIndex=triangles[triangle*3+winding];if(model.rig)influences[corner]=importWeights(*mesh,sourceIndex,bones);const auto p=ufbx_transform_position(&m,ufbx_get_vertex_vec3(&mesh->vertex_position,sourceIndex));const auto n=ufbx_transform_direction(&nm,ufbx_get_vertex_vec3(&mesh->vertex_normal,sourceIndex));vertices[corner].position=floats(vec(p));vertices[corner].normal=floats(normal(vec(n)));if(mesh->vertex_uv.exists){const auto uv=ufbx_get_vertex_vec2(&mesh->vertex_uv,sourceIndex);require(std::isfinite(uv.x)&&std::isfinite(uv.y),"MODEL_UV_FINITE");vertices[corner].uv={float(uv.x),float(uv.y)};}}
                const auto p=[](const SurfaceVertex& v){return V{v.position[0],v.position[1],v.position[2]};};const auto e1=sub(p(vertices[1]),p(vertices[0])),e2=sub(p(vertices[2]),p(vertices[0]));
                require(dot(cross(e1,e2),cross(e1,e2))>1e-20,"DEGENERATE_TRIANGLE");
                const double du1=vertices[1].uv[0]-vertices[0].uv[0],dv1=vertices[1].uv[1]-vertices[0].uv[1],du2=vertices[2].uv[0]-vertices[0].uv[0],dv2=vertices[2].uv[1]-vertices[0].uv[1],det=du1*dv2-dv1*du2;
                model.hasTangentFrame&=mesh->vertex_uv.exists&&std::abs(det)>1e-12;
                for(std::size_t corner=0;corner<3;corner++){auto& v=vertices[corner];if(model.rig)model.rig->vertices.push_back(influences[corner]);require(std::isfinite(v.uv[0])&&std::isfinite(v.uv[1]),"MODEL_UV_FINITE");const V n{v.normal[0],v.normal[1],v.normal[2]};V tangent;if(std::abs(det)>1e-12)tangent={(e1.x*dv2-e2.x*dv1)/det,(e1.y*dv2-e2.y*dv1)/det,(e1.z*dv2-e2.z*dv1)/det};else tangent=cross(std::abs(n.y)<.9?V{0,1,0}:V{1,0,0},n);const double projection=dot(n,tangent);tangent=normal({tangent.x-n.x*projection,tangent.y-n.y*projection,tangent.z-n.z*projection});const auto t=floats(tangent);v.tangent={t[0],t[1],t[2],det<0?-1.f:1.f};model.indices.push_back(static_cast<std::uint32_t>(model.vertices.size()));model.vertices.push_back(v);}
                const auto material=mesh->face_material.count?mesh->face_material.data[faceIndex]:0;require(material<std::max<std::size_t>(1,node->materials.count),"MODEL_MATERIAL_SLOT");model.triangleSlots.push_back(slotBase+material);
            }
        }
    }
    require(!model.vertices.empty()&&model.vertices.size()*sizeof(SurfaceVertex)<=128ull*1024*1024,"EMPTY_OR_OVERSIZE_MODEL");model.provenance["logicalControlPoints"]=controlPoints;model.provenance["sourceFaces"]=faces;if(nonPlanarFaces)model.provenance["nonPlanarFacesTriangulated"]=nonPlanarFaces;
    if(options.file_format==UFBX_FILE_FORMAT_OBJ){std::istringstream stream(std::string(reinterpret_cast<const char*>(bytes.data()),bytes.size()));std::string line;while(std::getline(stream,line)){std::istringstream row(line);std::string kind;row>>kind;if(kind=="mtllib"){std::string dep;while(row>>dep){require(!dep.empty()&&dep.front()!='/'&&dep.front()!='\\'&&dep.find("..") == std::string::npos&&dep.find(':')==std::string::npos,"MODEL_REFERENCE_ESCAPE");model.dependencies.push_back(dep);}}}}
    checkCancelled();validateRig(model);return model;
}
Json modelJson(const ModelAsset& model){
    require(model.sourceBytes.size()<=64ull*1024*1024,"MODEL_SOURCE_BASE64_SIZE");
    std::size_t remaining=jsonEventLimit;
    auto charge=[&](std::size_t count,std::size_t cost=1){require(count<=remaining/cost,"MODEL_JSON_ITEMS_LIMIT");remaining-=count*cost;};
    // Descriptor fields and the four attribute arrays use the reader's container/key/scalar costs.
    charge(26+(model.sourceBytes.empty()?0:2));charge(model.vertices.size(),26);
    charge(model.indices.size());charge(model.triangleSlots.size());charge(model.materials.size());charge(model.dependencies.size());charge(jsonEventCount(model.provenance));
    Json rig;if(model.rig){charge(model.rig->vertices.size(),22);rig=rigJson(*model.rig);}
    Json vertices=Json::array();for(const auto& v:model.vertices)vertices.push_back({{"position",v.position},{"normal",v.normal},{"uv",v.uv},{"tangent",v.tangent}});
    Json data={{"sourceName",model.sourceName},{"sourceSHA256",model.sourceSHA256},{"indices",model.indices},{"triangleSlots",model.triangleSlots},{"materials",model.materials},{"dependencies",model.dependencies},{"provenance",model.provenance},{"hasUV0",model.hasUV0},{"hasTangentFrame",model.hasTangentFrame}};data["vertices"]=std::move(vertices);if(model.rig)data["rig"]=std::move(rig);if(!model.sourceBytes.empty())data["sourceBase64"]=base64(model.sourceBytes);jsonEventCount(data);return data;
}
ModelAsset modelFromJson(const Json& data){
    require((!data.contains("hasUV0")||data["hasUV0"].is_boolean())&&(!data.contains("hasTangentFrame")||data["hasTangentFrame"].is_boolean()),"MODEL_ATTRIBUTE_FLAGS");
    ModelAsset model;model.sourceName=data.at("sourceName").get<std::string>();model.sourceSHA256=data.at("sourceSHA256").get<std::string>();model.indices=unsignedIndices(data.at("indices"));model.triangleSlots=unsignedIndices(data.at("triangleSlots"));model.materials=data.at("materials").get<std::vector<std::string>>();model.dependencies=data.value("dependencies",std::vector<std::string>{});model.provenance=data.at("provenance");
    model.hasUV0=data.value("hasUV0",false);model.hasTangentFrame=data.value("hasTangentFrame",false);require(!model.hasTangentFrame||model.hasUV0,"MODEL_TANGENT_REQUIRES_UV");
    if(data.contains("sourceBase64")){model.sourceBytes=unbase64(data["sourceBase64"].get<std::string>());require(!model.sourceBytes.empty()&&sha256(model.sourceBytes)==model.sourceSHA256,"MODEL_SOURCE_HASH");}
    require(data.at("vertices").is_array()&&data.at("vertices").size()<=3000000,"MODEL_VERTEX_LIMIT");for(const auto& v:data["vertices"]){for(const auto& [field,count]:{std::pair{"position",3},std::pair{"normal",3},std::pair{"uv",2},std::pair{"tangent",4}})require(v.at(field).is_array()&&v.at(field).size()==count,"MODEL_VERTEX_COMPONENTS");SurfaceVertex vertex;vertex.position=v.at("position").get<std::array<float,3>>();vertex.normal=v.at("normal").get<std::array<float,3>>();vertex.uv=v.at("uv").get<std::array<float,2>>();vertex.tangent=v.at("tangent").get<std::array<float,4>>();for(auto value:vertex.position)require(std::isfinite(value),"MODEL_VERTEX_FINITE");for(auto value:vertex.normal)require(std::isfinite(value),"MODEL_NORMAL_FINITE");for(auto value:vertex.uv)require(std::isfinite(value),"MODEL_UV_FINITE");for(auto value:vertex.tangent)require(std::isfinite(value),"MODEL_TANGENT_FINITE");const V n{vertex.normal[0],vertex.normal[1],vertex.normal[2]},t{vertex.tangent[0],vertex.tangent[1],vertex.tangent[2]};require(dot(n,n)>1e-12,"MODEL_NORMAL_ZERO");if(model.hasTangentFrame)require(dot(t,t)>1e-12&&std::abs(dot(n,t))<1e-3*std::sqrt(dot(n,n)*dot(t,t))&&std::abs(vertex.tangent[3])==1,"MODEL_TANGENT_FRAME_INVALID");model.vertices.push_back(vertex);}
    require(!model.vertices.empty()&&model.indices.size()%3==0&&model.triangleSlots.size()==model.indices.size()/3,"MODEL_INDEX_COUNT");for(auto index:model.indices)require(index<model.vertices.size(),"MODEL_INDEX_RANGE");for(auto slot:model.triangleSlots)require(slot<model.materials.size(),"MODEL_SLOT_RANGE");if(data.contains("rig"))model.rig=rigFromJson(data.at("rig"));validateRig(model);return model;
}
}

namespace altang {
namespace {
void requireMesh(bool value,const char* code){if(!value)throw std::runtime_error(code);}
std::size_t integer(const Json& value,std::size_t maximum){
    requireMesh(value.is_number(),"SCENE_MESH_INTEGER");const double number=value.get<double>();
    requireMesh(std::isfinite(number)&&number>=0&&number<=maximum&&std::floor(number)==number,"SCENE_MESH_INTEGER");return static_cast<std::size_t>(number);
}
std::uint32_t word(std::string_view bytes,std::size_t offset,int size){
    std::uint32_t value=0;for(int i=0;i<size;i++)value|=std::uint32_t(static_cast<unsigned char>(bytes[offset+i]))<<(i*8);return value;
}
float scalar(std::string_view bytes,std::size_t offset){return std::bit_cast<float>(word(bytes,offset,4));}
std::string binary(const Json& payload,const char* type,int size){
    requireMesh(payload.at("componentType")==type&&payload.at("byteOrder")=="little-endian","SCENE_MESH_BINARY_LAYOUT");
    const auto count=integer(payload.at("count"),33554432/size),length=integer(payload.at("byteLength"),33554432);
    requireMesh(length==count*size,"SCENE_MESH_BINARY_LAYOUT");const auto& encoded=payload.at("base64").get_ref<const std::string&>();
    requireMesh(encoded.size()<=4*((length+2)/3),"SCENE_MESH_BINARY_SIZE");auto bytes=unbase64(encoded);requireMesh(bytes.size()==length,"SCENE_MESH_BINARY_SIZE");
    if(size==4&&std::string_view(type)=="Float32")for(std::size_t i=0;i<bytes.size();i+=4)requireMesh(std::isfinite(scalar(bytes,i)),"SCENE_MESH_FLOAT");
    return bytes;
}
void unique(const Json& rows){
    requireMesh(rows.is_array()&&!rows.empty(),"SCENE_MESH_ROWS");std::set<std::string> ids;
    for(const auto& row:rows){const auto id=row.at("id").get<std::string>();requireMesh(!id.empty()&&id.size()<=128&&ids.insert(id).second,"SCENE_MESH_ID");}
}
}
Json sceneMeshModelJson(const Json& asset){
    requireMesh(asset.at("kind")=="Mesh"&&asset.at("encoding")=="json","SCENE_MESH_ASSET");
    const auto& mesh=asset.at("data");const auto hash=asset.at("metadata").at("payloadSHA256").get<std::string>();
    requireMesh(canonical(mesh).size()<=64ull*1024*1024&&contentHash("mesh","1",mesh)==hash,"SCENE_MESH_HASH");
    requireMesh(mesh.at("layoutVersion")==1&&mesh.at("primitive")=="TRIANGLES","SCENE_MESH_LAYOUT");
    const auto count=integer(mesh.at("vertexCount"),1000000);requireMesh(count>0,"SCENE_MESH_LAYOUT");
    unique(mesh.at("vertexBuffers"));unique(mesh.at("slots"));unique(mesh.at("submeshes"));
    std::map<std::string,std::string> buffers;
    for(const auto& buffer:mesh.at("vertexBuffers"))buffers.emplace(buffer.at("id"),binary(buffer.at("payload"),"Float32",4));
    ModelAsset model;model.vertices.resize(count);model.sourceName="SourceMesh_"+hash;model.sourceSHA256=hash;model.provenance={{"profile","Source Mesh 48-byte layout"}};
    const auto& attributes=mesh.at("attributes");requireMesh(attributes.is_object()&&attributes.contains("position"),"SCENE_MESH_POSITION");
    for(auto item=attributes.begin();item!=attributes.end();++item){
        const auto& name=item.key();const auto& attribute=item.value();
        const auto components=name=="position"||name=="normal"?3:name=="uv0"?2:name=="tangent"?4:0;
        requireMesh(components>0&&attribute.at("components")==components,"SCENE_MESH_ATTRIBUTE");
        const auto buffer=buffers.find(attribute.at("bufferId").get<std::string>());requireMesh(buffer!=buffers.end(),"SCENE_MESH_ATTRIBUTE");
        const auto offset=integer(attribute.at("byteOffset"),buffer->second.size()),stride=integer(attribute.at("byteStride"),252),size=std::size_t(components)*4;
        requireMesh(offset%4==0&&stride%4==0&&stride>=size&&offset+size<=buffer->second.size()&&count-1<=(buffer->second.size()-offset-size)/stride,"SCENE_MESH_ATTRIBUTE");
        for(std::size_t i=0;i<count;i++){
            auto& vertex=model.vertices[i];auto* target=name=="position"?vertex.position.data():name=="normal"?vertex.normal.data():name=="uv0"?vertex.uv.data():vertex.tangent.data();
            for(int c=0;c<components;c++)target[c]=scalar(buffer->second,offset+i*stride+c*4);
        }
    }
    const auto& bounds=mesh.at("bounds");requireMesh(bounds.at("min").is_array()&&bounds.at("min").size()==3&&bounds.at("max").is_array()&&bounds.at("max").size()==3,"SCENE_MESH_BOUNDS");
    for(int c=0;c<3;c++){
        const double low=bounds.at("min")[c].get<double>(),high=bounds.at("max")[c].get<double>();requireMesh(std::isfinite(low)&&std::isfinite(high)&&std::isfinite(float(low))&&std::isfinite(float(high))&&low<=high,"SCENE_MESH_BOUNDS");
        for(const auto& vertex:model.vertices)requireMesh(vertex.position[c]>=low&&vertex.position[c]<=high,"SCENE_MESH_BOUNDS");
    }
    const auto& index=mesh.at("indexBuffer");const auto type=index.at("componentType").get<std::string>();requireMesh(type=="Uint16"||type=="Uint32","SCENE_MESH_INDEX_LAYOUT");
    const int size=type=="Uint16"?2:4;const auto indices=binary(index,type.c_str(),size);const auto indexCount=indices.size()/size;
    requireMesh(indexCount>0&&indexCount%3==0,"SCENE_MESH_INDEX_LAYOUT");model.indices.reserve(indexCount);
    for(std::size_t i=0;i<indexCount;i++){const auto value=word(indices,i*size,size);requireMesh(value<count&&value!=(size==2?65535u:4294967295u),"SCENE_MESH_INDEX_RANGE");model.indices.push_back(value);}
    std::map<std::string,std::uint32_t> slots;
    for(const auto& slot:mesh.at("slots")){const auto id=slot.at("id").get<std::string>();slots.emplace(id,static_cast<std::uint32_t>(model.materials.size()));model.materials.push_back(id);}
    std::vector<const Json*> submeshes;for(const auto& sub:mesh.at("submeshes"))submeshes.push_back(&sub);
    std::sort(submeshes.begin(),submeshes.end(),[&](auto a,auto b){return integer(a->at("indexOffset"),indexCount)<integer(b->at("indexOffset"),indexCount);});
    std::size_t end=0;model.triangleSlots.resize(indexCount/3);
    for(const auto* sub:submeshes){
        const auto first=integer(sub->at("indexOffset"),indexCount),length=integer(sub->at("indexCount"),indexCount);const auto slot=slots.find(sub->at("slotId").get<std::string>());
        requireMesh(slot!=slots.end()&&first==end&&first%3==0&&length>=3&&length%3==0&&length<=indexCount-first,"SCENE_MESH_SUBMESH");end+=length;
        std::fill(model.triangleSlots.begin()+first/3,model.triangleSlots.begin()+end/3,slot->second);
    }
    requireMesh(end==indexCount,"SCENE_MESH_SUBMESH");const auto flags=binary(mesh.at("faceFlags"),"Uint8",1);requireMesh(flags.size()==indexCount/3,"SCENE_MESH_FLAGS");
    model.hasUV0=true;model.hasTangentFrame=true;
    for(std::size_t i=0;i<flags.size();i++){
        const auto flag=static_cast<unsigned char>(flags[i]);requireMesh(flag<=7&&(!(flag&1)||attributes.contains("normal"))&&(!(flag&2)||attributes.contains("uv0"))&&(!(flag&4)||(attributes.contains("tangent")&&(flag&1)&&(flag&2))),"SCENE_MESH_FLAGS");
        model.hasUV0&=bool(flag&2);model.hasTangentFrame&=bool(flag&4);
        const auto& a=model.vertices[model.indices[i*3]],&b=model.vertices[model.indices[i*3+1]],&c=model.vertices[model.indices[i*3+2]];
        for(const auto* vertex:{&a,&b,&c}){
            double length=0;for(float value:vertex->normal)length+=double(value)*value;
            if(flag&1)requireMesh(std::sqrt(length)>=1e-6,"SCENE_MESH_FLAGS");
            if(flag&4){double dot=0,perpendicular=0;for(int k=0;k<3;k++)dot+=vertex->normal[k]*vertex->tangent[k]/std::sqrt(length);for(int k=0;k<3;k++){const double value=vertex->tangent[k]-dot*vertex->normal[k]/std::sqrt(length);perpendicular+=value*value;}requireMesh(std::sqrt(perpendicular)>=1e-6&&std::abs(vertex->tangent[3])==1,"SCENE_MESH_FLAGS");}
        }
        if(flag&4)requireMesh(std::abs((double(b.uv[0])-a.uv[0])*(double(c.uv[1])-a.uv[1])-(double(b.uv[1])-a.uv[1])*(double(c.uv[0])-a.uv[0]))>1e-8,"SCENE_MESH_FLAGS");
    }
    auto result=modelJson(model);const auto& metadata=asset.at("metadata");
    if(metadata.contains("import")&&metadata.at("import").is_object()&&metadata.at("import").contains("nativeImport")){
        const auto& original=metadata.at("import").at("nativeImport");
        if(original.is_object()&&original.contains("payloadSHA256")&&original.at("payloadSHA256").is_string()&&original.at("payloadSHA256")==hash)for(const char* key:{"sourceName","sourceSHA256","sourceBase64","materials","dependencies","provenance","hasUV0","hasTangentFrame"}){if(original.contains(key))result[key]=original.at(key);else result.erase(key);}
    }
    (void)modelFromJson(result);return result;
}
}
