#include <GL/glew.h>
#include "render/BaselineScene.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <climits>
#include <map>
#include <stdexcept>

namespace altang {
namespace {
void require(bool ok,const char* error){if(!ok)throw std::runtime_error(error);}
struct Mesh {
    GLuint vao{},vbo{},ebo{};GLsizei count{};
    std::vector<std::pair<std::size_t,GLsizei>> ranges;
    ~Mesh(){if(ebo)glDeleteBuffers(1,&ebo);if(vbo)glDeleteBuffers(1,&vbo);if(vao)glDeleteVertexArrays(1,&vao);}
    void upload(const ModelAsset& asset){
        require(!asset.vertices.empty()&&!asset.indices.empty()&&asset.indices.size()<=std::size_t(INT_MAX),"BASELINE_MESH");
        for(auto i:asset.indices)require(i<asset.vertices.size(),"BASELINE_INDEX");
        std::vector<std::vector<std::uint32_t>> slots(std::max<std::size_t>(1,asset.materials.size()));
        require(asset.indices.size()%3==0&&(asset.triangleSlots.empty()||asset.triangleSlots.size()==asset.indices.size()/3),"SCENE_SLOT_LAYOUT");
        for(std::size_t t=0;t<asset.indices.size()/3;++t){const auto slot=asset.triangleSlots.empty()?0:asset.triangleSlots[t];require(slot<slots.size(),"SCENE_SLOT_RANGE");slots[slot].insert(slots[slot].end(),asset.indices.begin()+t*3,asset.indices.begin()+t*3+3);}
        std::vector<std::uint32_t> indices;indices.reserve(asset.indices.size());
        for(const auto& slot:slots){ranges.emplace_back(indices.size(),GLsizei(slot.size()));indices.insert(indices.end(),slot.begin(),slot.end());}
        glGenVertexArrays(1,&vao);glGenBuffers(1,&vbo);glGenBuffers(1,&ebo);glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,GLsizeiptr(asset.vertices.size()*sizeof(SurfaceVertex)),asset.vertices.data(),GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);glBufferData(GL_ELEMENT_ARRAY_BUFFER,GLsizeiptr(asset.indices.size()*sizeof(std::uint32_t)),indices.data(),GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(SurfaceVertex),reinterpret_cast<void*>(offsetof(SurfaceVertex,position)));
        glEnableVertexAttribArray(1);glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(SurfaceVertex),reinterpret_cast<void*>(offsetof(SurfaceVertex,normal)));
        glBindVertexArray(0);glBindBuffer(GL_ARRAY_BUFFER,0);count=GLsizei(asset.indices.size());
        require(glGetError()==GL_NO_ERROR,"BASELINE_UPLOAD");
    }
};
GLuint shader(GLenum kind,const std::string& source){
    GLuint id=glCreateShader(kind);const char* text=source.c_str();glShaderSource(id,1,&text,nullptr);glCompileShader(id);
    GLint ok{};glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
    if(!ok){char log[2048]{};glGetShaderInfoLog(id,sizeof(log),nullptr,log);glDeleteShader(id);throw std::runtime_error(std::string("BASELINE_SHADER: ")+log);}return id;
}
struct Program {
    GLuint id{};
    ~Program(){if(id)glDeleteProgram(id);}
    void create(const std::filesystem::path& resources){
        const auto vertex=readFile(resources/"baseline/surface.vert"),fragment=readFile(resources/"baseline/surface.frag");
        GLuint vs=shader(GL_VERTEX_SHADER,vertex),fs{};
        try{fs=shader(GL_FRAGMENT_SHADER,fragment);}catch(...){glDeleteShader(vs);throw;}
        id=glCreateProgram();glAttachShader(id,vs);glAttachShader(id,fs);glLinkProgram(id);glDeleteShader(vs);glDeleteShader(fs);
        GLint ok{};glGetProgramiv(id,GL_LINK_STATUS,&ok);require(ok!=0,"BASELINE_LINK");
    }
};
}

struct BaselineScene::Impl {
    Mesh stone,field;Program program;
    GLuint framebuffer{},color{},depth{};int width{},height{};
    struct Bound {
        std::shared_ptr<Mesh> mesh;glm::mat4 model{1};std::vector<glm::vec3> colors;
    };
    std::optional<Bound> boundField;
    std::map<std::string,Bound> boundStones;
    Json bindings={{"field",false},{"roles",Json::array()},{"meshes",0}};
    glm::mat4 fieldFit{1};
    explicit Impl(const std::filesystem::path& resources){
        program.create(resources);stone.upload(stoneMesh());
        const auto source=readFile(resources/"examples/provided-static-7400.fbx");
        const auto model=importModel(std::as_bytes(std::span(source.data(),source.size())),"provided-static-7400.fbx");
        glm::vec3 low(INFINITY),high(-INFINITY);
        for(const auto& v:model.vertices){const glm::vec3 p(v.position[0],v.position[1],v.position[2]);low=glm::min(low,p);high=glm::max(high,p);}
        const auto extent=high-low;require(extent.x>0&&extent.y>0&&extent.z>0,"BASELINE_FIELD_BOUNDS");
        fieldFit=glm::scale(glm::mat4(1),glm::vec3(9.6f,.18f,6.f)/extent)*glm::translate(glm::mat4(1),glm::vec3(-(low.x+high.x)/2,-high.y,-(low.z+high.z)/2));
        field.upload(model);
    }
    ~Impl(){if(depth)glDeleteRenderbuffers(1,&depth);if(color)glDeleteTextures(1,&color);if(framebuffer)glDeleteFramebuffers(1,&framebuffer);}
    void target(int w,int h){
        require(w>=64&&h>=64&&w<=1920&&h<=1080,"BASELINE_SIZE");
        if(width==w&&height==h)return;
        if(!framebuffer){glGenFramebuffers(1,&framebuffer);glGenTextures(1,&color);glGenRenderbuffers(1,&depth);}
        glBindFramebuffer(GL_FRAMEBUFFER,framebuffer);glBindTexture(GL_TEXTURE_2D,color);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
        glBindRenderbuffer(GL_RENDERBUFFER,depth);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,w,h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
        const auto status=glCheckFramebufferStatus(GL_FRAMEBUFFER);glBindFramebuffer(GL_FRAMEBUFFER,0);
        require(status==GL_FRAMEBUFFER_COMPLETE&&glGetError()==GL_NO_ERROR,"BASELINE_TARGET");width=w;height=h;
    }
    void draw(const Mesh& mesh,const glm::mat4& model,const glm::mat4& vp,glm::vec3 tint,bool lit,const std::vector<glm::vec3>* colors=nullptr){
        const auto mvp=vp*model;const auto normal=glm::transpose(glm::inverse(glm::mat3(model)));
        glUniformMatrix4fv(glGetUniformLocation(program.id,"uMVP"),1,GL_FALSE,glm::value_ptr(mvp));
        glUniformMatrix3fv(glGetUniformLocation(program.id,"uNormal"),1,GL_FALSE,glm::value_ptr(normal));
        glUniform3fv(glGetUniformLocation(program.id,"uColor"),1,glm::value_ptr(tint));
        glUniform1i(glGetUniformLocation(program.id,"uLit"),lit?1:0);
        glBindVertexArray(mesh.vao);
        if(colors){for(std::size_t i=0;i<mesh.ranges.size();++i){glUniform3fv(glGetUniformLocation(program.id,"uColor"),1,glm::value_ptr(colors->at(i)));const auto [offset,count]=mesh.ranges[i];glDrawElements(GL_TRIANGLES,count,GL_UNSIGNED_INT,reinterpret_cast<void*>(offset*sizeof(std::uint32_t)));}}
        else glDrawElements(GL_TRIANGLES,mesh.count,GL_UNSIGNED_INT,nullptr);
    }
};
BaselineCamera baselineCamera(bool threeD,int width,int height){
    require(width>=64&&height>=64&&width<=1920&&height<=1080,"BASELINE_SIZE");
    const float aspect=float(width)/height;
    const auto projection=threeD?glm::perspective(glm::radians(45.f),aspect,.05f,100.f):glm::ortho(-5.1f,5.1f,-5.1f/aspect,5.1f/aspect,.05f,100.f);
    const auto view=threeD?glm::lookAt(glm::vec3(7,9,9),glm::vec3(0),glm::vec3(0,1,0)):glm::lookAt(glm::vec3(0,10,0),glm::vec3(0),glm::vec3(0,0,-1));
    const auto inverse=glm::inverse(view);
    return {projection,view,threeD?glm::vec3(7,9,9):glm::vec3(0,10,0),glm::vec3(inverse[0]),glm::vec3(inverse[1])};
}
glm::mat4 baselineViewProjection(bool threeD,int width,int height){const auto camera=baselineCamera(threeD,width,height);return camera.projection*camera.view;}
std::optional<std::array<double,2>> baselineLogicalPoint(double x,double y,int width,int height){
    if(!std::isfinite(x)||!std::isfinite(y)||x<0||y<0||x>width||y>height)return {};
    const auto inverse=glm::inverse(baselineViewProjection(true,width,height));
    auto a=inverse*glm::vec4(float(2*x/width-1),float(1-2*y/height),-1,1),b=inverse*glm::vec4(float(2*x/width-1),float(1-2*y/height),1,1);
    a/=a.w;b/=b.w;const auto direction=glm::vec3(b-a);if(std::abs(direction.y)<1e-7f)return {};
    const float t=-a.y/direction.y;if(t<0||t>1)return {};const auto point=glm::vec3(a)+direction*t;
    const double lx=480+point.x*100,ly=300+point.z*100;
    if(lx<0||ly<0||lx>960||ly>600)return {};return std::array{lx,ly};
}
BaselineScene::BaselineScene(const std::filesystem::path& resources):impl_(std::make_unique<Impl>(resources)){}
BaselineScene::~BaselineScene()=default;
void BaselineScene::setBindings(const Json& definition){
    require(definition.is_object()&&definition.at("meshes").is_array()&&definition.at("meshes").size()<=21&&definition.at("stones").is_array()&&definition.at("stones").size()<=20,"SCENE_BINDINGS");
    std::map<std::string,std::shared_ptr<Mesh>> meshes;
    for(const auto& asset:definition.at("meshes")){
        const auto hash=asset.at("metadata").at("payloadSHA256").get<std::string>();require(!meshes.contains(hash),"SCENE_DUPLICATE_MESH");
        const auto model=modelFromJson(sceneMeshModelJson(asset));require(!model.rig,"SCENE_STATIC_ONLY");
        auto mesh=std::make_shared<Mesh>();mesh->upload(model);meshes.emplace(hash,std::move(mesh));
    }
    const auto surface=[&](const Json& value){
        Impl::Bound result;const auto found=meshes.find(value.at("mesh").get<std::string>());require(found!=meshes.end(),"SCENE_MESH_REFERENCE");result.mesh=found->second;
        const auto& m=value.at("model");require(m.is_array()&&m.size()==16,"SCENE_MODEL_MATRIX");
        for(std::size_t i=0;i<16;++i){const double n=m[i].get<double>();require(std::isfinite(n)&&std::abs(n)<=1000000,"SCENE_MODEL_MATRIX");glm::value_ptr(result.model)[i]=float(n);}
        require(std::abs(glm::determinant(result.model))>1e-8f&&std::abs(result.model[0][3])+std::abs(result.model[1][3])+std::abs(result.model[2][3])+std::abs(result.model[3][3]-1)<1e-5f,"SCENE_MODEL_MATRIX");
        const auto& colors=value.at("colors");require(colors.is_array()&&colors.size()==result.mesh->ranges.size(),"SCENE_SLOT_COLORS");
        for(const auto& color:colors){require(color.is_array()&&color.size()==3,"SCENE_SLOT_COLOR");glm::vec3 tint;for(int c=0;c<3;++c){const double n=color[c].get<double>();require(std::isfinite(n)&&n>=0&&n<=1,"SCENE_SLOT_COLOR");tint[c]=float(n);}result.colors.push_back(tint);}
        return result;
    };
    std::optional<Impl::Bound> field;if(!definition.at("field").is_null())field=surface(definition.at("field"));
    std::map<std::string,Impl::Bound> stones;Json roles=Json::array();
    for(const auto& row:definition.at("stones")){
        const auto side=row.at("side").get<std::string>();const auto number=row.at("number").get<int>();require((side=="P"||side=="E")&&number>=1&&number<=10,"SCENE_STONE_ROLE");
        const auto key=side+":"+std::to_string(number);require(!stones.contains(key),"SCENE_DUPLICATE_ROLE");stones.emplace(key,surface(row));roles.push_back(key);
    }
    Json info={{"field",bool(field)},{"roles",roles},{"meshes",meshes.size()},{"digest",sha256(canonical(definition))}};
    impl_->boundField.swap(field);impl_->boundStones.swap(stones);impl_->bindings.swap(info);
}
Json BaselineScene::bindingInfo()const{return impl_->bindings;}

void BaselineScene::render(std::span<const DisplayStone> stones,bool threeD,int width,int height,bool overlayOnly){
    require(!overlayOnly||!threeD,"SCENE_OVERLAY_MODE");
    require(stones.size()<=20,"BASELINE_STONE_COUNT");
    for(const auto& stone:stones)require(std::isfinite(stone.x)&&std::isfinite(stone.y)&&std::isfinite(stone.radius)&&stone.radius>0&&stone.radius<=480,"BASELINE_STONE");
    auto& p=*impl_;p.target(width,height);glBindFramebuffer(GL_FRAMEBUFFER,p.framebuffer);glViewport(0,0,width,height);
    glDisable(GL_SCISSOR_TEST);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);
    glClearColor(overlayOnly?0.f:.07f,overlayOnly?0.f:.10f,overlayOnly?0.f:.15f,overlayOnly?0.f:1.f);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);glUseProgram(p.program.id);
    const auto vp=overlayOnly?glm::ortho(-4.8f,4.8f,-3.f,3.f,.05f,100.f)*glm::lookAt(glm::vec3(0,10,0),glm::vec3(0),glm::vec3(0,0,-1)):baselineViewProjection(threeD,width,height);
    if(p.boundField)p.draw(*p.boundField->mesh,p.boundField->model,vp,{1,1,1},threeD,&p.boundField->colors);
    else if(!overlayOnly)p.draw(p.field,p.fieldFit,vp,{.42f,.28f,.15f},threeD);
    for(const auto& stone:stones){
        const auto role=std::string(stone.enemy?"E:":"P:")+std::to_string(stone.number);
        const auto bound=p.boundStones.find(role);
        if(!stone.boss&&bound!=p.boundStones.end()){
            const auto model=glm::translate(glm::mat4(1),gameWorld(stone.x,stone.y))*bound->second.model;
            p.draw(*bound->second.mesh,model,vp,{1,1,1},threeD,&bound->second.colors);continue;
        }
        if(overlayOnly)continue;
        const auto model=glm::translate(glm::mat4(1),gameWorld(stone.x,stone.y,.015))*glm::scale(glm::mat4(1),glm::vec3(float(stone.radius*.01)));
        p.draw(p.stone,model,vp,stone.enemy?glm::vec3(.10f,.13f,.18f):glm::vec3(.88f,.91f,.95f),threeD);
    }
    glBindVertexArray(0);glUseProgram(0);glBindFramebuffer(GL_FRAMEBUFFER,0);
    require(glGetError()==GL_NO_ERROR,"BASELINE_RENDER");
}
void BaselineScene::present(int width,int height)const{
    auto& p=*impl_;glBindFramebuffer(GL_READ_FRAMEBUFFER,p.framebuffer);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
    glBlitFramebuffer(0,0,p.width,p.height,0,0,width,height,GL_COLOR_BUFFER_BIT,GL_LINEAR);glBindFramebuffer(GL_FRAMEBUFFER,0);
    require(glGetError()==GL_NO_ERROR,"BASELINE_PRESENT");
}
std::vector<unsigned char> BaselineScene::pixels()const{
    auto& p=*impl_;require(p.width>0&&p.height>0,"BASELINE_NOT_RENDERED");
    std::vector<unsigned char> result(std::size_t(p.width)*p.height*4);glBindFramebuffer(GL_FRAMEBUFFER,p.framebuffer);
    glReadPixels(0,0,p.width,p.height,GL_RGBA,GL_UNSIGNED_BYTE,result.data());glBindFramebuffer(GL_FRAMEBUFFER,0);
    require(glGetError()==GL_NO_ERROR,"BASELINE_READBACK");
    const auto stride=std::size_t(p.width)*4;
    for(int y=0;y<p.height/2;++y)std::swap_ranges(result.begin()+y*stride,result.begin()+(y+1)*stride,result.begin()+(p.height-1-y)*stride);
    return result;
}
}
