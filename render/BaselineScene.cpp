#include "BaselineScene.h"
#include "SurfaceMaterial.h"
#include "Effects.h"
#include "Game2D.h"
#include "NativeText2D.h"
#include <chrono>
#include "BattleGraphics.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
namespace altang {
namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void displayAim(Json& state,const Json& presentation){
    if(!presentation.contains("angle"))return;
    const double angle=presentation.at("angle"),power=presentation.at("power");
    require(std::isfinite(angle)&&angle>=0&&angle<360&&std::isfinite(power)&&power>=0&&power<=1,"NATIVE_DISPLAY_AIM");
    if(state.at("first")=="P"&&!state.at("paused").get<bool>()&&(state.at("phase")=="prepare"||state.at("phase")=="aim")){
        state["angle"]=angle;state["power"]=power;
    }
}
// Timestamp pairs are polled only after availability; never wait on the GPU for telemetry.
struct BattleGpuTimer {
    struct Slot{GLuint query[2]{};std::uint64_t frame{};};std::array<Slot,3> slots{};
    std::uint64_t serial{},sample{};std::optional<double> milliseconds;
    ~BattleGpuTimer(){for(auto& slot:slots)if(slot.query[0])glDeleteQueries(2,slot.query);}
    struct Scope{BattleGpuTimer* owner;Slot* slot;~Scope(){if(slot){glQueryCounter(slot->query[1],GL_TIMESTAMP);slot->frame=owner->serial;}}};
    Scope measure(){
        ++serial;Slot* available=nullptr;
        for(auto& slot:slots){
            if(slot.frame){GLint ready=0;glGetQueryObjectiv(slot.query[1],GL_QUERY_RESULT_AVAILABLE,&ready);if(!ready)continue;
                GLuint64 start=0,end=0;glGetQueryObjectui64v(slot.query[0],GL_QUERY_RESULT,&start);glGetQueryObjectui64v(slot.query[1],GL_QUERY_RESULT,&end);
                if(slot.frame>sample&&end>=start){sample=slot.frame;milliseconds=double(end-start)/1000000.;}slot.frame=0;}
            if(!available)available=&slot;
        }
        if(available){if(!available->query[0])glGenQueries(2,available->query);glQueryCounter(available->query[0],GL_TIMESTAMP);}
        return {this,available};
    }
};
}
struct BaselineScene::Impl {
    Renderer renderer;
    BattleGpuTimer gpuTimer;PixelStream pixels3D,pixels2D;
    std::filesystem::path resources;
    std::unique_ptr<RenderTarget> preview,editorTarget;std::uint64_t editorOwner{};std::map<std::string,std::shared_ptr<Mesh>> editorMeshes;std::map<std::string,std::shared_ptr<Texture>> editorImages;std::map<std::string,std::shared_ptr<const Json>> editorImageSources;std::size_t frameVertices{},framePolygons{};
    Json battleImageRows=Json::array();std::map<std::string,std::shared_ptr<Texture>> battleImages;
    Json previewImageRows=Json::array();std::map<std::string,std::shared_ptr<Texture>> previewImages;
    std::shared_ptr<Mesh> previewSphere,previewPlane,previewStone;
    std::shared_ptr<Program> validatedProgram;
    std::shared_ptr<Program> previewSurfaceProgram;
    std::string validatedSignature,pbrSignature;
    std::uint64_t previewOwner{};
    std::shared_ptr<const ModelAsset> rigModel;
    std::shared_ptr<Mesh> rigMesh;
    std::string rigPoseKey;
    std::optional<RigPose> rigPose;
    std::map<std::string,std::shared_ptr<Texture>> preparePreviewImages(const Json& rows,std::size_t maximum){
        require(rows.is_array()&&rows.size()<=maximum,"NATIVE_PREVIEW_IMAGES");
        if(rows==previewImageRows)return previewImages;
        std::map<std::string,std::shared_ptr<Texture>> images;
        for(const auto& row:rows){const auto id=row.at("id").get<std::string>();require(!images.contains(id),"NATIVE_PREVIEW_IMAGE_DUPLICATE");
            const auto old=std::find_if(previewImageRows.begin(),previewImageRows.end(),[&](const Json& value){return value.at("id")==id;});
            if(old!=previewImageRows.end()&&*old==row)images.emplace(id,previewImages.at(id));
            else images.emplace(id,std::make_shared<Texture>(row.at("view"),row.at("sampler"),unbase64(row.at("pixelsBase64").get_ref<const std::string&>())));
        }return images;
    }
    void readPreview(const RenderTarget& framebuffer,Json& reply,std::span<std::uint8_t> output){
        const auto bytes=std::size_t(framebuffer.width())*framebuffer.height()*4;
        if(!output.empty()){require(output.size()>=bytes,"PREVIEW_OUTPUT_SIZE");framebuffer.pixels(output.first(bytes),true);reply["pixelBytes"]=bytes;}
        else{std::string pixels(bytes,'\0');framebuffer.pixels(std::span(reinterpret_cast<std::uint8_t*>(pixels.data()),pixels.size()),true);reply["rgba"]=base64(pixels);}
    }
    std::shared_ptr<EnvironmentTexture> environment;
    EnvironmentView environmentView;
    std::shared_ptr<Program> graphProgram(const Json& graph,const std::string& master){
        auto clean=graph;clean.erase("layout");const auto signature=sha256(canonical(clean));
        if(master=="MM_StandardPBR"){
            if(pbrSignature.empty()){auto reference=parseJson(readFile(resources/"materials/MM_StandardPBR.json")).at("committedBundle").at("graph");reference.erase("layout");pbrSignature=sha256(canonical(reference));}
            require(signature==pbrSignature,"NATIVE_PBR_GRAPH_NOT_CONNECTED");return {};
        }
        require(master=="MM_Unlit","NATIVE_GRAPH_PROFILE");if(validatedProgram&&validatedSignature==signature)return validatedProgram;
        const auto compiled=compileUnlitGraph(clean,readFile(resources/"materials/MM_Unlit.Surface.vert"),readFile(resources/"materials/MM_Unlit.Surface.frag"));
        for(const auto& [id,uniform]:compiled.parameters){(void)uniform;require(id=="MM_Unlit_color","NATIVE_BASELINE_PARAMETER_UNSUPPORTED");}
        auto program=std::make_shared<Program>(compiled.vertex,compiled.fragment);validatedProgram=program;validatedSignature=signature;return program;
    }
    std::map<std::string,std::weak_ptr<Program>> surfacePrograms;
    std::shared_ptr<Program> surfaceProgram(const Json& row){
        const auto abi=surfaceParameterABI(row.at("parameters"));const auto& source=row.at("program");const auto key=sha256(canonical(Json::array({source,abi})));
        if(auto found=surfacePrograms.find(key);found!=surfacePrograms.end())if(auto program=found->second.lock())return program;
        std::erase_if(surfacePrograms,[](const auto& pair){return pair.second.expired();});require(surfacePrograms.size()<128,"SURFACE_PROGRAM_LIMIT");
        auto program=std::make_shared<Program>(source.at("vertex").get_ref<const std::string&>(),source.at("fragment").get_ref<const std::string&>(),"Surface",abi);surfacePrograms[key]=program;return program;
    }
    std::unique_ptr<RenderTarget> boardTarget;std::unique_ptr<NativeText2D> boardText;std::string boardAtlas;std::vector<EffectVertex> boardGeometry;
    std::unique_ptr<RenderTarget> target;
    std::shared_ptr<Mesh> stone,stoneMedium,field,proceduralField;
    glm::mat4 fieldFit{1};
    struct Bound {std::shared_ptr<Mesh> mesh;glm::mat4 model{1};std::vector<Surface> surfaces;std::vector<std::shared_ptr<Program>> programs;std::shared_ptr<Bound> medium;bool sceneModel{};std::vector<bool> castShadow;};
    std::optional<Bound> boundField;
    std::map<std::string,Bound> boundStones;
    std::optional<Bound> visualField;std::map<std::string,Bound> visualStones;std::map<std::string,bool> geometryLods;Json models=Json::object(),lodsUsed=Json::object();
    std::map<std::string,std::shared_ptr<Mesh>> visualMeshes;
    Json sourceBindings={{"meshes",Json::array()},{"stones",Json::array()},{"field",nullptr}},sourceVisual=nullptr;std::shared_ptr<const EnvironmentData> sourceEnvironment;
    struct VisualState{std::string key;std::optional<Bound> field;std::map<std::string,Bound> stones;std::map<std::string,std::shared_ptr<Mesh>> meshes;Json imageRows,source;std::map<std::string,std::shared_ptr<Texture>> images;};
    std::string visualKey;std::optional<VisualState> inactiveVisual;
    SceneView lighting,lastView;GameCamera camera;EffectLods lods;std::uint64_t cameraGeneration{};double cameraClock{};
    Json bindings={{"field",false},{"roles",Json::array()},{"meshes",0}};
    explicit Impl(const std::filesystem::path& resources):renderer(resources),resources(resources){
        stone=std::make_shared<Mesh>(stoneMesh());
        stoneMedium=std::make_shared<Mesh>(stoneMesh(true));
        const auto bytes=readFile(resources/"examples/provided-static-7400.fbx");
        const auto model=importModel(std::as_bytes(std::span(bytes.data(),bytes.size())),"provided-static-7400.fbx");
        glm::vec3 low(INFINITY),high(-INFINITY);for(const auto& v:model.vertices){const glm::vec3 p(v.position[0],v.position[1],v.position[2]);low=glm::min(low,p);high=glm::max(high,p);}
        const auto extent=high-low;require(extent.x>0&&extent.y>0&&extent.z>0,"BASELINE_FIELD_BOUNDS");
        // Match the 2D field (48..912, 48..552) in the shared 100 logical units/metre space.
        fieldFit=glm::scale(glm::mat4(1),glm::vec3(8.64f,.18f,5.04f)/extent)*glm::translate(glm::mat4(1),glm::vec3(-(low.x+high.x)/2,-high.y,-(low.z+high.z)/2));
        field=std::make_shared<Mesh>(model);
    }
};
BaselineCamera baselineCamera(bool threeD,int width,int height){
    require(width>=64&&height>=64&&width<=4096&&height<=4096&&std::size_t(width)*height<=8294400,"BASELINE_SIZE");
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
bool BaselineScene::useVisual(const std::string& key){
    if(key.empty())return false;auto& p=*impl_;if(p.visualKey==key)return true;
    if(!p.inactiveVisual||p.inactiveVisual->key!=key)return false;
    auto& v=*p.inactiveVisual;using std::swap;swap(p.visualKey,v.key);swap(p.visualField,v.field);swap(p.visualStones,v.stones);swap(p.visualMeshes,v.meshes);swap(p.battleImageRows,v.imageRows);swap(p.battleImages,v.images);swap(p.sourceVisual,v.source);return true;
}
void BaselineScene::setBindings(const Json& definition,std::shared_ptr<const EnvironmentData> decoded,bool visual,const std::string& cacheKey){
    require(cacheKey.size()<=8192,"BATTLE_VISUAL_KEY");if(visual&&useVisual(cacheKey))return;
    require(definition.is_object()&&definition.at("meshes").is_array()&&definition.at("meshes").size()<=(visual?42:21)&&definition.at("stones").is_array()&&definition.at("stones").size()<=20,"SCENE_BINDINGS");
    std::map<std::string,std::shared_ptr<Mesh>> meshes;
    for(const auto& asset:definition.at("meshes")){
        const auto hash=asset.at("metadata").at("payloadSHA256").get<std::string>();require(!meshes.contains(hash),"SCENE_DUPLICATE_MESH");
        if(visual&&impl_->visualMeshes.contains(hash)){require(contentHash("mesh","1",asset.at("data"))==hash,"SCENE_MESH_HASH");meshes.emplace(hash,impl_->visualMeshes.at(hash));continue;}
        const auto model=modelFromJson(sceneMeshModelJson(asset));require(!model.rig,"SCENE_STATIC_ONLY");meshes.emplace(hash,std::make_shared<Mesh>(model));
    }
    std::map<std::string,std::shared_ptr<Texture>> images;
    const auto& imageRows=definition.value("images",Json::array());require(imageRows.is_array()&&imageRows.size()<=128,"SCENE_IMAGES");
    for(const auto& row:imageRows){const auto id=row.at("id").get<std::string>();require(!images.contains(id),"SCENE_DUPLICATE_IMAGE");const auto old=std::find_if(impl_->battleImageRows.begin(),impl_->battleImageRows.end(),[&](const Json& value){return value.at("id")==id;});if(old!=impl_->battleImageRows.end()&&*old==row)images.emplace(id,impl_->battleImages.at(id));else images.emplace(id,std::make_shared<Texture>(row.at("view"),row.at("sampler"),unbase64(row.at("pixelsBase64").get_ref<const std::string&>()),ResourceDomain::Game));}
    const auto surface=[&](const Json& value){
        Impl::Bound result;
        if(value.contains("mesh")){const auto found=meshes.find(value.at("mesh").get<std::string>());require(found!=meshes.end(),"SCENE_MESH_REFERENCE");result.mesh=found->second;}
        else{require(visual,"SCENE_MESH_REFERENCE");const auto shape=value.at("geometry").get<std::string>();require(shape=="stone"||shape=="stoneMedium"||shape=="field","SCENE_MESH_REFERENCE");if(shape=="field"){if(!impl_->proceduralField)impl_->proceduralField=std::make_shared<Mesh>(boxMesh());result.mesh=impl_->proceduralField;}else result.mesh=shape=="stone"?impl_->stone:impl_->stoneMedium;}
        result.sceneModel=value.value("sceneModel",!visual);
        const auto& m=value.at("model");require(m.is_array()&&m.size()==16,"SCENE_MODEL_MATRIX");for(std::size_t i=0;i<16;++i){const double n=m[i].get<double>();require(std::isfinite(n)&&std::abs(n)<=1000000,"SCENE_MODEL_MATRIX");glm::value_ptr(result.model)[i]=float(n);}validatedNormalMatrix(result.model);
        require(std::abs(result.model[0][3])+std::abs(result.model[1][3])+std::abs(result.model[2][3])+std::abs(result.model[3][3]-1)<1e-5f,"SCENE_MODEL_MATRIX");
        const auto& colors=value.at("colors");require(colors.is_array()&&colors.size()==result.mesh->materialSlots(),"SCENE_SLOT_COLORS");
        const auto materials=value.value("materials",Json::array());require(materials.is_array()&&(materials.empty()||materials.size()==colors.size()),"SCENE_SLOT_MATERIALS");
        for(std::size_t i=0;i<colors.size();++i){
            const auto& color=colors[i];require(color.is_array()&&color.size()==3,"SCENE_SLOT_COLOR");
            Surface material;material.pbr=false;for(int c=0;c<3;++c){const double n=color[c].get<double>();require(std::isfinite(n)&&n>=0&&n<=1,"SCENE_SLOT_COLOR");material.color[c]=float(n);}
            std::shared_ptr<Program> program;
            if(!materials.empty()){
                const auto& row=materials[i];const auto master=row.at("masterId").get<std::string>();require(master=="MM_Unlit"||master=="MM_StandardPBR"||master=="native-surface"||visual&&master=="legacy","SCENE_MATERIAL_PROFILE");
                if(master=="native-surface"){program=impl_->surfaceProgram(row);material=customSurface(row.at("parameters"),row.at("settings"),images);}
                else if(master=="legacy"){material=readSurface(row.at("color"));material.legacy=true;material.wood=row.value("wood",false);material.specular=row.value("specular",.32f);material.shininess=row.value("shininess",72.f);material.reflection=row.value("reflection",.18f);if(row.contains("emission"))for(int c=0;c<3;c++)material.emission[c]=row.at("emission")[c].get<float>();}
                else{if(row.contains("graph"))program=impl_->graphProgram(row.at("graph"),master);material=master=="MM_StandardPBR"?pbrSurface(row.at("values"),row.at("settings"),images):readSurface(row.at("values").at("MM_Unlit_color"));
                    if(master=="MM_Unlit"){require(row.at("settings").at("mode")=="Opaque","SCENE_UNLIT_MODE");material.doubleSided=row.at("settings").at("doubleSided").get<bool>();}}
            }
            result.castShadow.push_back(materials.empty()||materials[i].value("castShadow",true));
            result.surfaces.push_back(std::move(material));result.programs.push_back(std::move(program));
        }
        return result;
    };
    std::optional<Impl::Bound> field;if(!definition.at("field").is_null())field=surface(definition.at("field"));
    std::map<std::string,Impl::Bound> stones;Json roles=Json::array();
    for(const auto& row:definition.at("stones")){
        std::string key;
        if(visual){const auto id=row.at("id").get<std::uint64_t>();require(id>0&&id<=9007199254740991ull,"SCENE_STONE_ID");key=std::to_string(id);}
        else{const auto side=row.at("side").get<std::string>();const auto number=row.at("number").get<int>();require((side=="P"||side=="E")&&number>=1&&number<=10,"SCENE_STONE_ROLE");key=side+":"+std::to_string(number);}
        require(!stones.contains(key),"SCENE_DUPLICATE_ROLE");auto bound=surface(row);if(visual&&row.contains("medium")){bound.medium=std::make_shared<Impl::Bound>(surface(row.at("medium")));require(bound.medium->surfaces.size()==bound.surfaces.size()&&bound.medium->sceneModel==bound.sceneModel,"SCENE_LOD_LAYOUT");for(int c=0;c<4;c++)for(int r=0;r<4;r++)require(std::abs(bound.model[c][r]-bound.medium->model[c][r])<1e-6f,"SCENE_LOD_MODEL");}stones.emplace(key,std::move(bound));roles.push_back(key);
    }
    if(visual){
        if(!impl_->visualKey.empty())impl_->inactiveVisual=Impl::VisualState{std::move(impl_->visualKey),std::move(impl_->visualField),std::move(impl_->visualStones),std::move(impl_->visualMeshes),std::move(impl_->battleImageRows),std::move(impl_->sourceVisual),std::move(impl_->battleImages)};
        impl_->visualKey=cacheKey;impl_->battleImageRows=imageRows;impl_->battleImages=std::move(images);impl_->visualField=std::move(field);impl_->visualStones=std::move(stones);impl_->visualMeshes=std::move(meshes);impl_->sourceVisual=definition;return;
    }
    SceneView lighting;
    if(definition.contains("lights")){
        const auto& l=definition.at("lights");auto vector=[](const Json& a){require(a.is_array()&&a.size()==3,"SCENE_LIGHT");glm::vec3 v;for(int c=0;c<3;++c){v[c]=a[c].get<float>();require(std::isfinite(v[c])&&std::abs(v[c])<=1000000,"SCENE_LIGHT");}return v;};
        lighting.ambient=vector(l.at("ambient"));lighting.direction=vector(l.at("direction"));require(glm::length(lighting.direction)>1e-6,"SCENE_LIGHT_DIRECTION");lighting.directionColor=vector(l.at("directionColor"));
        const auto& points=l.at("points");require(points.is_array()&&points.size()<=4,"SCENE_LIGHT_COUNT");for(std::size_t i=0;i<points.size();++i){lighting.pointPosition[i]=vector(points[i].at("position"));lighting.pointColor[i]=vector(points[i].at("color"));lighting.pointRange[i]=points[i].at("range").get<float>();require(std::isfinite(lighting.pointRange[i])&&lighting.pointRange[i]>0,"SCENE_LIGHT_RANGE");}
    }
    std::shared_ptr<EnvironmentTexture> environment;EnvironmentView environmentView;
    if(definition.contains("environment")&&!definition.at("environment").is_null()){
        const auto& row=definition.at("environment");if(!decoded){require(row.contains("asset"),"ENVIRONMENT_PREWARM_REQUIRED");decoded=std::make_shared<EnvironmentData>(environmentFromAsset(row.at("asset")));}
        environment=impl_->sourceEnvironment&&impl_->sourceEnvironment->asset.at("metadata").at("sourceSHA256")==decoded->asset.at("metadata").at("sourceSHA256")?impl_->environment:std::make_shared<EnvironmentTexture>(*decoded);environmentView={environment.get(),-row.value("rotation",0.f),row.value("exposure",0.f)};
        if(row.contains("intensity")){
            environmentView.rotation=row.at("yaw");environmentView.exposure=0;environmentView.intensity=row.at("intensity");require(std::isfinite(environmentView.intensity)&&environmentView.intensity>=0&&environmentView.intensity<=100,"ENVIRONMENT_INTENSITY");
            const auto& matrix=row.at("rotationMatrix");require(matrix.is_array()&&matrix.size()==9,"ENVIRONMENT_ROTATION");for(int i=0;i<9;i++){const float value=matrix[i];require(std::isfinite(value)&&std::abs(value)<=1.00001f,"ENVIRONMENT_ROTATION");glm::value_ptr(environmentView.rotationMatrix)[i]=value;}
            const auto gram=glm::transpose(environmentView.rotationMatrix)*environmentView.rotationMatrix;for(int i=0;i<3;i++)for(int j=0;j<3;j++)require(std::abs(gram[i][j]-(i==j?1.f:0.f))<1e-4f,"ENVIRONMENT_ROTATION");require(glm::determinant(environmentView.rotationMatrix)>0,"ENVIRONMENT_ROTATION");
        }
        require(std::isfinite(environmentView.rotation)&&std::abs(environmentView.rotation)<=360000&&std::isfinite(environmentView.exposure)&&std::abs(environmentView.exposure)<=16,"ENVIRONMENT_DISPLAY_RANGE");
    }
    Json info={{"environment",bool(environment)},{"field",bool(field)},{"roles",roles},{"meshes",meshes.size()},{"images",images.size()},{"backend","OpenGL PBR"},{"digest",sha256(canonical(definition))}};
    impl_->battleImageRows=imageRows;impl_->battleImages=images;auto source=definition;impl_->boundField.swap(field);impl_->boundStones.swap(stones);impl_->bindings.swap(info);impl_->lighting=lighting;impl_->environment.swap(environment);impl_->environmentView=environmentView;impl_->sourceBindings.swap(source);impl_->sourceEnvironment=std::move(decoded);impl_->sourceVisual=nullptr;
    impl_->visualField.reset();impl_->visualStones.clear();impl_->visualMeshes.clear();impl_->geometryLods.clear();
    impl_->visualKey.clear();impl_->inactiveVisual.reset();
}
Json BaselineScene::bindingInfo()const{return impl_->bindings;}
Json BaselineScene::displayInfo()const{return {{"vertices",impl_->frameVertices},{"polygons",impl_->framePolygons},{"models",impl_->models},{"lods",impl_->lodsUsed},{"samples",impl_->target?impl_->target->samples():1},{"shadowSize",impl_->lastView.shadowSize},{"textureQuality",impl_->lastView.textureQuality},{"mipDistance",impl_->lastView.mipDistance},{"particleLimit",impl_->lastView.particleLimit},{"drawCalls",impl_->renderer.submissionStats().draws},{"opaqueCopied",impl_->renderer.submissionStats().opaqueCopied},{"gpuMs",impl_->gpuTimer.milliseconds?Json(*impl_->gpuTimer.milliseconds):Json(nullptr)},{"gpuSampleFrame",impl_->gpuTimer.sample},{"renderFrame",impl_->gpuTimer.serial}};}
void BaselineScene::render(std::span<const DisplayStone> stones,bool threeD,int width,int height,bool overlayOnly,const Json* state,const Json& options){
    require(width>=64&&height>=64&&width<=4096&&height<=4096&&std::size_t(width)*height<=8294400&&(!overlayOnly||!threeD)&&stones.size()<=20,"BASELINE_SIZE");
    auto& p=*impl_;const BattleGraphics graphics(options.value("graphics",Json::object()),options.value("reduced",false));
    GLint supported=1;glGetIntegerv(GL_MAX_SAMPLES,&supported);int aaSamples=threeD?graphics.samples:1;while(aaSamples>supported&&aaSamples>1)aaSamples/=2;
    if(!p.target||p.target->width()!=width||p.target->height()!=height||p.target->samples()!=aaSamples){auto target=p.renderer.prepareTarget(width,height,ResourceDomain::Game,aaSamples,&p.boardTarget);p.target.swap(target);}
    SceneView view=p.lighting;view.textureQuality=graphics.view.textureQuality;view.shadowSize=graphics.view.shadowSize;view.particleLimit=graphics.view.particleLimit;view.mipDistance=graphics.view.mipDistance;
    view.eye=threeD?glm::vec3(7,9,9):glm::vec3(0,10,0);view.target={0,0,0};view.orthographic=!threeD;view.span=overlayOnly?9.6f:10.2f;view.shadow=threeD&&view.shadowSize>0;view.background=overlayOnly?glm::vec4(0):linearColor(options.value("background",std::string("#26382c")));
    if(threeD&&state){
        Json cameraState=*state;cameraState["stage"]=state->at("progression").at("stage");
        const auto generation=state->at("generation").get<std::uint64_t>();const double clock=state->value("visualClock",state->at("clock").get<double>());
        const bool reset=generation!=p.cameraGeneration;std::optional<BossCamera> boss;
        const auto cinematic=state->value("presentation",Json::object());if(cinematic.value("active",false))boss=BossCamera{cinematic.at("x"),cinematic.at("y"),38,cinematic.at("id")};
        const auto camera=p.camera.update(cameraState,std::max(0.0,clock-p.cameraClock),state->at("paused"),reset||options.value("snap",false),graphics.reduced,boss,double(width)/height);
        view.eye=camera.eye;view.target=camera.target;view.offset=camera.offset;p.cameraGeneration=generation;p.cameraClock=clock;
    }
    if(threeD&&options.contains("camera"))view=frameCamera(view,options.at("camera"),width,height);
    else if(threeD&&options.contains("cameraTransition")){const auto& transition=options.at("cameraTransition");if(!graphics.reduced)view=topViewTransition(view,height,transition.at("scale").get<double>(),transition.at("progress").get<double>());}
    view.time=state?float(state->value("clock",0.)):0.f;
    p.lastView=view;
    std::vector<RenderItem> items;
    const auto append=[&](const Impl::Bound& bound,const glm::mat4& model,const Mesh* shadow=nullptr){for(std::size_t slot=0;slot<bound.surfaces.size();++slot){RenderItem item{bound.mesh.get(),model,bound.surfaces[slot],bound.programs[slot].get(),static_cast<std::uint32_t>(slot)};item.castShadow=bound.castShadow[slot];item.shadowMesh=shadow;items.push_back(std::move(item));}};
    if(p.visualField&&(!overlayOnly||p.boundField))append(*p.visualField,p.visualField->model);
    else if(p.boundField)append(*p.boundField,p.boundField->model);
    else if(!overlayOnly){Surface ground;ground.color={.42,.28,.15,1};ground.roughness=.8f;items.push_back({p.field.get(),p.fieldFit,ground});}
    p.models=Json::object();p.lodsUsed=Json::object();std::set<std::string> live;
    for(std::size_t index=0;index<stones.size();++index){const auto& stone=stones[index];
        require(std::isfinite(stone.x)&&std::isfinite(stone.y)&&std::isfinite(stone.radius)&&stone.radius>0&&stone.radius<=480,"BASELINE_STONE");
        const auto role=std::string(stone.enemy?"E:":"P:")+std::to_string(stone.number);const auto found=p.boundStones.find(role);
        const Json unit=state?state->at("units")[index]:Json{{"x",stone.x},{"y",stone.y},{"r",stone.radius}};const auto id=unit.contains("id")?std::to_string(unit.at("id").get<std::uint64_t>()):std::to_string(index);live.insert(id);
        const auto visual=p.visualStones.find(id);const bool linked=!stone.boss&&found!=p.boundStones.end();
        if(overlayOnly&&!linked)continue;
        const Impl::Bound* bound=visual!=p.visualStones.end()?&visual->second:linked?&found->second:nullptr;
        glm::mat4 model=stoneModel(unit,graphics.reduced);bool low=false;
        if(bound){model=(bound->sceneModel?glm::translate(glm::mat4(1),gameWorld(stone.x,stone.y))*stoneDeformation(unit,graphics.reduced):model)*bound->model;
            const auto* high=bound;low=bound->medium&&lowStone(projectedStoneDiameter(view,width,height,model),height,p.geometryLods[id],state&&unit.at("id")==state->at("actorId"),graphics.lod);p.geometryLods[id]=low;
            if(low)bound=bound->medium.get();append(*bound,model,high->mesh.get());
        }else{Surface material;material.color=stone.enemy?glm::vec4(.10,.13,.18,1):glm::vec4(.88,.91,.95,1);items.push_back({p.stone.get(),model,material});}
        p.models[id]=std::vector<float>(glm::value_ptr(model),glm::value_ptr(model)+16);p.lodsUsed[id]=low;
        continue;
    }
    std::erase_if(p.geometryLods,[&](const auto& row){return !live.contains(row.first);});
    EffectGeometry geometry;std::vector<EffectBatch> batches;
    if(state&&!overlayOnly){Json visual=*state;visual["stage"]=state->at("progression").at("stage");std::vector<EffectSample> samples;
        if(options.contains("presentation")){
            const auto& presentation=options.at("presentation");require(presentation.is_object()&&presentation.dump().size()<65536,"NATIVE_3D_PRESENTATION");
            displayAim(visual,presentation);
            if(!presentation.at("aim").is_null())for(const auto* key:{"startRadius","maxRadius","angleError"}){const double value=presentation.at("aim").at(key).get<double>();require(std::isfinite(value)&&value>=0&&value<=(std::string_view(key)=="angleError"?180:10000),"NATIVE_3D_AIM");}
            const double radius=presentation.at("abilityRadius").get<double>();require(std::isfinite(radius)&&radius>=0&&radius<=10000,"NATIVE_3D_RANGE");visual["nativeView"]=presentation;
        }
        const auto& ages=state->at("effectAges");for(const auto& e:state->at("effects")){const auto key=std::to_string(e.value("nativeSequence",0ull));samples.push_back({&e,ages.value(key,0.0)});}
        static const auto falling=stoneMesh(true);geometry=buildEffects(visual,samples,view,width,height,falling,p.lods,state->at("presentation").value("active",false));
        batches={{geometry.ground,false,false,true,true},{geometry.aim,false,false,true,true},{geometry.status,false,false,true,true},
            {geometry.particles,false,false,true},{geometry.additive,false,true,true},{geometry.outside,false,false,false},{geometry.outsideAdditive,false,true,false}};
    }
    p.frameVertices=p.framePolygons=0;for(const auto& item:items){const auto count=item.materialSlot?item.mesh->slotTriangles(*item.materialSlot):item.mesh->triangles();p.frameVertices+=count*3;p.framePolygons+=count;}for(const auto& batch:batches){p.frameVertices+=batch.vertices.size();p.framePolygons+=batch.vertices.size()/3;}
    if(view.shadow){std::vector<std::array<glm::vec3,2>> receivers,casters;
        for(const auto& item:items){const auto local=(item.shadowMesh?item.shadowMesh:item.mesh)->bounds();std::array<glm::vec3,2> box{glm::vec3(INFINITY),glm::vec3(-INFINITY)};
            for(int mask=0;mask<8;mask++){const auto point=glm::vec3(item.model*glm::vec4(local[mask&1].x,local[(mask>>1)&1].y,local[(mask>>2)&1].z,1));box[0]=glm::min(box[0],point);box[1]=glm::max(box[1],point);}receivers.push_back(box);if(item.castShadow)casters.push_back(box);}
        view.lightViewProjection=sceneShadowMatrix(view.direction,receivers,casters);
    }
    p.lastView=view;
    const auto timing=p.gpuTimer.measure();
    p.renderer.render(*p.target,items,view,batches,false,threeD&&p.environment?&p.environmentView:nullptr);
}
void BaselineScene::present(int width,int height)const{require(bool(impl_->target),"BASELINE_NOT_RENDERED");impl_->renderer.present(*impl_->target,width,height);}
std::vector<unsigned char> BaselineScene::pixels()const{require(bool(impl_->target),"BASELINE_NOT_RENDERED");std::vector<unsigned char> pixels(std::size_t(impl_->target->width())*impl_->target->height()*4);impl_->target->pixels(pixels,true);return pixels;}
void BaselineScene::pixels(std::span<std::uint8_t> output,bool topDown)const{require(bool(impl_->target),"BASELINE_NOT_RENDERED");impl_->target->pixels(output,topDown);}
void BaselineScene::streamPixels(std::span<std::uint8_t> output,Json& frame,const Json& request){
    frame["pixelKey"]=request.value("pixelKey",std::string());
    impl_->pixels3D.read(*impl_->target,output,frame,request.value("pixelScope",std::string()),!request.value("asyncPixels",false),!request.value("bottomUp",false));
}
}

namespace altang {
BaselineCamera BaselineScene::camera(bool threeD,int width,int height)const{
 if(!threeD)return baselineCamera(false,width,height);
 const auto [projection,view]=viewMatrices(impl_->lastView,width,height);const auto inverse=glm::inverse(view);return {projection,view,impl_->lastView.eye,glm::vec3(inverse[0]),glm::vec3(inverse[1])};
}
std::optional<std::array<double,2>> BaselineScene::logicalPoint(double x,double y,int width,int height)const{
 if(!std::isfinite(x)||!std::isfinite(y)||x<0||y<0||x>width||y>height)return {};
 const auto c=camera(true,width,height);const auto inverse=glm::inverse(c.projection*c.view);
 auto a=inverse*glm::vec4(float(2*x/width-1),float(1-2*y/height),-1,1),b=inverse*glm::vec4(float(2*x/width-1),float(1-2*y/height),1,1);a/=a.w;b/=b.w;
 const auto direction=glm::vec3(b-a);if(std::abs(direction.y)<1e-7f)return {};const float t=-a.y/direction.y;if(t<0||t>1)return {};const auto p=glm::vec3(a)+direction*t;
 const double lx=480+p.x*100,ly=300+p.z*100;if(lx<0||ly<0||lx>960||ly>600)return {};return std::array{lx,ly};
}
}

namespace altang {
void BaselineScene::resetPreview(){impl_->preview.reset();impl_->previewImages.clear();impl_->previewImageRows=Json::array();impl_->rigMesh.reset();impl_->rigModel.reset();impl_->rigPose.reset();impl_->rigPoseKey.clear();impl_->previewOwner=0;}
void BaselineScene::recover(){
    auto candidate=std::make_unique<BaselineScene>(impl_->resources);candidate->setBindings(impl_->sourceBindings,impl_->sourceEnvironment);
    if(!impl_->sourceVisual.is_null())candidate->setBindings(impl_->sourceVisual,{},true,impl_->visualKey);impl_.swap(candidate->impl_);
}
Json BaselineScene::materialCall(const Json& request,std::span<std::uint8_t> output){
    auto& p=*impl_;const auto op=request.at("op").get<std::string>();
    if(op=="preview-close"){if(request.value("owner",0ull)==p.previewOwner)resetPreview();return {{"ok",true}};}
    const auto master=request.at("masterId").get<std::string>();const bool generic=master=="native-surface";
    const auto program=generic?p.surfaceProgram(request):p.graphProgram(request.at("graph"),master);
    if(generic)p.previewSurfaceProgram=program;
    if(op=="validate-material")return {{"ok",true},{"backend","OpenGL GLSL330"},{"programId",program?program->id():p.renderer.pbr().id()},{"reflection",program?program->reflection():p.renderer.pbr().reflection()}};
    require(op=="preview-material","NATIVE_PREVIEW_OPERATION");
    const int width=request.at("width").get<int>(),height=request.at("height").get<int>();require(width>0&&height>0&&width<=4096&&height<=4096&&std::uint64_t(width)*height<=8294400,"NATIVE_PREVIEW_SIZE");
    const auto& rows=request.at("images");const bool imagesReused=rows==p.previewImageRows;auto images=p.preparePreviewImages(rows,generic?15:7);
    const auto surface=generic?customSurface(request.at("parameters"),request.at("settings"),images):master=="MM_StandardPBR"?pbrSurface(request.at("values"),request.at("settings"),images):readSurface(request.at("values").at("MM_Unlit_color"));
    const auto shape=request.value("shape",std::string("sphere"));require(shape=="sphere"||shape=="plane"||shape=="stone"||shape=="field","NATIVE_PREVIEW_SHAPE");
    std::shared_ptr<Mesh>* mesh=shape=="sphere"?&p.previewSphere:shape=="stone"?&p.previewStone:&p.previewPlane;
    if(!*mesh)*mesh=std::make_shared<Mesh>(shape=="sphere"?sphereMesh(24,16):shape=="stone"?stoneMesh():planeMesh(),ResourceDomain::Editor);
    const double yaw=request.value("yaw",.6),elevation=request.value("elevation",.35),distance=request.value("distance",3.4);require(std::isfinite(yaw)&&std::isfinite(elevation)&&std::isfinite(distance)&&distance>0,"NATIVE_PREVIEW_CAMERA");
    const double time=request.value("time",0.0);require(std::isfinite(time)&&std::abs(time)<=3.4e38,"NATIVE_PREVIEW_TIME");
    SceneView view;view.time=float(time);view.orthographic=false;view.shadow=false;view.opticsBackdrop=program&&program->uniform("u_AltangOpaque")>=0;view.eye={float(std::sin(yaw)*distance*std::cos(elevation)),float(std::sin(elevation)*distance),float(std::cos(yaw)*distance*std::cos(elevation))};view.background=linearColor(request.value("background",std::string("#26382c")));
    glm::mat4 model(1);if(request.contains("modelMatrix")&&!request.at("modelMatrix").is_null()){const auto& m=request.at("modelMatrix");require(m.is_array()&&m.size()==16,"NATIVE_PREVIEW_MATRIX");for(int i=0;i<16;i++)glm::value_ptr(model)[i]=m[i].get<float>();validatedNormalMatrix(model);}
    const auto owner=request.value("owner",0ull);const bool reused=p.preview&&p.previewOwner==owner&&p.preview->width()==width&&p.preview->height()==height;
    auto candidate=reused?nullptr:p.renderer.prepareTarget(width,height,ResourceDomain::Editor);auto* target=reused?p.preview.get():candidate.get();p.renderer.render(*target,{{mesh->get(),model,surface,program.get()}},view);
    Json reply={{"ok",true},{"backend","Native OpenGL Graph Preview"},{"width",width},{"height",height},{"programId",program?program->id():p.renderer.pbr().id()},{"vertices",(*mesh)->triangles()*3},{"polygons",(*mesh)->triangles()},{"drawCalls",1},{"targetReused",reused},{"imagesReused",imagesReused},{"opaqueCopied",p.renderer.submissionStats().opaqueCopied}};
    p.readPreview(*target,reply,output);if(candidate)p.preview=std::move(candidate);p.previewOwner=owner;
    if(!imagesReused)p.previewImageRows=rows;p.previewImages=std::move(images);return reply;
}
}

namespace altang {
Json BaselineScene::rigPreview(std::shared_ptr<const ModelAsset> model,const Json& request,std::span<std::uint8_t> output){
    auto& p=*impl_;require(model&&model->rig.has_value(),"RIG_PREVIEW_REQUIRED");
    const auto deltas=request.value("deltas",Json::object());const auto signature=sha256(canonical(deltas));
    const bool poseReused=p.rigModel==model&&p.rigPose&&signature==p.rigPoseKey;std::optional<RigPose> candidatePose;
    if(!poseReused)candidatePose=evaluateRig(*model,deltas);const auto& pose=poseReused?*p.rigPose:*candidatePose;
    auto mesh=p.rigModel==model?p.rigMesh:std::make_shared<Mesh>(*model,ResourceDomain::Editor,&pose);
    const int width=request.at("width").get<int>(),height=request.at("height").get<int>();require(width>0&&height>0&&width<=1024&&height<=1024,"RIG_PREVIEW_SIZE");
    glm::mat4 transform(1);if(request.contains("modelMatrix")){const auto& m=request.at("modelMatrix");require(m.is_array()&&m.size()==16,"RIG_PREVIEW_MATRIX");for(int i=0;i<16;i++)glm::value_ptr(transform)[i]=m[i].get<float>();validatedNormalMatrix(transform);}
    require(transform[0][3]==0&&transform[1][3]==0&&transform[2][3]==0&&transform[3][3]==1,"RIG_PREVIEW_MATRIX");
    auto center=glm::vec3(transform*glm::vec4((pose.bounds[0]+pose.bounds[1])*.5f,1));
    if(request.contains("target")){const auto& target=request.at("target");require(target.is_array()&&target.size()==3,"RIG_PREVIEW_CAMERA");for(int i=0;i<3;i++){center[i]=target[i].get<float>();require(std::isfinite(center[i])&&std::abs(center[i])<=1e8f,"RIG_PREVIEW_CAMERA");}}
    const float radius=std::max(.05f,glm::length(pose.bounds[1]-pose.bounds[0])*.5f),yaw=request.value("yaw",.65f),pitch=request.value("pitch",.35f),distance=request.value("distance",radius*3.2f);
    require(std::isfinite(yaw)&&std::isfinite(pitch)&&std::isfinite(distance)&&distance>0&&distance<=1e8f,"RIG_PREVIEW_CAMERA");
    SceneView view;view.orthographic=false;view.shadow=false;view.target=center;view.eye=center+glm::vec3(std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch))*distance;
    view.nearPlane=request.value("near",.00001f);view.farPlane=request.value("far",std::max(100.f,distance*10));view.fov=request.value("fov",45.f);view.background=linearColor(request.value("background",std::string("#c8c8c8")));
    require(std::isfinite(view.nearPlane)&&std::isfinite(view.farPlane)&&view.nearPlane>0&&view.farPlane>view.nearPlane&&std::isfinite(view.fov)&&view.fov>0&&view.fov<179,"RIG_PREVIEW_CAMERA");
    std::vector<RenderItem> items;std::vector<std::shared_ptr<Program>> programs;std::map<std::string,std::shared_ptr<Texture>> images;Json textures=Json::array();
    if(request.contains("materials")){
        const auto& rows=request.at("materials");require(rows.is_array()&&rows.size()==model->materials.size()&&rows.size()<=64,"RIG_PREVIEW_MATERIALS");
        textures=request.at("images");images=p.preparePreviewImages(textures,rows.size()*7);
        for(std::size_t i=0;i<rows.size();++i){const auto& row=rows[i];const auto master=row.at("masterId").get<std::string>();auto program=p.graphProgram(row.at("graph"),master);
            auto surface=master=="MM_StandardPBR"?pbrSurface(row.at("values"),row.at("settings"),images):readSurface(row.at("values").at("MM_Unlit_color"));
            if(master=="MM_Unlit"){require(row.at("settings").at("mode")=="Opaque","RIG_PREVIEW_UNLIT_MODE");surface.doubleSided=row.at("settings").at("doubleSided").get<bool>();}
            programs.push_back(program);items.push_back({mesh.get(),transform,std::move(surface),program.get(),static_cast<std::uint32_t>(i)});
        }
    }else{Surface surface;surface.color={.55,.72,.68,1};items.push_back({mesh.get(),transform,surface});}
    if(p.rigModel==model&&!poseReused){mesh->updatePose(pose);p.rigPoseKey=signature;p.rigPose=pose;}
    const auto owner=request.value("owner",0ull);const bool reused=p.preview&&p.previewOwner==owner&&p.preview->width()==width&&p.preview->height()==height;
    auto candidate=reused?nullptr:p.renderer.prepareTarget(width,height,ResourceDomain::Editor);auto* target=reused?p.preview.get():candidate.get();p.renderer.render(*target,items,view);
    const bool imagesReused=textures==p.previewImageRows;Json result={{"ok",true},{"backend","Native OpenGL GPU Rig"},{"width",width},{"height",height},{"bones",model->rig->bones.size()},{"poseSHA256",signature},{"poseReused",poseReused},{"targetReused",reused},{"imagesReused",imagesReused}};
    p.readPreview(*target,result,output);p.rigModel=std::move(model);p.rigMesh=std::move(mesh);p.rigPoseKey=signature;if(candidatePose)p.rigPose=std::move(candidatePose);if(candidate)p.preview=std::move(candidate);p.previewOwner=owner;
    if(!imagesReused)p.previewImageRows=std::move(textures);p.previewImages=std::move(images);return result;
}
}

namespace altang {
Json BaselineScene::board2D(Json state,const Json& request,std::span<std::uint8_t> output){
    using Clock=std::chrono::steady_clock;const auto start=Clock::now();auto& p=*impl_;
    const int width=request.at("width"),height=request.at("height");require(width>=64&&height>=64&&width<=4096&&height<=4096&&std::size_t(width)*height<=8294400,"NATIVE_2D_SIZE");
    const auto& v=request.at("viewport");const double scale=v.at("scale"),x=v.at("x"),y=v.at("y");
    auto view=game2DView(width,height,scale,x,y,linearColor(request.at("background").get<std::string>()));
    view.ambient=p.lighting.ambient;view.direction=p.lighting.direction;view.directionColor=p.lighting.directionColor;view.pointPosition=p.lighting.pointPosition;view.pointColor=p.lighting.pointColor;view.pointRange=p.lighting.pointRange;
    const BattleGraphics graphics(request.value("graphics",Json::object()),request.value("reduced",false));view.textureQuality=graphics.view.textureQuality;view.mipDistance=graphics.view.mipDistance;view.time=float(state.value("clock",0.));
    const auto& presentation=request.at("presentation");require(presentation.dump().size()<65536,"NATIVE_2D_PRESENTATION");state["nativeView"]=presentation;
    displayAim(state,presentation);
    const auto ids=request.value("surfaceIds",Json::array());require(ids.is_array()&&ids.size()<=20,"NATIVE_2D_SURFACES");std::set<std::uint64_t> surfaces;for(const auto& id:ids){require(id.is_number_unsigned()||id.is_number_integer(),"NATIVE_2D_SURFACE_ID");const auto value=id.get<std::uint64_t>();require(value>0&&surfaces.insert(value).second,"NATIVE_2D_SURFACE_ID");}
    std::vector<RenderItem> items;auto append=[&](const Impl::Bound& bound,const glm::mat4& model){for(std::size_t slot=0;slot<bound.surfaces.size();++slot){RenderItem item{bound.mesh.get(),model,bound.surfaces[slot],bound.programs[slot].get(),static_cast<std::uint32_t>(slot)};item.castShadow=false;items.push_back(std::move(item));}};
    if(request.value("fieldSurface",false)){require(bool(p.visualField),"NATIVE_2D_FIELD");append(*p.visualField,p.visualField->model);}
    p.models=Json::object();p.lodsUsed=Json::object();std::size_t rendered=0;
    for(auto& unit:state["units"]){const auto number=unit.at("id").get<std::uint64_t>();const auto id=std::to_string(number);unit["nativeSurface"]=surfaces.contains(number);if(!surfaces.contains(number))continue;
        const auto found=p.visualStones.find(id);require(found!=p.visualStones.end(),"NATIVE_2D_SURFACE_MISSING");const auto& high=found->second;
        const glm::mat4 model=(high.sceneModel?glm::translate(glm::mat4(1),gameWorld(unit.at("x"),unit.at("y")))*stoneDeformation(unit,graphics.reduced):stoneModel(unit,graphics.reduced))*high.model;
        const bool low=high.medium&&lowStone(projectedStoneDiameter(view,width,height,model),height,p.geometryLods[id],unit.at("id")==state.at("actorId"),graphics.lod);p.geometryLods[id]=low;
        append(low?*high.medium:high,model);p.models[id]=std::vector<float>(glm::value_ptr(model),glm::value_ptr(model)+16);p.lodsUsed[id]=low;++rendered;
    }require(rendered==surfaces.size(),"NATIVE_2D_SURFACE_STALE");
    std::vector<EffectSample> events;for(const auto& e:state.at("effects"))events.push_back({&e,state.at("effectAges").value(std::to_string(e.value("nativeSequence",0ull)),0.)});
    p.boardGeometry=game2DGeometry(state,events,graphics.reduced,state.at("presentation").value("active",false),std::move(p.boardGeometry),scale);
    GLint maximum=1;glGetIntegerv(GL_MAX_SAMPLES,&maximum);int samples=graphics.samples;while(samples>maximum&&samples>1)samples/=2;
    if(!p.boardTarget||p.boardTarget->width()!=width||p.boardTarget->height()!=height||p.boardTarget->samples()!=samples){p.boardTarget=p.renderer.prepareTarget(width,height,ResourceDomain::Game,samples,&p.target);}
    const auto geometry=Clock::now();const std::span<const EffectVertex> vertices(p.boardGeometry);const auto background=game2DBackgroundVertices();
    const std::array<EffectBatch,2> batches{{{vertices.first(background),false,false,false,false,true,true},{vertices.subspan(background),false,false,false,false,true,false}}};p.renderer.render(*p.boardTarget,items,view,batches,true);
    if(!p.boardText)p.boardText=std::make_unique<NativeText2D>(p.resources/"fonts/Pretendard-Regular.otf");
    auto text=p.boardText->prepare(request.at("labels"),p.boardAtlas,std::clamp(std::ceil(scale),2.0,4.0));p.renderer.composeUI(*p.boardTarget,view,text.vertices,text.key,text.height,text.pixels,text.patch.baseKey.empty()?nullptr:&text.patch);p.boardAtlas=text.key;
    const auto drawn=Clock::now();Json reply={{"ok",true},{"width",width},{"height",height},{"backend","OpenGL 2D / DirectWrite"},{"atlasPatch",!text.patch.baseKey.empty()},{"vertices",p.boardGeometry.size()},{"models",p.models},{"lods",p.lodsUsed},{"generation",state.at("generation")},{"revision",state.at("revision")},{"surfaceCount",rendered},{"samples",samples}};reply["gaugeReceipt"]={{"generation",state.at("generation")},{"revision",state.at("revision")},{"round",state.at("round")},{"cursor",state.at("cursor")},{"actor",state.at("actorId")},{"gauge",state.at("gauge")}};if(!output.empty()&&request.contains("pixelScope")){reply["pixelKey"]=request.value("pixelKey",std::string());p.pixels2D.read(*p.boardTarget,output,reply,request.at("pixelScope"),!request.value("asyncPixels",false),true);}else p.readPreview(*p.boardTarget,reply,output);
    const auto end=Clock::now();auto ms=[](auto duration){return std::chrono::duration<double,std::milli>(duration).count();};reply["timings"]={{"geometry",ms(geometry-start)},{"drawAndText",ms(drawn-geometry)},{"readback",ms(end-drawn)}};return reply;
}
}

namespace altang {
#include "EditorScene.inl"
}
