#include "SurfaceRenderer.h"
#include <unordered_set>
#include "ShaderReflection.h"
#include "WebSchema.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace altang {
namespace {
RenderStats stats;
RenderPeaks peaks;
constexpr std::size_t effectCapacity=65536,effectBytes=effectCapacity*sizeof(EffectVertex),uiAtlasBytes=1024ull*4096*4*2;
void reserve(std::size_t n,ResourceDomain domain=ResourceDomain::Game){const auto used=domain==ResourceDomain::Game?stats.gameBytes:stats.editorBytes,limit=domain==ResourceDomain::Game?gameRenderReserveBytes:editorGpuBudgetBytes;if(used>limit||n>limit-used)throw std::runtime_error(domain==ResourceDomain::Game?"GPU_BUDGET_GAME_RESERVE":"GPU_BUDGET_EDITOR_128_MIB");}
void charge(std::size_t n,ResourceDomain domain){stats.gpuBytes+=n;(domain==ResourceDomain::Game?stats.gameBytes:stats.editorBytes)+=n;peaks.game=std::max(peaks.game,stats.gameBytes);peaks.editor=std::max(peaks.editor,stats.editorBytes);peaks.total=std::max(peaks.total,stats.gpuBytes);}
void release(std::size_t n,ResourceDomain domain){stats.gpuBytes-=n;(domain==ResourceDomain::Game?stats.gameBytes:stats.editorBytes)-=n;}
std::size_t targetBytes(int width,int height,int samples,bool depth){if(width<1||height<1||width>8192||height>8192)throw std::runtime_error("FBO_DIMENSIONS");GLint maxSamples=1;glGetIntegerv(GL_MAX_SAMPLES,&maxSamples);if((samples!=1&&samples!=2&&samples!=4&&samples!=8)||samples>maxSamples)throw std::runtime_error("MSAA_SAMPLES_UNSUPPORTED");return std::size_t(width)*height*(4+(depth?4:0)+(samples>1?8*samples:0));}
void checkGL(){auto e=glGetError();if(e!=GL_NO_ERROR)throw std::runtime_error("GL_ERROR:"+std::to_string(e));}
struct State {
    GLint draw{},read{},viewport[4]{},program{},vao{},buffer{},renderbuffer{},active{},texture[16]{},sampler[16]{},depthFunc{},cullFace{},frontFace{},srcRgb{},dstRgb{},srcAlpha{},dstAlpha{},equationRgb{},equationAlpha{},pack{},unpack{},unpackBuffer{},rowLength{},skipPixels{},skipRows{};
    GLboolean depth{},cull{},blend{},scissor{},srgb{},multisample{},alphaCoverage{},sampleCoverage{},polygonOffset{},depthMask{},colorMask[4]{};GLfloat clearColor[4]{},polygonFactor{},polygonUnits{};
    State(){
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_VIEWPORT,viewport);
        glGetIntegerv(GL_CURRENT_PROGRAM,&program);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&buffer);glGetIntegerv(GL_RENDERBUFFER_BINDING,&renderbuffer);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
        for(int i=0;i<16;i++){glActiveTexture(GL_TEXTURE0+i);glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture[i]);glGetIntegeri_v(GL_SAMPLER_BINDING,i,&sampler[i]);}glActiveTexture(active);
        depth=glIsEnabled(GL_DEPTH_TEST);cull=glIsEnabled(GL_CULL_FACE);blend=glIsEnabled(GL_BLEND);scissor=glIsEnabled(GL_SCISSOR_TEST);srgb=glIsEnabled(GL_FRAMEBUFFER_SRGB);multisample=glIsEnabled(GL_MULTISAMPLE);alphaCoverage=glIsEnabled(GL_SAMPLE_ALPHA_TO_COVERAGE);sampleCoverage=glIsEnabled(GL_SAMPLE_COVERAGE);polygonOffset=glIsEnabled(GL_POLYGON_OFFSET_FILL);glGetFloatv(GL_POLYGON_OFFSET_FACTOR,&polygonFactor);glGetFloatv(GL_POLYGON_OFFSET_UNITS,&polygonUnits);
        glGetIntegerv(GL_DEPTH_FUNC,&depthFunc);glGetBooleanv(GL_DEPTH_WRITEMASK,&depthMask);glGetBooleanv(GL_COLOR_WRITEMASK,colorMask);glGetFloatv(GL_COLOR_CLEAR_VALUE,clearColor);
        glGetIntegerv(GL_CULL_FACE_MODE,&cullFace);glGetIntegerv(GL_FRONT_FACE,&frontFace);glGetIntegerv(GL_BLEND_SRC_RGB,&srcRgb);glGetIntegerv(GL_BLEND_DST_RGB,&dstRgb);glGetIntegerv(GL_BLEND_SRC_ALPHA,&srcAlpha);glGetIntegerv(GL_BLEND_DST_ALPHA,&dstAlpha);glGetIntegerv(GL_BLEND_EQUATION_RGB,&equationRgb);glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&equationAlpha);glGetIntegerv(GL_PACK_ALIGNMENT,&pack);glGetIntegerv(GL_UNPACK_ALIGNMENT,&unpack);glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpackBuffer);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&rowLength);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&skipPixels);glGetIntegerv(GL_UNPACK_SKIP_ROWS,&skipRows);
    }
    ~State(){
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);glBindFramebuffer(GL_READ_FRAMEBUFFER,read);glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);glUseProgram(program);glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,buffer);glBindRenderbuffer(GL_RENDERBUFFER,renderbuffer);
        for(int i=0;i<16;i++){glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,texture[i]);glBindSampler(i,sampler[i]);}glActiveTexture(active);
        auto enable=[](GLenum flag,GLboolean on){if(on)glEnable(flag);else glDisable(flag);};enable(GL_DEPTH_TEST,depth);enable(GL_CULL_FACE,cull);enable(GL_BLEND,blend);enable(GL_SCISSOR_TEST,scissor);enable(GL_FRAMEBUFFER_SRGB,srgb);enable(GL_MULTISAMPLE,multisample);enable(GL_SAMPLE_ALPHA_TO_COVERAGE,alphaCoverage);enable(GL_SAMPLE_COVERAGE,sampleCoverage);enable(GL_POLYGON_OFFSET_FILL,polygonOffset);glPolygonOffset(polygonFactor,polygonUnits);
        glDepthFunc(depthFunc);glDepthMask(depthMask);glColorMask(colorMask[0],colorMask[1],colorMask[2],colorMask[3]);glClearColor(clearColor[0],clearColor[1],clearColor[2],clearColor[3]);glCullFace(cullFace);glFrontFace(frontFace);glBlendFuncSeparate(srcRgb,dstRgb,srcAlpha,dstAlpha);glBlendEquationSeparate(equationRgb,equationAlpha);glPixelStorei(GL_PACK_ALIGNMENT,pack);glPixelStorei(GL_UNPACK_ALIGNMENT,unpack);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpackBuffer);glPixelStorei(GL_UNPACK_ROW_LENGTH,rowLength);glPixelStorei(GL_UNPACK_SKIP_PIXELS,skipPixels);glPixelStorei(GL_UNPACK_SKIP_ROWS,skipRows);
    }
};
GLuint shader(GLenum type,std::string_view source){
    GLuint id=glCreateShader(type);if(!id)throw std::runtime_error("SHADER_ALLOC");
    const auto* p=source.data();const auto n=static_cast<GLint>(source.size());glShaderSource(id,1,&p,&n);glCompileShader(id);GLint ok=0;glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
    if(!ok){GLint length=0;glGetShaderiv(id,GL_INFO_LOG_LENGTH,&length);std::string message(std::max(length,1),0);glGetShaderInfoLog(id,length,nullptr,message.data());glDeleteShader(id);throw std::runtime_error("SHADER_COMPILE:"+message);}return id;
}
void mat4(const Program& p,const char* name,const glm::mat4& m){glUniformMatrix4fv(p.uniform(name),1,GL_FALSE,glm::value_ptr(m));}
void vec3(const Program& p,const char* name,glm::vec3 v){glUniform3fv(p.uniform(name),1,glm::value_ptr(v));}
void vec2(const Program& p,const char* name,glm::vec2 v){glUniform2fv(p.uniform(name),1,glm::value_ptr(v));}
std::string alphaShader(std::string source,bool depth){
    const auto version=source.find('\n');source.insert(version+1,"uniform int u_AlphaMode;\nuniform float u_AlphaCutoff;\n");
    const std::string alpha="float graphAlpha=clamp(v41,0.0,1.0);";const auto pos=source.find(alpha);
    if(pos==std::string::npos)throw std::runtime_error("PBR_ALPHA_TEMPLATE");
    source.insert(pos+alpha.size(),"\nif(u_AlphaMode==1 && graphAlpha<u_AlphaCutoff)discard;\n");
    if(!depth){const auto end=source.rfind(",1.0);");if(end==std::string::npos)throw std::runtime_error("PBR_OUTPUT_TEMPLATE");source.replace(end,6,",u_AlphaMode==2?graphAlpha:1.0);");}
    return source;
}
std::string legacyVertex(std::string source){source.insert(source.find('\n')+1,"uniform float u_ModelParity;\n");const std::string old="vHandedness = aTangent.w;";const auto pos=source.find(old);if(pos==std::string::npos)throw std::runtime_error("LEGACY_TANGENT_TEMPLATE");source.replace(pos,old.size(),"vHandedness = aTangent.w*u_ModelParity;");return source;}
std::string legacyFragment(std::string source){source.insert(source.find('\n')+1,"uniform int u_AlphaMode;\nuniform float u_AlphaCutoff;\n");const std::string main="void main() {";const auto pos=source.find(main);if(pos==std::string::npos)throw std::runtime_error("LEGACY_FRAGMENT_TEMPLATE");source.insert(pos+main.size(),"\nfloat nativeAlpha=uBaseColor.a*texture(uBaseColorMap,vUV,uMipBias).a;if(u_AlphaMode==1&&nativeAlpha<u_AlphaCutoff)discard;\n");const std::string old=",uBaseColor.a);",replacement=",u_AlphaMode==2?nativeAlpha:1.0);";std::size_t at=0;while((at=source.find(old,at))!=std::string::npos){source.replace(at,old.size(),replacement);at+=replacement.size();}return source;}
constexpr auto fullscreen=R"(#version 330 core
out vec2 v_UV;void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);v_UV=p;gl_Position=vec4(p*2.0-1.0,0,1);})";
constexpr auto outputFragment=R"(#version 330 core
in vec2 v_UV;uniform sampler2D u_Image;uniform bool u_Encode;layout(location=0)out vec4 o_Color;
vec3 encode(vec3 x){return mix(1.055*pow(max(x,vec3(0)),vec3(1.0/2.4))-.055,12.92*x,lessThanEqual(x,vec3(.0031308)));}
void main(){vec4 c=texture(u_Image,v_UV);o_Color=vec4(u_Encode?encode(c.rgb):c.rgb,1.0);})";
}
RenderStats renderStats(){return stats;}
RenderPeaks renderPeaks(){return peaks;}
struct Mesh::SkinSource {
    GLuint vao{},surface{},weights{},palette{},program{};std::size_t bytes{};ResourceDomain domain;
    SkinSource(const ModelAsset& model,ResourceDomain d):domain(d){
        static_assert(sizeof(SkinWeights)==48);bytes=model.vertices.size()*(sizeof(SurfaceVertex)+sizeof(SkinWeights))+128*sizeof(glm::mat4);reserve(bytes,domain);State guard;GLuint vertex=0;
        constexpr auto code=R"(#version 330 core
layout(location=0)in vec3 aPosition;layout(location=1)in vec3 aNormal;layout(location=2)in vec2 aUV;layout(location=3)in vec4 aTangent;
layout(location=8)in uvec4 aJoints0;layout(location=9)in vec4 aWeights0;layout(location=10)in uvec4 aJoints1;layout(location=11)in vec4 aWeights1;
layout(std140)uniform RigPalette{mat4 uPalette[128];};
out vec3 skPosition;out vec3 skNormal;out vec2 skUV;out vec4 skTangent;
void main(){
mat4 skin=mat4(0.0);float sum=0.0;
for(int i=0;i<4;i++){if(aWeights0[i]>0.0){skin+=uPalette[aJoints0[i]]*aWeights0[i];sum+=aWeights0[i];}if(aWeights1[i]>0.0){skin+=uPalette[aJoints1[i]]*aWeights1[i];sum+=aWeights1[i];}}
if(sum==0.0)skin=mat4(1.0);mat3 linear=mat3(skin);vec3 n=normalize(transpose(inverse(linear))*aNormal);vec3 t=linear*aTangent.xyz;t=normalize(t-n*dot(n,t));
skPosition=(skin*vec4(aPosition,1.0)).xyz;skNormal=n;skUV=aUV;skTangent=vec4(t,aTangent.w*(determinant(linear)<0.0?-1.0:1.0));gl_Position=vec4(skPosition,1.0);
})";
        try{
            vertex=shader(GL_VERTEX_SHADER,code);program=glCreateProgram();if(!program)throw std::runtime_error("RIG_PROGRAM_ALLOC");glAttachShader(program,vertex);const char* varying[]={"skPosition","skNormal","skUV","skTangent"};glTransformFeedbackVaryings(program,4,varying,GL_INTERLEAVED_ATTRIBS);glLinkProgram(program);GLint linked=0;glGetProgramiv(program,GL_LINK_STATUS,&linked);if(!linked)throw std::runtime_error("RIG_PROGRAM_LINK");glDetachShader(program,vertex);glDeleteShader(vertex);vertex=0;
            const auto block=glGetUniformBlockIndex(program,"RigPalette");if(block==GL_INVALID_INDEX)throw std::runtime_error("RIG_PALETTE_ABI");GLint blockSize=0;glGetActiveUniformBlockiv(program,block,GL_UNIFORM_BLOCK_DATA_SIZE,&blockSize);if(blockSize!=8192)throw std::runtime_error("RIG_PALETTE_ABI");glUniformBlockBinding(program,block,0);
            const std::array<GLenum,4> types{GL_FLOAT_VEC3,GL_FLOAT_VEC3,GL_FLOAT_VEC2,GL_FLOAT_VEC4};for(GLuint i=0;i<4;i++){char name[32]{};GLsizei length=0;GLint size=0;GLenum type=0;glGetTransformFeedbackVarying(program,i,32,&length,&size,&type,name);if(type!=types[i]||size!=1||std::string(name)!=varying[i])throw std::runtime_error("RIG_SURFACE_ABI");}
            glGenVertexArrays(1,&vao);glGenBuffers(1,&surface);glGenBuffers(1,&weights);glGenBuffers(1,&palette);if(!vao||!surface||!weights||!palette)throw std::runtime_error("RIG_BUFFER_ALLOC");glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,surface);glBufferData(GL_ARRAY_BUFFER,model.vertices.size()*sizeof(SurfaceVertex),model.vertices.data(),GL_STATIC_DRAW);
            constexpr int sizes[]={3,3,2,4};constexpr std::size_t offsets[]={0,12,24,32};for(GLuint i=0;i<4;i++){glEnableVertexAttribArray(i);glVertexAttribPointer(i,sizes[i],GL_FLOAT,GL_FALSE,sizeof(SurfaceVertex),reinterpret_cast<void*>(offsets[i]));}
            glBindBuffer(GL_ARRAY_BUFFER,weights);glBufferData(GL_ARRAY_BUFFER,model.rig->vertices.size()*sizeof(SkinWeights),model.rig->vertices.data(),GL_STATIC_DRAW);
            for(GLuint i=0;i<2;i++){glEnableVertexAttribArray(8+i*2);glVertexAttribIPointer(8+i*2,4,GL_UNSIGNED_SHORT,sizeof(SkinWeights),reinterpret_cast<void*>(std::size_t(i)*8));glEnableVertexAttribArray(9+i*2);glVertexAttribPointer(9+i*2,4,GL_FLOAT,GL_FALSE,sizeof(SkinWeights),reinterpret_cast<void*>(16+std::size_t(i)*16));}
            glBindBuffer(GL_ARRAY_BUFFER,palette);glBufferData(GL_ARRAY_BUFFER,8192,nullptr,GL_STREAM_DRAW);checkGL();stats.buffers+=3;++stats.vertexArrays;++stats.programs;charge(bytes,domain);
        }catch(...){if(vertex)glDeleteShader(vertex);if(program)glDeleteProgram(program);glDeleteBuffers(1,&palette);glDeleteBuffers(1,&weights);glDeleteBuffers(1,&surface);glDeleteVertexArrays(1,&vao);throw;}
    }
    ~SkinSource(){glDeleteProgram(program);glDeleteBuffers(1,&palette);glDeleteBuffers(1,&weights);glDeleteBuffers(1,&surface);glDeleteVertexArrays(1,&vao);stats.buffers-=3;--stats.programs;--stats.vertexArrays;release(bytes,domain);}
    void apply(GLuint destination,std::size_t count,const RigPose& pose){
        if(pose.palette.empty()||pose.palette.size()>128)throw std::runtime_error("RIG_PALETTE_COUNT");
        struct Bindings{
            GLint uniform{},feedback{},uniform0{},feedback0{};GLint64 uniformStart{},uniformSize{},feedbackStart{},feedbackSize{};GLboolean discard{};
            Bindings(){glGetIntegerv(GL_UNIFORM_BUFFER_BINDING,&uniform);glGetIntegerv(GL_TRANSFORM_FEEDBACK_BUFFER_BINDING,&feedback);glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING,0,&uniform0);glGetIntegeri_v(GL_TRANSFORM_FEEDBACK_BUFFER_BINDING,0,&feedback0);glGetInteger64i_v(GL_UNIFORM_BUFFER_START,0,&uniformStart);glGetInteger64i_v(GL_UNIFORM_BUFFER_SIZE,0,&uniformSize);glGetInteger64i_v(GL_TRANSFORM_FEEDBACK_BUFFER_START,0,&feedbackStart);glGetInteger64i_v(GL_TRANSFORM_FEEDBACK_BUFFER_SIZE,0,&feedbackSize);discard=glIsEnabled(GL_RASTERIZER_DISCARD);}
            ~Bindings(){auto restore=[](GLenum target,GLint buffer,GLint64 start,GLint64 size){if(buffer&&size>0)glBindBufferRange(target,0,buffer,static_cast<GLintptr>(start),static_cast<GLsizeiptr>(size));else glBindBufferBase(target,0,buffer);};restore(GL_UNIFORM_BUFFER,uniform0,uniformStart,uniformSize);restore(GL_TRANSFORM_FEEDBACK_BUFFER,feedback0,feedbackStart,feedbackSize);glBindBuffer(GL_UNIFORM_BUFFER,uniform);glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER,feedback);if(!discard)glDisable(GL_RASTERIZER_DISCARD);}
        }bindings;
        State guard;glBindBuffer(GL_UNIFORM_BUFFER,palette);glBufferSubData(GL_UNIFORM_BUFFER,0,pose.palette.size()*sizeof(glm::mat4),pose.palette.data());glBindBufferBase(GL_UNIFORM_BUFFER,0,palette);glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER,0,destination);glUseProgram(program);glBindVertexArray(vao);glEnable(GL_RASTERIZER_DISCARD);glBeginTransformFeedback(GL_POINTS);glDrawArrays(GL_POINTS,0,static_cast<GLsizei>(count));glEndTransformFeedback();checkGL();
    }
};
Program::Program(std::string_view vertex,std::string_view fragment,std::string_view layout,const Json& parameters):Program(vertex,fragment,PendingLink{}){
    try{finishLink(layout,parameters);}catch(...){glDeleteProgram(id_);id_=0;--stats.programs;throw;}
}
Program::Program(std::string_view vertex,std::string_view fragment,PendingLink){
    if(vertex.size()>1048576||fragment.size()>1048576)throw std::runtime_error("SHADER_SOURCE_LIMIT");GLuint vs=0,fs=0;
    try{
        vs=shader(GL_VERTEX_SHADER,vertex);fs=shader(GL_FRAGMENT_SHADER,fragment);id_=glCreateProgram();if(!id_)throw std::runtime_error("PROGRAM_ALLOC");glAttachShader(id_,vs);glAttachShader(id_,fs);glLinkProgram(id_);
        glDetachShader(id_,vs);glDetachShader(id_,fs);glDeleteShader(vs);glDeleteShader(fs);++stats.programs;
    }catch(...){if(vs)glDeleteShader(vs);if(fs)glDeleteShader(fs);if(id_)glDeleteProgram(id_);id_=0;throw;}
}
std::unique_ptr<Program> Program::prepare(std::string_view vertex,std::string_view fragment){return std::unique_ptr<Program>(new Program(vertex,fragment,PendingLink{}));}
void Program::finishLink(std::string_view layout,const Json& parameters){
    GLint ok=0;glGetProgramiv(id_,GL_LINK_STATUS,&ok);
    if(!ok){GLint n=0;glGetProgramiv(id_,GL_INFO_LOG_LENGTH,&n);std::string message(std::max(n,1),0);glGetProgramInfoLog(id_,n,nullptr,message.data());throw std::runtime_error("PROGRAM_LINK:"+message);}
    reflection_=programReflection(id_);auto checked=reflection_;
    if(!parameters.is_object()||parameters.size()>256||(!parameters.empty()&&layout!="Surface"))throw std::runtime_error("SURFACE_PARAMETER_ABI");
    checked["uniforms"]=Json::array();
    for(const auto& u:reflection_["uniforms"]){const auto name=u.at("name").get<std::string>();if(parameters.contains(name)){if(!name.starts_with("m_")||name.size()>514||name.substr(2).find_first_not_of("0123456789ABCDEF")!=std::string::npos||u.at("type")!=parameters.at(name)||u.at("arrayLength")!=1)throw std::runtime_error("SURFACE_PARAMETER_ABI");}else checked["uniforms"].push_back(u);}
    validateShaderLayout(checked,layout);reflection_["layout"]=std::string(layout);
    for(const auto& u:reflection_["uniforms"])uniforms_.emplace(u.at("name").get<std::string>(),u.at("location").get<GLint>());
}
Program::~Program(){if(id_){glDeleteProgram(id_);--stats.programs;}}
struct Mesh::Topology {
    GLuint ibo{};mutable GLuint wire{};mutable GLsizei wireCount{};std::vector<std::uint32_t> indices;std::vector<std::pair<GLsizei,GLsizei>> slots;std::size_t bytes{};ResourceDomain domain;
    Topology(const ModelAsset& model,ResourceDomain d):indices(model.indices),domain(d){
        std::vector<std::uint32_t> ordered=indices;
        if(model.triangleSlots.empty())slots.push_back({0,static_cast<GLsizei>(ordered.size())});
        else{
            if(model.triangleSlots.size()!=indices.size()/3||model.materials.empty()||model.materials.size()>256)throw std::runtime_error("MESH_SLOTS");std::vector<GLsizei> counts(model.materials.size()),cursor(model.materials.size());
            for(auto slot:model.triangleSlots){if(slot>=counts.size())throw std::runtime_error("MESH_SLOT_RANGE");counts[slot]+=3;}GLsizei offset=0;for(std::size_t i=0;i<counts.size();i++){slots.push_back({offset,counts[i]});cursor[i]=offset;offset+=counts[i];}
            for(std::size_t i=0;i<model.triangleSlots.size();i++){auto& at=cursor[model.triangleSlots[i]];for(int j=0;j<3;j++)ordered[at++]=indices[i*3+j];}
        }
        bytes=indices.size()*sizeof(std::uint32_t);reserve(bytes,domain);State guard;
        try{glGenBuffers(1,&ibo);if(!ibo)throw std::runtime_error("MESH_INDEX_ALLOC");glBindBuffer(GL_ARRAY_BUFFER,ibo);glBufferData(GL_ARRAY_BUFFER,bytes,ordered.data(),GL_STATIC_DRAW);checkGL();++stats.buffers;charge(bytes,domain);}catch(...){if(ibo)glDeleteBuffers(1,&ibo);throw;}
    }
    void releaseWire()const noexcept{if(wire){glDeleteBuffers(1,&wire);--stats.buffers;release(std::size_t(wireCount)*sizeof(std::uint32_t),domain);wire=0;wireCount=0;}}
    ~Topology(){releaseWire();glDeleteBuffers(1,&ibo);--stats.buffers;release(bytes,domain);}
};
Mesh::Mesh(const ModelAsset& model,ResourceDomain domain,const RigPose* pose,const Mesh* source):hasUV0_(model.hasUV0),hasTangentFrame_(model.hasTangentFrame),domain_(domain){
    for(const auto& vertex:model.vertices){const glm::vec3 p(vertex.position[0],vertex.position[1],vertex.position[2]);bounds_[0]=glm::min(bounds_[0],p);bounds_[1]=glm::max(bounds_[1],p);}

    if(model.vertices.empty()||model.indices.empty()||model.indices.size()%3||model.vertices.size()>2'000'000||model.indices.size()>6'000'000)throw std::runtime_error("MESH_SIZE");
    const bool reuse=model.rig&&source&&source->skin_;if(reuse&&source->domain_!=domain)throw std::runtime_error("RIG_SOURCE_DOMAIN");if(reuse&&(source->vertexCount_!=model.vertices.size()||source->count_!=model.indices.size()))throw std::runtime_error("RIG_SOURCE_MISMATCH");
    if(!reuse){for(auto i:model.indices)if(i>=model.vertices.size())throw std::runtime_error("MESH_INDEX");for(const auto& v:model.vertices){auto finite=[](const auto& a){for(float f:a)if(!std::isfinite(f))throw std::runtime_error("MESH_NONFINITE");};finite(v.position);finite(v.normal);finite(v.uv);finite(v.tangent);}}
    topology_=reuse?source->topology_:std::make_shared<Topology>(model,domain);vertexCount_=model.vertices.size();bytes_=vertexCount_*sizeof(SurfaceVertex);reserve(bytes_+(model.rig&&!reuse?vertexCount_*(sizeof(SurfaceVertex)+sizeof(SkinWeights))+8192:0),domain_);State guard;
    try{glGenVertexArrays(1,&vao_);glGenBuffers(1,&vbo_);if(!vao_||!vbo_)throw std::runtime_error("MESH_ALLOC");glBindVertexArray(vao_);glBindBuffer(GL_ARRAY_BUFFER,vbo_);glBufferData(GL_ARRAY_BUFFER,bytes_,model.rig?nullptr:model.vertices.data(),model.rig?GL_DYNAMIC_COPY:GL_STATIC_DRAW);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,topology_->ibo);
        constexpr int sizes[]={3,3,2,4};constexpr std::size_t offsets[]={0,12,24,32};for(GLuint i=0;i<4;i++){glEnableVertexAttribArray(i);glVertexAttribPointer(i,sizes[i],GL_FLOAT,GL_FALSE,sizeof(SurfaceVertex),reinterpret_cast<void*>(offsets[i]));}
        checkGL();if(model.rig){if(model.rig->vertices.size()!=model.vertices.size())throw std::runtime_error("RIG_VERTEX_COUNT");skin_=reuse?source->skin_:std::make_shared<SkinSource>(model,domain);const auto bind=pose?RigPose{}:evaluateRig(model);skin_->apply(vbo_,model.vertices.size(),pose?*pose:bind);windingParity_=pose?pose->windingParity:bind.windingParity;}count_=static_cast<GLsizei>(model.indices.size());++stats.buffers;++stats.vertexArrays;charge(bytes_,domain_);
    }catch(...){if(vbo_)glDeleteBuffers(1,&vbo_);if(vao_)glDeleteVertexArrays(1,&vao_);throw;}
}
Mesh::~Mesh(){glDeleteBuffers(1,&vbo_);glDeleteVertexArrays(1,&vao_);--stats.buffers;--stats.vertexArrays;release(bytes_,domain_);}
void Mesh::updatePose(const RigPose& pose){
    if(!skin_)throw std::runtime_error("RIG_REQUIRED");skin_->apply(vbo_,vertexCount_,pose);windingParity_=pose.windingParity;
}
std::size_t Mesh::materialSlots()const{return topology_->slots.size();}
std::size_t Mesh::slotTriangles(std::uint32_t slot)const{return topology_->slots.at(slot).second/3;}
std::size_t Mesh::wireVertices()const{return topology_->wireCount;}
std::vector<SurfaceVertex> Mesh::surfaceVertices()const{State guard;std::vector<SurfaceVertex> out(vertexCount_);glBindBuffer(GL_ARRAY_BUFFER,vbo_);glGetBufferSubData(GL_ARRAY_BUFFER,0,out.size()*sizeof(SurfaceVertex),out.data());checkGL();return out;}
void Mesh::draw(std::optional<std::uint32_t> slot)const{const auto range=slot?topology_->slots.at(*slot):std::pair<GLsizei,GLsizei>{0,count_};glBindVertexArray(vao_);glDrawElements(GL_TRIANGLES,range.second,GL_UNSIGNED_INT,reinterpret_cast<const void*>(std::size_t(range.first)*4));}
void Mesh::drawWire()const{
    auto& t=*topology_;if(!t.wire){
        std::unordered_set<std::uint64_t> edges;std::vector<std::uint32_t> lines;
        for(std::size_t i=0;i<t.indices.size();i+=3)for(int side=0;side<3;side++){const auto a=t.indices[i+side],b=t.indices[i+(side+1)%3];const auto key=(std::uint64_t(std::min(a,b))<<32)|std::max(a,b);if(edges.insert(key).second){lines.push_back(a);lines.push_back(b);}}
        const auto bytes=lines.size()*sizeof(std::uint32_t);reserve(bytes,domain_);State guard;GLuint buffer=0;
        try{glGenBuffers(1,&buffer);if(!buffer)throw std::runtime_error("WIRE_ALLOC");glBindBuffer(GL_ARRAY_BUFFER,buffer);glBufferData(GL_ARRAY_BUFFER,bytes,lines.data(),GL_STATIC_DRAW);checkGL();}catch(...){if(buffer)glDeleteBuffers(1,&buffer);throw;}
        t.wire=buffer;t.wireCount=static_cast<GLsizei>(lines.size());++stats.buffers;charge(bytes,domain_);
    }
    glBindVertexArray(vao_);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,t.wire);glDrawElements(GL_LINES,t.wireCount,GL_UNSIGNED_INT,nullptr);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,t.ibo);
}
void Mesh::releaseWire()const noexcept{topology_->releaseWire();}
RenderTarget::RenderTarget(int width,int height,ResourceDomain domain,int samples):RenderTarget(width,height,domain,samples,false){}
RenderTarget::RenderTarget(int width,int height,ResourceDomain domain,int samples,bool depth,bool sampledDepth):width_(width),height_(height),samples_(samples),domain_(domain),sampledDepth_(sampledDepth){
    bytes_=targetBytes(width,height,samples,depth);reserve(bytes_,domain_);State guard;
    try{
        glGenFramebuffers(1,&fbo_);glGenTextures(1,&color_);if(!fbo_||!color_)throw std::runtime_error("FBO_ALLOC");glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,color_);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);glBindFramebuffer(GL_FRAMEBUFFER,fbo_);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color_,0);
        if(depth){
            if(sampledDepth_){glGenTextures(1,&depth_);glBindTexture(GL_TEXTURE_2D,depth_);glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,width,height,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth_,0);}
            else{glGenRenderbuffers(1,&depth_);glBindRenderbuffer(GL_RENDERBUFFER,depth_);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,width,height);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth_);}
            if(!depth_)throw std::runtime_error("FBO_DEPTH_ALLOC");
        }
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)throw std::runtime_error("FBO_INCOMPLETE");
        if(samples>1){glGenFramebuffers(1,&msFbo_);glGenRenderbuffers(1,&msColor_);glGenRenderbuffers(1,&msDepth_);if(!msFbo_||!msColor_||!msDepth_)throw std::runtime_error("MSAA_ALLOC");glBindFramebuffer(GL_FRAMEBUFFER,msFbo_);for(const auto& attachment:std::array<std::array<GLuint,3>,2>{{{msColor_,GL_RGBA8,GL_COLOR_ATTACHMENT0},{msDepth_,GL_DEPTH_COMPONENT24,GL_DEPTH_ATTACHMENT}}}){glBindRenderbuffer(GL_RENDERBUFFER,attachment[0]);glRenderbufferStorageMultisample(GL_RENDERBUFFER,samples,attachment[1],width,height);GLint actual=0;glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_SAMPLES,&actual);if(actual!=samples)throw std::runtime_error("MSAA_SAMPLES_CHANGED");glFramebufferRenderbuffer(GL_FRAMEBUFFER,attachment[2],GL_RENDERBUFFER,attachment[0]);}if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)throw std::runtime_error("MSAA_FBO_INCOMPLETE");}
        checkGL();stats.framebuffers+=1+(samples>1);stats.renderbuffers+=(depth_&&!sampledDepth_?1:0)+(samples>1?2:0);stats.textures+=1+(depth_&&sampledDepth_?1:0);charge(bytes_,domain_);
    }catch(...){if(msDepth_)glDeleteRenderbuffers(1,&msDepth_);if(msColor_)glDeleteRenderbuffers(1,&msColor_);if(msFbo_)glDeleteFramebuffers(1,&msFbo_);if(depth_){if(sampledDepth_)glDeleteTextures(1,&depth_);else glDeleteRenderbuffers(1,&depth_);}if(color_)glDeleteTextures(1,&color_);if(fbo_)glDeleteFramebuffers(1,&fbo_);throw;}
}
RenderTarget::~RenderTarget(){if(msDepth_)glDeleteRenderbuffers(1,&msDepth_);if(msColor_)glDeleteRenderbuffers(1,&msColor_);if(msFbo_)glDeleteFramebuffers(1,&msFbo_);if(depth_){if(sampledDepth_)glDeleteTextures(1,&depth_);else glDeleteRenderbuffers(1,&depth_);}glDeleteTextures(1,&color_);glDeleteFramebuffers(1,&fbo_);stats.renderbuffers-=(depth_&&!sampledDepth_?1:0)+(samples_>1?2:0);stats.textures-=1+(depth_&&sampledDepth_?1:0);stats.framebuffers-=1+(samples_>1);release(bytes_,domain_);}
std::vector<std::uint8_t> RenderTarget::pixels()const{std::vector<std::uint8_t> p(std::size_t(width_)*height_*4);pixels(p);return p;}
void RenderTarget::pixels(std::span<std::uint8_t> destination,bool topDown)const{
    if(destination.size()<std::size_t(width_)*height_*4)throw std::runtime_error("READBACK_BUFFER_SIZE");
    State guard;glBindFramebuffer(GL_READ_FRAMEBUFFER,fbo_);glPixelStorei(GL_PACK_ALIGNMENT,1);glReadPixels(0,0,width_,height_,GL_RGBA,GL_UNSIGNED_BYTE,destination.data());checkGL();
    if(topDown){const auto stride=std::size_t(width_)*4;for(int y=0;y<height_/2;y++){auto* row=destination.data()+y*stride;std::swap_ranges(row,row+stride,destination.data()+(height_-1-y)*stride);}}
}
PixelStream::~PixelStream(){reset();}
void PixelStream::reset(){
    for(auto& slot:slots_){if(slot.fence)glDeleteSync(slot.fence);if(slot.buffer){glDeleteBuffers(1,&slot.buffer);--stats.buffers;release(slot.bytes,ResourceDomain::Game);}slot={};}
    scope_.clear();serial_=0;
}
void PixelStream::read(const RenderTarget& target,std::span<std::uint8_t> output,Json& frame,const std::string& scope,bool immediate,bool topDown){
    const auto bytes=std::size_t(target.width())*target.height()*4;
    if(output.size()!=bytes||scope.size()>8192)throw std::runtime_error("PIXEL_STREAM_SCOPE");
    if(immediate||scope_!=scope){reset();scope_=scope;target.pixels(output,topDown);frame["pixelBytes"]=bytes;frame["asyncReadback"]=false;return;}
    GLint previous{},previousRead{},pack{};glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&previous);glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&previousRead);glGetIntegerv(GL_PACK_ALIGNMENT,&pack);
    struct Restore{GLint buffer,read,pack;~Restore(){glBindBuffer(GL_PIXEL_PACK_BUFFER,buffer);glBindFramebuffer(GL_READ_FRAMEBUFFER,read);glPixelStorei(GL_PACK_ALIGNMENT,pack);}}restore{previous,previousRead,pack};
    Json completed;std::uint64_t newest{};
    for(auto& slot:slots_)if(slot.fence){
        const auto status=glClientWaitSync(slot.fence,0,0);if(status==GL_WAIT_FAILED)throw std::runtime_error("PIXEL_STREAM_FENCE");
        if(status==GL_ALREADY_SIGNALED||status==GL_CONDITION_SATISFIED){
            const auto number=slot.frame.at("pixelSerial").get<std::uint64_t>();
            if(number>newest){glBindBuffer(GL_PIXEL_PACK_BUFFER,slot.buffer);const auto* data=static_cast<const std::uint8_t*>(glMapBufferRange(GL_PIXEL_PACK_BUFFER,0,bytes,GL_MAP_READ_BIT));if(!data)throw std::runtime_error("PIXEL_STREAM_MAP");
                const auto stride=std::size_t(target.width())*4;
                if(topDown)for(int y=0;y<target.height();++y)std::memcpy(output.data()+y*stride,data+(target.height()-1-y)*stride,stride);else std::memcpy(output.data(),data,bytes);
                if(!glUnmapBuffer(GL_PIXEL_PACK_BUFFER))throw std::runtime_error("PIXEL_STREAM_CORRUPT");completed=slot.frame;newest=number;
            }
            glDeleteSync(slot.fence);slot.fence=nullptr;
        }
    }
    for(auto& slot:slots_)if(!slot.fence){
        if(!slot.buffer){if(stats.gameBytes>gameRenderReserveBytes||bytes>gameRenderReserveBytes-stats.gameBytes){reset();scope_=scope;glBindBuffer(GL_PIXEL_PACK_BUFFER,0);target.pixels(output,topDown);frame["pixelBytes"]=bytes;frame["asyncReadback"]=false;return;}reserve(bytes,ResourceDomain::Game);GLuint buffer{};glGenBuffers(1,&buffer);glBindBuffer(GL_PIXEL_PACK_BUFFER,buffer);glBufferData(GL_PIXEL_PACK_BUFFER,bytes,nullptr,GL_STREAM_READ);try{checkGL();}catch(...){glDeleteBuffers(1,&buffer);throw;}slot.buffer=buffer;slot.bytes=bytes;++stats.buffers;charge(bytes,ResourceDomain::Game);}
        glBindBuffer(GL_PIXEL_PACK_BUFFER,slot.buffer);glBindFramebuffer(GL_READ_FRAMEBUFFER,target.fbo());glPixelStorei(GL_PACK_ALIGNMENT,1);glReadPixels(0,0,target.width(),target.height(),GL_RGBA,GL_UNSIGNED_BYTE,nullptr);slot.fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);checkGL();if(!slot.fence)throw std::runtime_error("PIXEL_STREAM_FENCE");
        slot.frame=frame;slot.frame["pixelSerial"]=++serial_;slot.frame["asyncReadback"]=true;glFlush();break;
    }
    if(completed.is_null())frame={{"ok",true},{"pending",true}};else{frame=std::move(completed);frame["pixelBytes"]=bytes;}
}
Texture::Texture(const Json& view,const Json& sampler,std::string_view pixels,ResourceDomain domain):domain_(domain){
    validateTexturePixels(view,sampler,pixels);const auto& metadata=view.at("canonical").at("metadata");
    const int width=metadata.at("width").get<int>(),height=metadata.at("height").get<int>();role_=metadata.at("role").get<std::string>();
    const bool mip=view.at("policy").at("mip")=="FullMip";
    for(int w=width,h=height;;w=std::max(1,w/2),h=std::max(1,h/2)){bytes_+=std::size_t(w)*h*4;if(!mip||(w==1&&h==1))break;}reserve(bytes_,domain);
    const std::map<std::string,GLint> modes={{"REPEAT",GL_REPEAT},{"CLAMP_TO_EDGE",GL_CLAMP_TO_EDGE},{"MIRRORED_REPEAT",GL_MIRRORED_REPEAT},{"NEAREST",GL_NEAREST},{"LINEAR",GL_LINEAR},{"NEAREST_MIPMAP_NEAREST",GL_NEAREST_MIPMAP_NEAREST},{"LINEAR_MIPMAP_NEAREST",GL_LINEAR_MIPMAP_NEAREST},{"NEAREST_MIPMAP_LINEAR",GL_NEAREST_MIPMAP_LINEAR},{"LINEAR_MIPMAP_LINEAR",GL_LINEAR_MIPMAP_LINEAR}};
    State guard;GLint buffer=0,rowLength=0,skipPixels=0,skipRows=0;glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&buffer);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&rowLength);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&skipPixels);glGetIntegerv(GL_UNPACK_SKIP_ROWS,&skipRows);
    auto restore=[&]{glBindBuffer(GL_PIXEL_UNPACK_BUFFER,buffer);glPixelStorei(GL_UNPACK_ROW_LENGTH,rowLength);glPixelStorei(GL_UNPACK_SKIP_PIXELS,skipPixels);glPixelStorei(GL_UNPACK_SKIP_ROWS,skipRows);};
    GLuint texture=0,sampling=0;
    try{
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
        glGenTextures(1,&texture);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texture);
        glTexImage2D(GL_TEXTURE_2D,0,role_=="Color"?GL_SRGB8_ALPHA8:GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,mip?static_cast<int>(std::floor(std::log2(std::max(width,height)))):0);if(mip)glGenerateMipmap(GL_TEXTURE_2D);
        glGenSamplers(1,&sampling);for(const auto& [key,name]:std::array<std::pair<GLenum,const char*>,4>{{{GL_TEXTURE_WRAP_S,"wrapS"},{GL_TEXTURE_WRAP_T,"wrapT"},{GL_TEXTURE_MIN_FILTER,"minFilter"},{GL_TEXTURE_MAG_FILTER,"magFilter"}}})glSamplerParameteri(sampling,key,modes.at(sampler.at(name).get<std::string>()));
        checkGL();restore();
    }catch(...){restore();if(texture)glDeleteTextures(1,&texture);if(sampling)glDeleteSamplers(1,&sampling);throw;}
    id_=texture;sampler_=sampling;++stats.textures;++stats.samplers;charge(bytes_,domain_);
}
Texture::~Texture(){glDeleteTextures(1,&id_);glDeleteSamplers(1,&sampler_);--stats.textures;--stats.samplers;release(bytes_,domain_);}
EnvironmentTexture::EnvironmentTexture(const EnvironmentData& data){
    if(data.width<2||data.width>2048||data.height*2!=data.width||data.rgba.size()!=std::size_t(data.width)*data.height)throw std::runtime_error("ENVIRONMENT_TEXTURE_DIMENSIONS");bytes_=data.rgba.size()*16;reserve(bytes_,ResourceDomain::Editor);State guard;
    try{glGenTextures(1,&id_);if(!id_)throw std::runtime_error("ENVIRONMENT_TEXTURE_ALLOC");glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,id_);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA32F,data.width,data.height,0,GL_RGBA,GL_FLOAT,data.rgba.data());glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);checkGL();++stats.textures;charge(bytes_,ResourceDomain::Editor);}catch(...){glDeleteTextures(1,&id_);throw;}
}
EnvironmentTexture::~EnvironmentTexture(){glDeleteTextures(1,&id_);--stats.textures;release(bytes_,ResourceDomain::Editor);}
Renderer::Renderer(const std::filesystem::path& root){
    State guard;
    unlit_=Program::prepare(readFile(root/"materials/MM_Unlit.Surface.vert"),readFile(root/"materials/MM_Unlit.Surface.frag"));
    pbr_=Program::prepare(readFile(root/"materials/MM_StandardPBR.Surface.vert"),alphaShader(readFile(root/"materials/MM_StandardPBR.Surface.frag"),false));
    depth_=Program::prepare(readFile(root/"materials/MM_StandardPBR.WE-SHADOW1.vert"),alphaShader(readFile(root/"materials/MM_StandardPBR.WE-SHADOW1.frag"),true));output_=Program::prepare(fullscreen,outputFragment);
    legacy_=Program::prepare(legacyVertex(readFile(root/"legacy/surface.vert.glsl")),legacyFragment(readFile(root/"legacy/surface.frag.glsl")));legacyDepth_=Program::prepare(readFile(root/"legacy/shadow.vert.glsl"),readFile(root/"legacy/shadow.frag.glsl"));effect_=Program::prepare(readFile(root/"legacy/effect.vert.glsl"),readFile(root/"legacy/effect.frag.glsl"));
    sky_=Program::prepare(fullscreen,R"(#version 330 core
in vec2 v_UV;layout(location=0)out vec4 o_Color;uniform sampler2D uSky;uniform mat4 uSkyInverseProjection;uniform mat4 uSkyInverseView;uniform float uSkyRotation;uniform float uSkyExposure;uniform float uSkyIntensity;uniform mat3 uSkyRotationMatrix;
void main(){vec4 eye=uSkyInverseProjection*vec4(v_UV*2.0-1.0,1.0,1.0);vec3 ray=normalize((uSkyInverseView*vec4(eye.xyz/eye.w,0.0)).xyz);ray=uSkyRotationMatrix*ray;float a=radians(uSkyRotation),c=cos(a),s=sin(a);ray.xz=mat2(c,-s,s,c)*ray.xz;vec2 uv=vec2(atan(ray.z,ray.x)/6.28318530718+0.5,acos(clamp(ray.y,-1.0,1.0))/3.14159265359);vec3 hdr=max(texture(uSky,uv).rgb,vec3(0))*exp2(uSkyExposure)*uSkyIntensity;o_Color=vec4(hdr/(1.0+hdr),1.0);}
)");
    // Submit every fixed program before waiting; publish the Renderer only after all ABI checks pass.
    for(const auto& [program,layout]:{std::pair{unlit_.get(),"Surface"},std::pair{pbr_.get(),"Surface"},std::pair{depth_.get(),"DepthSurface"},std::pair{output_.get(),"Fullscreen"},std::pair{legacy_.get(),"Legacy"},std::pair{legacyDepth_.get(),"DepthLegacy"},std::pair{effect_.get(),"Effect"},std::pair{sky_.get(),"Fullscreen"}})program->finishLink(layout);
    reserve(2048ull*2048*4+16*16*4*2+12+effectBytes+uiAtlasBytes);
    // Raw GL objects are staged locally until the complete fixed resource set succeeds.
    GLuint images[7]{},fbo=0,vao=0,samplers[2]{},fxVao=0,fxBuffer=0;
    try{
        glGenTextures(7,images);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glActiveTexture(GL_TEXTURE0);const std::array<std::array<std::uint8_t,4>,3> colors={{{255,255,255,255},{0,0,0,255},{128,128,255,255}}};
        for(int i=0;i<3;i++){glBindTexture(GL_TEXTURE_2D,images[i]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,colors[i].data());glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);}
        std::array<std::uint8_t,16*16*4> pixels{};for(int y=0;y<16;y++)for(int x=0;x<16;x++){auto at=(y*16+x)*4;auto light=((x/2+y/2)%2)==0;pixels[at]=light?235:55;pixels[at+1]=light?180:80;pixels[at+2]=light?90:130;pixels[at+3]=light?255:0;}
        glBindTexture(GL_TEXTURE_2D,images[3]);glTexImage2D(GL_TEXTURE_2D,0,GL_SRGB8_ALPHA8,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());glGenerateMipmap(GL_TEXTURE_2D);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D,images[4]);glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,2048,2048,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_BORDER);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_BORDER);const float border[]={1,1,1,1};glTexParameterfv(GL_TEXTURE_2D,GL_TEXTURE_BORDER_COLOR,border);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_MODE,GL_COMPARE_REF_TO_TEXTURE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_FUNC,GL_LEQUAL);
        for(int i=5;i<7;i++){glBindTexture(GL_TEXTURE_2D,images[i]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1024,4096,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);}
        glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,images[4],0);glDrawBuffer(GL_NONE);glReadBuffer(GL_NONE);if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)throw std::runtime_error("SHADOW_FBO_INCOMPLETE");glGenVertexArrays(1,&vao);glGenSamplers(2,samplers);for(int i=0;i<2;i++){glSamplerParameteri(samplers[i],GL_TEXTURE_MIN_FILTER,i==0?GL_LINEAR_MIPMAP_LINEAR:GL_LINEAR);glSamplerParameteri(samplers[i],GL_TEXTURE_MAG_FILTER,GL_LINEAR);glSamplerParameteri(samplers[i],GL_TEXTURE_WRAP_S,GL_REPEAT);glSamplerParameteri(samplers[i],GL_TEXTURE_WRAP_T,GL_REPEAT);}checkGL();
        glGenVertexArrays(1,&fxVao);glGenBuffers(1,&fxBuffer);glBindVertexArray(fxVao);glBindBuffer(GL_ARRAY_BUFFER,fxBuffer);glBufferData(GL_ARRAY_BUFFER,effectBytes,nullptr,GL_STREAM_DRAW);constexpr int sizes[]={3,4,2};constexpr std::size_t offsets[]={0,12,28};for(GLuint i=0;i<3;i++){glEnableVertexAttribArray(i);glVertexAttribPointer(i,sizes[i],GL_FLOAT,GL_FALSE,sizeof(EffectVertex),reinterpret_cast<const void*>(offsets[i]));}checkGL();
        white_=images[0];black_=images[1];normal_=images[2];checker_=images[3];shadowTexture_=images[4];shadowFbo_=fbo;emptyVao_=vao;mipSampler_=samplers[0];noMipSampler_=samplers[1];fxVao_=fxVao;fxBuffer_=fxBuffer;uiAtlas_[0]=images[5];uiAtlas_[1]=images[6];stats.textures+=7;++stats.framebuffers;stats.vertexArrays+=2;++stats.buffers;stats.samplers+=2;charge(2048ull*2048*4+1364+12+effectBytes+uiAtlasBytes,ResourceDomain::Game);
    }catch(...){glDeleteTextures(7,images);if(fbo)glDeleteFramebuffers(1,&fbo);if(vao)glDeleteVertexArrays(1,&vao);if(fxVao)glDeleteVertexArrays(1,&fxVao);if(fxBuffer)glDeleteBuffers(1,&fxBuffer);glDeleteSamplers(2,samplers);throw;}
}
Renderer::~Renderer(){GLuint textures[]={white_,black_,normal_,checker_,shadowTexture_,uiAtlas_[0],uiAtlas_[1]};glDeleteTextures(7,textures);glDeleteFramebuffers(1,&shadowFbo_);glDeleteVertexArrays(1,&emptyVao_);glDeleteVertexArrays(1,&fxVao_);glDeleteBuffers(1,&fxBuffer_);glDeleteSamplers(1,&mipSampler_);glDeleteSamplers(1,&noMipSampler_);stats.textures-=7;--stats.framebuffers;stats.vertexArrays-=2;--stats.buffers;stats.samplers-=2;release(std::size_t(shadowSize_)*shadowSize_*4+1364+12+effectBytes+uiAtlasBytes,ResourceDomain::Game);}
void Renderer::prepareShadow(int size){
    if(size!=1024&&size!=2048&&size!=4096)throw std::runtime_error("SHADOW_SIZE");
    if(size==shadowSize_)return;const auto bytes=std::size_t(size)*size*4;reserve(bytes);
    GLuint texture=0,fbo=0;
    try{
        glGenTextures(1,&texture);glActiveTexture(GL_TEXTURE8);glBindTexture(GL_TEXTURE_2D,texture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,size,size,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_BORDER);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_BORDER);
        const float border[]={1,1,1,1};glTexParameterfv(GL_TEXTURE_2D,GL_TEXTURE_BORDER_COLOR,border);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_MODE,GL_COMPARE_REF_TO_TEXTURE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_FUNC,GL_LEQUAL);
        glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,texture,0);glDrawBuffer(GL_NONE);glReadBuffer(GL_NONE);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)throw std::runtime_error("SHADOW_FBO_INCOMPLETE");checkGL();
    }catch(...){if(texture)glDeleteTextures(1,&texture);if(fbo)glDeleteFramebuffers(1,&fbo);throw;}
    charge(bytes,ResourceDomain::Game);glDeleteTextures(1,&shadowTexture_);glDeleteFramebuffers(1,&shadowFbo_);
    release(std::size_t(shadowSize_)*shadowSize_*4,ResourceDomain::Game);shadowTexture_=texture;shadowFbo_=fbo;shadowSize_=size;
}
void Renderer::draw(const RenderItem& item,const SceneView& view,const glm::mat4& projection,const glm::mat4& cameraMatrix,const glm::mat4& light,bool isDepth,glm::vec2 resolution,DrawState& state){
    const auto* mesh=isDepth&&item.shadowMesh?item.shadowMesh:item.mesh;if(!mesh)return;const auto& s=item.surface;const auto& p=isDepth?(s.legacy&&s.alpha==AlphaMode::Opaque?*legacyDepth_:*depth_):(item.program?*item.program:(s.legacy?*legacy_:(s.pbr?*pbr_:*unlit_)));if(p.reflection().value("layout","")=="Effect"||p.reflection().value("layout","")=="Fullscreen")throw std::runtime_error("SURFACE_PROGRAM_ABI_REQUIRED");++submissionStats_.draws;const bool common=state.program!=p.id();if(common){state.program=p.id();glUseProgram(p.id());++submissionStats_.viewUpdates;}
    const auto n=item.normalMatrix?*item.normalMatrix:validatedNormalMatrix(item.model);const auto determinant=item.modelParity?item.modelParity:glm::determinant(glm::dmat3(item.model));
    mat4(p,"u_Model",item.model);if(common){mat4(p,"u_View",cameraMatrix);mat4(p,"u_Projection",projection);mat4(p,"u_LightViewProjection",light);}glUniformMatrix3fv(p.uniform("u_NormalMatrix"),1,GL_FALSE,glm::value_ptr(n));glUniform1f(p.uniform("u_ModelParity"),determinant<0?-1.f:1.f);if(common){vec3(p,"u_CameraPosition",view.eye);glUniform1f(p.uniform("u_Time"),view.time);glUniform1f(p.uniform("u_TextureLODBias"),-std::log2(view.mipDistance)+(2-view.textureQuality));
    vec2(p,"u_Resolution",resolution);}
    glUniform1i(p.uniform("u_HasUV0"),mesh->hasUV0());glUniform1i(p.uniform("u_HasTangentFrame"),mesh->hasTangentFrame());
    mat4(p,"uModel",item.model);if(common){mat4(p,"uView",cameraMatrix);mat4(p,"uProjection",projection);mat4(p,"uLightViewProjection",light);}glUniformMatrix3fv(p.uniform("uNormalMatrix"),1,GL_FALSE,glm::value_ptr(n));if(common){vec3(p,"uCameraPosition",view.eye);vec3(p,"uLightDirection",-glm::normalize(view.direction));vec3(p,"uLightColor",view.directionColor*.5f);}
    vec3(p,"uEmissive",s.emission);glUniform4fv(p.uniform("uBaseColor"),1,glm::value_ptr(s.color));glUniform1f(p.uniform("uSpecularStrength"),s.specular);glUniform1f(p.uniform("uShininess"),s.shininess);glUniform1f(p.uniform("uReflectionStrength"),s.reflection);glUniform1f(p.uniform("uNormalScale"),1);glUniform1i(p.uniform("uUseNormalMap"),0);glUniform1i(p.uniform("uWood"),s.wood);if(common){glUniform1i(p.uniform("uShadowEnabled"),view.shadow&&view.shadowSize>0&&!isDepth);glUniform1i(p.uniform("uShadowMap"),8);glUniform1i(p.uniform("uBaseColorMap"),0);glUniform1i(p.uniform("uNormalMap"),5);glUniform1i(p.uniform("uTextureQuality"),view.textureQuality);glUniform1f(p.uniform("uMipBias"),-std::log2(view.mipDistance));glUniform1i(p.uniform("uInstanced"),0);glUniform1i(p.uniform("uLightCount"),1);
    vec3(p,"u_AmbientColor",view.ambient);vec3(p,"u_DirectionalDirection",view.direction);vec3(p,"u_DirectionalColor",view.directionColor);glUniform1i(p.uniform("u_ShadowEnabled"),view.shadow&&view.shadowSize>0&&!isDepth);vec2(p,"u_ShadowTexel",glm::vec2(1.f/shadowSize_));glUniform1i(p.uniform("u_ShadowMap"),8);
    for(int i=0;i<4;i++){vec3(p,("u_PointPosition"+std::to_string(i)).c_str(),view.pointPosition[i]);vec3(p,("u_PointColor"+std::to_string(i)).c_str(),view.pointColor[i]);glUniform1f(p.uniform(("u_PointRange"+std::to_string(i)).c_str()),view.pointRange[i]);}
    }
    static const auto parameterNames=[] {std::map<std::string,std::string,std::less<>> names;for(const auto* name:{"color","emissive","metallic","roughness","ao","normal_strength","green_flip","height_scale","height_bias","tiling","offset","base_map","metallic_map","roughness_map","ao_map","emissive_map","normal_map","height_map"})names.emplace(name,parameterUniform("MM_StandardPBR_"+std::string(name)));return names;}();
    auto location=[&](const char* name){return p.uniform(parameterNames.find(name)->second.c_str());};
    if(!s.generic){glUniform4fv(location("color"),1,glm::value_ptr(s.color));glUniform4f(location("emissive"),s.emission.r,s.emission.g,s.emission.b,1);glUniform1f(location("metallic"),s.metallic);glUniform1f(location("roughness"),s.roughness);glUniform1f(location("ao"),s.ao);glUniform1f(location("normal_strength"),s.normalStrength);glUniform1i(location("green_flip"),s.flipGreen);glUniform1f(location("height_scale"),s.heightScale);glUniform1f(location("height_bias"),s.heightBias);glUniform2fv(location("tiling"),1,glm::value_ptr(s.tiling));glUniform2fv(location("offset"),1,glm::value_ptr(s.offset));glUniform1i(p.uniform("u_AlphaMode"),static_cast<int>(s.alpha));glUniform1f(p.uniform("u_AlphaCutoff"),s.cutoff);
    static const auto unlitColor=parameterUniform("MM_Unlit_color"),transparentColor=parameterUniform("MM_Transparent_color");glUniform4fv(p.uniform(unlitColor.c_str()),1,glm::value_ptr(s.color));glUniform4fv(p.uniform(transparentColor.c_str()),1,glm::value_ptr(s.color));}
    const char* names[]={"base_map","metallic_map","roughness_map","ao_map","emissive_map","normal_map","height_map"};const GLuint images[]={s.checker?checker_:white_,white_,white_,white_,white_,normal_,black_};
    auto bind=[&](int slot,GLuint image,GLuint sampler){if(state.textures[slot]!=image){glActiveTexture(GL_TEXTURE0+slot);glBindTexture(GL_TEXTURE_2D,image);state.textures[slot]=image;++submissionStats_.textureBinds;}if(state.samplers[slot]!=sampler){glBindSampler(slot,sampler);state.samplers[slot]=sampler;}};
    for(int i=0;i<7;i++){bind(i,s.images[i]?s.images[i]->id():images[i],s.images[i]?s.images[i]->sampler():i==0&&s.checker&&s.mip?mipSampler_:noMipSampler_);if(common&&!s.generic)glUniform1i(location(names[i]),i);}bind(8,shadowTexture_,0);
    if(!isDepth){unsigned texture=0;for(const auto& parameter:s.parameters){const auto uniformLocation=p.uniform(parameter.name.c_str());if(uniformLocation<0)continue;const auto* data=parameter.value.data();
        switch(parameter.type){case GL_FLOAT:glUniform1fv(uniformLocation,1,data);break;case GL_INT:case GL_BOOL:glUniform1i(uniformLocation,parameter.integer);break;case GL_FLOAT_VEC2:glUniform2fv(uniformLocation,1,data);break;case GL_FLOAT_VEC3:glUniform3fv(uniformLocation,1,data);break;case GL_FLOAT_VEC4:glUniform4fv(uniformLocation,1,data);break;case GL_FLOAT_MAT4:glUniformMatrix4fv(uniformLocation,1,GL_FALSE,data);break;
        case GL_SAMPLER_2D:{if(texture>=unsigned(p.uniform("u_AltangOpaque")>=0?12:15))throw std::runtime_error("SURFACE_TEXTURE_LIMIT");const auto slot=texture<8?texture:texture+1;glActiveTexture(GL_TEXTURE0+slot);glBindTexture(GL_TEXTURE_2D,parameter.image?parameter.image->id():parameter.normal?normal_:white_);glBindSampler(slot,parameter.image?parameter.image->sampler():0);glUniform1i(uniformLocation,slot);++texture;break;}default:throw std::runtime_error("SURFACE_PARAMETER_TYPE");}}
        if(texture){state.textures.fill(~GLuint{});state.samplers.fill(~GLuint{});}
        if(const auto slot=p.uniform("u_AltangOpaque");slot>=0){
            const bool enabled=state.opaqueColor&&s.alpha==AlphaMode::Blend&&s.refractionPixels>0;
            glActiveTexture(GL_TEXTURE15);glBindTexture(GL_TEXTURE_2D,enabled?state.opaqueColor:white_);glBindSampler(15,0);
            glUniform1i(slot,15);glUniform1i(p.uniform("u_AltangHasOpaque"),enabled);
            glActiveTexture(GL_TEXTURE14);glBindTexture(GL_TEXTURE_2D,enabled?state.opaqueDepth:white_);glBindSampler(14,0);glUniform1i(p.uniform("u_AltangDepth"),14);
            const auto* environment=state.environment;const bool hasEnvironment=environment&&environment->texture;
            glActiveTexture(GL_TEXTURE13);glBindTexture(GL_TEXTURE_2D,hasEnvironment?environment->texture->id():white_);glBindSampler(13,0);glUniform1i(p.uniform("u_AltangEnvironment"),13);glUniform1i(p.uniform("u_AltangHasEnvironment"),hasEnvironment);
            const glm::mat3 rotation=hasEnvironment?environment->rotationMatrix:glm::mat3(1);glUniformMatrix3fv(p.uniform("u_AltangEnvironmentRotation"),1,GL_FALSE,glm::value_ptr(rotation));glUniform1f(p.uniform("u_AltangEnvironmentYaw"),hasEnvironment?glm::radians(environment->rotation):0.f);glUniform1f(p.uniform("u_AltangEnvironmentScale"),hasEnvironment?std::exp2(environment->exposure)*environment->intensity:1.f);
        }
    }
    glFrontFace((determinant<0?-1:1)*mesh->windingParity()<0?GL_CW:GL_CCW);if(s.doubleSided||mesh->windingParity()==0)glDisable(GL_CULL_FACE);else glEnable(GL_CULL_FACE);if(item.wire)mesh->drawWire();else mesh->draw(item.materialSlot);
}
std::unique_ptr<RenderTarget> Renderer::prepareTarget(int width,int height,ResourceDomain domain,int samples,std::unique_ptr<RenderTarget>* inactive){
    const auto bytes=targetBytes(width,height,samples,false)+targetBytes(width,height,1,true);
    const auto used=domain==ResourceDomain::Game?stats.gameBytes:stats.editorBytes,limit=domain==ResourceDomain::Game?gameRenderReserveBytes:editorGpuBudgetBytes;
    if(inactive&&(used>limit||bytes>limit-used))inactive->reset();
    reserve(bytes,domain);auto target=std::make_unique<RenderTarget>(width,height,domain,samples);target->linear_.reset(new RenderTarget(width,height,domain,1,true));return target;}
void Renderer::render(RenderTarget& target,const std::vector<RenderItem>& items,const SceneView& view,std::span<const EffectBatch> effects,bool deferOutput,const EnvironmentView* environment){
    if(view.textureQuality<0||view.textureQuality>2||!std::isfinite(view.mipDistance)||view.mipDistance<.1f||view.mipDistance>4||view.particleLimit>512||
       (view.shadowSize!=0&&view.shadowSize!=1024&&view.shadowSize!=2048&&view.shadowSize!=4096))throw std::runtime_error("RENDER_GRAPHICS_RANGE");
    std::size_t effectCount=0;for(const auto& batch:effects){effectCount+=batch.vertices.size();if(batch.vertices.size()%3||effectCount>2000000)throw std::runtime_error("EFFECT_VERTEX_CAPACITY");for(const auto& v:batch.vertices){for(float f:v.position)if(!std::isfinite(f))throw std::runtime_error("EFFECT_NONFINITE");for(float f:v.color)if(!std::isfinite(f))throw std::runtime_error("EFFECT_NONFINITE");for(float f:v.uv)if(!std::isfinite(f))throw std::runtime_error("EFFECT_NONFINITE");if(v.color[3]<0||v.color[3]>1)throw std::runtime_error("EFFECT_ALPHA");}}
    State guard;submissionStats_={};DrawState depthState,colorState,wireState;colorState.environment=environment;
    if(!target.linear_)target.linear_.reset(new RenderTarget(target.width(),target.height(),target.domain_,1,true));const auto& linear=*target.linear_;
    const auto [projection,cameraMatrix]=viewMatrices(view,target.width(),target.height());
    const auto clip=projection*cameraMatrix;
    auto classify=[&](const RenderItem& item){
        if(!item.visible)return false;if(!item.worldBounds)return true;
        std::array<glm::vec4,8> corners;for(int mask=0;mask<8;mask++){const auto& box=*item.worldBounds;corners[mask]=clip*glm::vec4(box[(mask&1)?1:0].x,box[(mask&2)?1:0].y,box[(mask&4)?1:0].z,1);}
        for(int plane=0;plane<6;plane++){bool outside=true;for(const auto& c:corners)outside&=(plane&1?c[plane/2]:-c[plane/2])>c.w+1e-4f*std::max(1.f,std::abs(c.w));if(outside)return false;}return true;
    };
    cameraVisibility_.clear();cameraVisibility_.reserve(items.size());for(const auto& item:items)cameraVisibility_.push_back(classify(item));
    const auto visible=[&](const RenderItem& item){return cameraVisibility_[&item-items.data()];};
    const auto light=view.lightViewProjection.value_or(shadowMatrix());
    const glm::vec2 resolution(float(target.width()),float(target.height()));glDisable(GL_SCISSOR_TEST);glDisable(GL_FRAMEBUFFER_SRGB);glEnable(GL_MULTISAMPLE);glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);glDisable(GL_SAMPLE_COVERAGE);glDisable(GL_POLYGON_OFFSET_FILL);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_TRUE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glCullFace(GL_BACK);glDisable(GL_BLEND);
    if(view.shadow&&view.shadowSize){prepareShadow(view.shadowSize);glBindFramebuffer(GL_FRAMEBUFFER,shadowFbo_);glViewport(0,0,shadowSize_,shadowSize_);glClear(GL_DEPTH_BUFFER_BIT);for(const auto& item:items)if(item.castShadow&&!item.wire&&item.surface.alpha!=AlphaMode::Blend)draw(item,view,projection,cameraMatrix,light,true,resolution,depthState);}
    glBindFramebuffer(GL_FRAMEBUFFER,target.msFbo_?target.msFbo_:linear.fbo());glViewport(0,0,target.width(),target.height());glClearColor(view.background.r,view.background.g,view.background.b,view.background.a);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    if(view.opticsBackdrop){
        GLint scissor[4];glGetIntegerv(GL_SCISSOR_BOX,scissor);glEnable(GL_SCISSOR_TEST);
        const auto color=glm::mix(glm::vec3(view.background),glm::vec3(.65f,.72f,.78f),.36f);
        glClearColor(color.r,color.g,color.b,1);
        for(int i=1;i<12;i+=2){const int x=target.width()*i/12;glScissor(x,0,target.width()*(i+1)/12-x,target.height());glClear(GL_COLOR_BUFFER_BIT);}
        glScissor(scissor[0],scissor[1],scissor[2],scissor[3]);glDisable(GL_SCISSOR_TEST);
    }
    if(environment&&environment->texture){
        if(!std::isfinite(environment->rotation)||std::abs(environment->rotation)>360000||!std::isfinite(environment->exposure)||std::abs(environment->exposure)>16)throw std::runtime_error("ENVIRONMENT_DISPLAY_RANGE");
        glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glDepthMask(GL_FALSE);glUseProgram(sky_->id());const auto skyProjection=glm::perspective(glm::radians(45.f),float(target.width())/target.height(),.05f,100.f);mat4(*sky_,"uSkyInverseProjection",glm::inverse(skyProjection));mat4(*sky_,"uSkyInverseView",glm::inverse(cameraMatrix));glUniform1f(sky_->uniform("uSkyRotation"),environment->rotation);glUniform1f(sky_->uniform("uSkyExposure"),environment->exposure);glUniform1f(sky_->uniform("uSkyIntensity"),environment->intensity);glUniformMatrix3fv(sky_->uniform("uSkyRotationMatrix"),1,GL_FALSE,glm::value_ptr(environment->rotationMatrix));glUniform1i(sky_->uniform("uSky"),0);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,environment->texture->id());glBindSampler(0,0);glBindVertexArray(emptyVao_);glDrawArrays(GL_TRIANGLES,0,3);glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);
    }
    auto drawEffects=[&](bool beforeMeshes){
    for(const auto& batch:effects){if(batch.beforeMeshes!=beforeMeshes)continue;if(batch.vertices.empty())continue;if(batch.surfaceOffset){glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(-1,-1);}else glDisable(GL_POLYGON_OFFSET_FILL);std::span<const EffectVertex> vertices=batch.vertices;std::vector<std::array<EffectVertex,3>> triangles;if(!batch.surfaceOffset&&!batch.painterOrder){triangles.reserve(vertices.size()/3);for(std::size_t i=0;i<vertices.size();i+=3)triangles.push_back({vertices[i],vertices[i+1],vertices[i+2]});}auto distance=[&](const auto& triangle){glm::vec3 center(0);for(const auto& v:triangle)center+=glm::vec3(v.position[0],v.position[1],v.position[2])/3.f;auto d=center-view.eye;return glm::dot(d,d);};/* Coplanar ground/aim/status layers retain the source painter order. */ if(!batch.surfaceOffset&&!batch.painterOrder){std::stable_sort(triangles.begin(),triangles.end(),[&](const auto& a,const auto& b){return distance(a)>distance(b);});}
        glUseProgram(effect_->id());mat4(*effect_,"uView",cameraMatrix);mat4(*effect_,"uProjection",projection);glUniform1i(effect_->uniform("uClipField"),batch.clipField);glUniform1i(effect_->uniform("uUseAtlas"),0);glUniform1i(effect_->uniform("uAtlas"),0);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,white_);glBindSampler(0,noMipSampler_);glDisable(GL_CULL_FACE);if(batch.depth)glEnable(GL_DEPTH_TEST);else glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);if(batch.additive)glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE,GL_ZERO,GL_ONE);else glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);glBindVertexArray(fxVao_);glBindBuffer(GL_ARRAY_BUFFER,fxBuffer_);static_assert(sizeof(std::array<EffectVertex,3>)==sizeof(EffectVertex)*3);auto upload=[&](const void* data,std::size_t count){glBufferSubData(GL_ARRAY_BUFFER,0,count*sizeof(EffectVertex),data);++submissionStats_.draws;glDrawArrays(GL_TRIANGLES,0,static_cast<GLsizei>(count));};if(batch.surfaceOffset||batch.painterOrder){for(std::size_t first=0;first<vertices.size();first+=effectCapacity/3*3)upload(vertices.data()+first,std::min(effectCapacity/3*3,vertices.size()-first));}else{for(std::size_t first=0;first<triangles.size();first+=effectCapacity/3){const auto count=std::min(effectCapacity/3,triangles.size()-first);upload(triangles.data()+first,count*3);}}
    }
    };
    drawEffects(true);glDisable(GL_POLYGON_OFFSET_FILL);glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glDisable(GL_BLEND);
    for(const auto& item:items)if(visible(item)&&!item.wire&&item.surface.alpha!=AlphaMode::Blend)draw(item,view,projection,cameraMatrix,light,false,resolution,colorState);
    std::vector<const RenderItem*> transparent;for(const auto& i:items)if(visible(i)&&!i.wire&&i.surface.alpha==AlphaMode::Blend)transparent.push_back(&i);
    const bool needsOpaque=std::any_of(transparent.begin(),transparent.end(),[](const RenderItem* item){return item->surface.refractionPixels>0&&item->program&&item->program->uniform("u_AltangOpaque")>=0;});
    if(needsOpaque){
        if(!target.opaque_)try{target.opaque_.reset(new RenderTarget(target.width(),target.height(),target.domain_,1,true,true));}catch(const std::runtime_error&){/* Keep alpha blending when the extra target is unavailable. */}
        if(target.opaque_){
            const auto source=target.msFbo_?target.msFbo_:linear.fbo();
            glBindFramebuffer(GL_READ_FRAMEBUFFER,source);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,target.opaque_->fbo());
            glBlitFramebuffer(0,0,target.width(),target.height(),0,0,target.width(),target.height(),GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT,GL_NEAREST);
            glBindFramebuffer(GL_FRAMEBUFFER,source);checkGL();
            colorState.opaqueColor=target.opaque_->texture();colorState.opaqueDepth=target.opaque_->depth_;submissionStats_.opaqueCopied=true;
        }
    }
    std::stable_sort(transparent.begin(),transparent.end(),[&](auto a,auto b){return glm::length(glm::vec3(a->model[3])-view.eye)>glm::length(glm::vec3(b->model[3])-view.eye);});glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);for(const auto* item:transparent)draw(*item,view,projection,cameraMatrix,light,false,resolution,colorState);
    drawEffects(false);
    glDisable(GL_POLYGON_OFFSET_FILL);glEnable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_BLEND);for(const auto& item:items)if(visible(item)&&item.wire)draw(item,view,projection,cameraMatrix,light,false,resolution,wireState);

    if(!deferOutput)finish(target);
}
void Renderer::finish(RenderTarget& target){
    const auto& linear=*target.linear_;glDisable(GL_POLYGON_OFFSET_FILL);if(target.msFbo_){glBindFramebuffer(GL_READ_FRAMEBUFFER,target.msFbo_);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,linear.fbo());glBlitFramebuffer(0,0,target.width(),target.height(),0,0,target.width(),target.height(),GL_COLOR_BUFFER_BIT,GL_NEAREST);}
    glDisable(GL_BLEND);glDisable(GL_CULL_FACE);glDisable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glBindFramebuffer(GL_FRAMEBUFFER,target.fbo());glViewport(0,0,target.width(),target.height());glUseProgram(output_->id());glUniform1i(output_->uniform("u_Image"),0);glUniform1i(output_->uniform("u_Encode"),1);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,linear.texture());glBindSampler(0,0);glBindVertexArray(emptyVao_);++submissionStats_.draws;glDrawArrays(GL_TRIANGLES,0,3);checkGL();
}
void Renderer::composeUI(RenderTarget& target,const SceneView& view,std::span<const EffectVertex> vertices,std::string_view atlasKey,int atlasHeight,std::string_view pixels,const AtlasPatch* patch){
    if(!target.linear_||vertices.size()>8190||vertices.size()%3)throw std::runtime_error("UI_GLYPH_VERTICES");
    if(atlasKey.size()!=64||atlasHeight<1024||atlasHeight>4096||(atlasHeight&(atlasHeight-1)))throw std::runtime_error("UI_GLYPH_ATLAS");
    for(const auto& v:vertices){for(float x:v.position)if(!std::isfinite(x))throw std::runtime_error("UI_GLYPH_NONFINITE");for(float x:v.color)if(!std::isfinite(x)||x<0||x>1)throw std::runtime_error("UI_GLYPH_COLOR");for(float x:v.uv)if(!std::isfinite(x)||x<0||x>1)throw std::runtime_error("UI_GLYPH_UV");}
    if(patch){const auto r=patch->region;if(patch->baseKey!=uiAtlasKey_||atlasHeight!=uiAtlasHeight_||r.x<0||r.y<0||r.z<1||r.w<1||r.z>1024||r.w>atlasHeight||r.x>1024-r.z||r.y>atlasHeight-r.w||pixels.size()!=std::size_t(r.z)*r.w*4)throw std::runtime_error("UI_GLYPH_PATCH");}
    if(pixels.empty()){if(atlasKey!=uiAtlasKey_||atlasHeight!=uiAtlasHeight_)throw std::runtime_error("UI_GLYPH_ATLAS_REQUIRED");}
    else if(!patch&&pixels.size()!=1024ull*atlasHeight*4)throw std::runtime_error("UI_GLYPH_PIXEL_SIZE");
    std::string candidateKey(atlasKey);auto adjusted=std::vector<EffectVertex>(vertices.begin(),vertices.end());for(auto& v:adjusted)v.uv[1]*=float(atlasHeight)/4096;
    State guard;
    if(!pixels.empty()){
        const auto candidate=1-uiAtlasIndex_;glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,uiAtlas_[candidate]);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
        const auto pending=uiAtlasDirtyRegion_;uiAtlasDirtyRegion_={0,0,1024,uiAtlasHeight_};
        if(patch){
            struct CopyFramebuffer{GLuint id{};CopyFramebuffer(){glGenFramebuffers(1,&id);if(!id)throw std::runtime_error("UI_GLYPH_COPY_FBO");++stats.framebuffers;}~CopyFramebuffer(){glDeleteFramebuffers(1,&id);--stats.framebuffers;}}copy;
            glBindFramebuffer(GL_READ_FRAMEBUFFER,copy.id);glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,uiAtlas_[uiAtlasIndex_],0);glReadBuffer(GL_COLOR_ATTACHMENT0);if(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)throw std::runtime_error("UI_GLYPH_COPY_FBO");
            if(pending.z&&pending.w)glCopyTexSubImage2D(GL_TEXTURE_2D,0,pending.x,pending.y,pending.x,pending.y,pending.z,pending.w);
            const auto r=patch->region;glTexSubImage2D(GL_TEXTURE_2D,0,r.x,r.y,r.z,r.w,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        }else glTexSubImage2D(GL_TEXTURE_2D,0,0,0,1024,atlasHeight,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        checkGL();uiAtlasIndex_=candidate;uiAtlasKey_.swap(candidateKey);uiAtlasHeight_=atlasHeight;uiAtlasDirtyRegion_=patch?patch->region:glm::ivec4(0,0,1024,atlasHeight);
    }
    const auto [projection,camera]=viewMatrices(view,target.width(),target.height());glBindFramebuffer(GL_FRAMEBUFFER,target.msFbo_?target.msFbo_:target.linear_->fbo());glViewport(0,0,target.width(),target.height());glDisable(GL_SCISSOR_TEST);glDisable(GL_FRAMEBUFFER_SRGB);glEnable(GL_MULTISAMPLE);glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);glDisable(GL_SAMPLE_COVERAGE);glDisable(GL_POLYGON_OFFSET_FILL);glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_CULL_FACE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(effect_->id());mat4(*effect_,"uView",camera);mat4(*effect_,"uProjection",projection);glUniform1i(effect_->uniform("uClipField"),0);glUniform1i(effect_->uniform("uUseAtlas"),1);glUniform1i(effect_->uniform("uAtlas"),0);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,uiAtlas_[uiAtlasIndex_]);glBindSampler(0,0);glBindVertexArray(fxVao_);glBindBuffer(GL_ARRAY_BUFFER,fxBuffer_);
    if(!adjusted.empty()){glBufferSubData(GL_ARRAY_BUFFER,0,adjusted.size()*sizeof(EffectVertex),adjusted.data());++submissionStats_.draws;glDrawArrays(GL_TRIANGLES,0,static_cast<GLsizei>(adjusted.size()));}checkGL();finish(target);
}
void Renderer::present(const RenderTarget& target,int width,int height){presentRegion(target,width,height,{0,0,width,height});}
void Renderer::presentRegion(const RenderTarget& target,int width,int height,glm::ivec4 region){if(width<1||height<1)return;State guard;glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,width,height);glDisable(GL_FRAMEBUFFER_SRGB);glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);glDisable(GL_CULL_FACE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);glViewport(region.x,height-region.y-region.w,region.z,region.w);glUseProgram(output_->id());glUniform1i(output_->uniform("u_Image"),0);glUniform1i(output_->uniform("u_Encode"),0);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,target.texture());glBindSampler(0,0);glBindVertexArray(emptyVao_);glDrawArrays(GL_TRIANGLES,0,3);checkGL();}
}
