#include "ProjectStore.h"
#include "WebSchema.h"
#include <map>
#include <algorithm>
#include <set>
#include <cmath>
#include <stdexcept>

namespace altang {
namespace {
void require(bool condition, const char* code) { if (!condition) throw std::runtime_error(code); }
void canIncrement(std::uint64_t value) { require(value != UINT64_MAX, "REVISION_EXHAUSTED"); }
void sceneKeys(const Json& value,std::initializer_list<const char*> required,std::initializer_list<const char*> optional={}){
    require(value.is_object(),"SCENE_OBJECT");std::set<std::string_view> allowed;for(const auto* key:required){require(value.contains(key),"SCENE_REQUIRED_FIELD");allowed.insert(key);}for(const auto* key:optional)allowed.insert(key);for(auto it=value.begin();it!=value.end();++it)require(allowed.contains(it.key()),"SCENE_UNKNOWN_FIELD");
}
std::string sceneId(const Json& value){
    require(value.is_string(),"SCENE_ID");const auto id=value.get<std::string>();require(!id.empty()&&id.size()<=128,"SCENE_ID");for(unsigned char c:id)require((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c==':'||c=='.',"SCENE_ID");return id;
}
void sceneText(const Json& value,std::size_t limit){
    require(value.is_string(),"SCENE_TEXT");std::size_t units=0;for(unsigned char c:value.get_ref<const std::string&>())if((c&0xc0)!=0x80)units+=c>=0xf0?2:1;require(units<=limit,"SCENE_TEXT_LENGTH");
}
void sceneTransform(const Json& value){
    sceneKeys(value,{"position","rotation","scale"});for(const auto& vector:value){require(vector.is_array()&&vector.size()==3,"SCENE_VECTOR");for(const auto& n:vector)require(n.is_number()&&std::isfinite(n.get<double>())&&std::abs(n.get<double>())<=1e9,"SCENE_NUMBER");}for(const auto& n:value.at("scale"))require(std::abs(n.get<double>())>=1e-6,"SCENE_SCALE");
}
void sceneParents(const std::map<std::string,const Json*>& rows,std::size_t limit){
    for(const auto& [id,row]:rows){(void)id;std::set<std::string> seen;auto* current=row;while(current){const auto key=sceneId(current->at("id"));require(seen.size()<limit&&seen.insert(key).second,"SCENE_PARENT_CYCLE_DEPTH");const auto& parent=current->at("parentId");if(parent.is_null())break;const auto found=rows.find(sceneId(parent));require(found!=rows.end(),"SCENE_PARENT_REFERENCE");current=found->second;}}
}
void validateSceneTopology(const Json& project){
    const auto& objects=project.at("sceneObjects");require(objects.is_array()&&objects.size()<=10000,"SCENE_COUNT");std::map<std::string,const Json*> rows;
    for(const auto& object:objects){
        sceneKeys(object,{"id","name","parentId","active","visible","transform","components"});require(rows.emplace(sceneId(object.at("id")),&object).second,"SCENE_DUPLICATE_ID");sceneText(object.at("name"),1024);require(object.at("active").is_boolean()&&object.at("visible").is_boolean(),"SCENE_OBJECT_FLAGS");sceneTransform(object.at("transform"));
        const auto& components=object.at("components");require(components.is_array()&&components.size()<=64,"SCENE_COMPONENTS");std::set<std::string> ids,kinds;
        const std::set<std::string> types={"AudioEmitter","Skybox","MeshRenderer","Camera","DirectionalLight","PointLight","BoxCollider","CapsuleCollider","StaticTriangleCollider","PlayerController","Collectible","Script"};
        for(const auto& component:components){require(component.is_object()&&component.contains("id")&&component.contains("type")&&component.at("type").is_string(),"SCENE_COMPONENT");require(ids.insert(sceneId(component.at("id"))).second,"SCENE_COMPONENT_ID");const auto kind=component.at("type").get<std::string>();require(types.contains(kind)&&(kind=="Script"||kinds.insert(kind).second),"SCENE_COMPONENT_KIND");if(kind!="Script"&&component.contains("transform"))sceneTransform(component.at("transform"));}
    }
    sceneParents(rows,128);
    for(const auto& object:objects)for(const auto& component:object.at("components"))if(component.contains("targetObjectId"))require(rows.contains(sceneId(component.at("targetObjectId"))),"SCENE_TARGET_REFERENCE");
    const auto& extension=project.at("extensions").at("alkkagiEditor");const auto collections=extension.value("sceneCollections",Json::array());require(collections.is_array()&&collections.size()<=1024,"SCENE_COLLECTION_COUNT");std::map<std::string,const Json*> groups;std::size_t links=0;
    for(const auto& group:collections){sceneKeys(group,{"id","name","parentId","visible","objectIds"});require(groups.emplace(sceneId(group.at("id")),&group).second,"SCENE_COLLECTION_ID");sceneText(group.at("name"),1024);require(group.at("visible").is_boolean()&&group.at("objectIds").is_array()&&group.at("objectIds").size()<=10000,"SCENE_COLLECTION_SHAPE");std::set<std::string> ids;for(const auto& member:group.at("objectIds")){const auto id=sceneId(member);require(rows.contains(id)&&ids.insert(id).second&&++links<=32768,"SCENE_COLLECTION_MEMBER");}}
    sceneParents(groups,64);
    const auto order=extension.value("sceneTreeOrder",Json::array());require(order.is_array()&&order.size()<=11024,"SCENE_TREE_ORDER");std::set<std::string> seen;
    for(const auto& item:order){require(item.is_string(),"SCENE_TREE_ORDER");const auto key=item.get<std::string>();require(seen.insert(key).second&&key.size()>2&&((key.starts_with("o:")&&rows.contains(key.substr(2)))||(key.starts_with("c:")&&groups.contains(key.substr(2)))),"SCENE_TREE_REFERENCE");}
    const auto& settings=project.at("gameSettings");require(settings.is_object(),"SCENE_SETTINGS");if(objects.empty()&&settings.empty())return;
    sceneKeys(settings,{"runtimeKind","targetScore","winMessage","winConditionEnabled"},{"movementMode","alkkagi","codeGame"});const auto kind=settings.at("runtimeKind");require(kind=="collection"||kind=="alkkagi"||kind=="script","SCENE_RUNTIME");require(settings.at("winConditionEnabled").is_boolean(),"SCENE_SETTINGS");sceneText(settings.at("winMessage"),4096);const auto& score=settings.at("targetScore");require(score.is_number()&&std::isfinite(score.get<double>())&&std::trunc(score.get<double>())==score.get<double>()&&score.get<double>()>=1&&score.get<double>()<=9007199254740991.,"SCENE_TARGET_SCORE");if(settings.contains("movementMode")){const auto mode=settings.at("movementMode");require(mode=="legacyHorizontal"||(mode=="grounded3D"&&project.at("schemaVersion")==2),"SCENE_MOVEMENT_MODE");}
}
}
std::size_t ProjectStore::View::materializations()const{if(!state_)return 0;std::lock_guard lock(state_->mutex);return state_->fullJsonBuilds;}
bool ProjectStore::View::contains(std::string_view key)const{return state_?(key=="assets"?state_->hasAssets:state_->sections.contains(std::string(key))):borrowed_&&borrowed_->contains(key);}
bool ProjectStore::View::is_object()const{return state_||borrowed_&&borrowed_->is_object();}
const Json& ProjectStore::View::at(std::string_view key)const{
    if(!state_)return borrowed_->at(std::string(key));
    if(key=="assets")throw std::runtime_error("DOCUMENT_VIEW_USE_ASSET_ROWS");
    if(key=="nativeSubmission"&&state_->hasNativeImages){std::lock_guard lock(state_->mutex);if(!state_->nativeFull){Json n=*state_->sections.at("nativeSubmission").value;n["images"]=Json::array();for(const auto& row:state_->nativeImages)n["images"].push_back(*row.value);state_->nativeFull=std::make_shared<const Json>(std::move(n));}return *state_->nativeFull;}
    return *state_->sections.at(std::string(key)).value;
}
const Json& ProjectStore::View::nativeConfig()const{return state_?*state_->sections.at("nativeSubmission").value:borrowed_->at("nativeSubmission");}
ProjectStore::View::Rows ProjectStore::View::nativeImages()const{if(state_)return Rows(state_.get(),nullptr,true);const auto& n=borrowed_->at("nativeSubmission");return Rows(nullptr,n.contains("images")?&n.at("images"):nullptr);}
ProjectStore::View::Rows ProjectStore::View::rows(std::string_view key)const{
    if(key=="assets"&&state_)return Rows(state_.get(),nullptr);
    return Rows(nullptr,contains(key)?&at(key):nullptr);
}
std::size_t ProjectStore::View::Rows::size()const{return state_?(images_?state_->nativeImages.size():state_->assets.size()):array_?array_->size():0;}
const Json& ProjectStore::View::Rows::at(std::size_t index)const{return state_?*(images_?state_->nativeImages:state_->assets).at(index).value:array_->at(index);}
void ProjectStore::View::sections(const std::function<void(const std::string&,const Json&)>& visit)const{
    if(state_){for(const auto& [key,value]:state_->sections)visit(key,key=="nativeSubmission"?at(key):*value.value);}
    else for(auto it=borrowed_->begin();it!=borrowed_->end();++it)if(it.key()!="assets")visit(it.key(),it.value());
}
void ProjectStore::validate(const Json& project){validate(View(project),nullptr);}
void ProjectStore::validate(const View& project,const ProjectStore* previous) {
    if(project.contains("sceneObjects"))for(const auto& object:project.at("sceneObjects"))
        if(object.contains("nativeScene")&&object.at("nativeScene").contains("rigPose"))require(object.at("nativeScene").at("rigPose").is_object(),"RIG_POSE_OBJECT");
    require(project.is_object(), "PROJECT_OBJECT");
    require(project.contains("schemaVersion") && project["schemaVersion"].is_number_integer(), "PROJECT_SCHEMA");
    const auto schema = project["schemaVersion"].get<std::int64_t>();
    require(schema >= 1 && schema <= 3, "PROJECT_SCHEMA_VERSION");
    require(project.contains("projectId") && project["projectId"].is_string() && !project["projectId"].get_ref<const std::string&>().empty(), "PROJECT_ID");
    require(!project.contains("requiredExtensions")||project["requiredExtensions"].is_array(),"REQUIRED_EXTENSIONS_ARRAY");
    for (const auto& required : project.value("requiredExtensions", Json::array()))
        require(required == "alkkagiEditor" || required == "altangNative" || required == "altangNativeEnvironment" || required == "altangNativeLevel", "REQUIRED_EXTENSION_UNSUPPORTED");
    if(project.contains("nativeSubmission")){const auto& n=project.nativeConfig();if(n.contains("environment")&&n.at("environment").value("assetId",std::string{})!=""){const auto required=project.value("requiredExtensions",Json::array());require(std::find(required.begin(),required.end(),Json("altangNativeEnvironment"))!=required.end(),"ENVIRONMENT_REQUIRED_EXTENSION");}}
    if(project.contains("nativeSubmission")){const auto& n=project.nativeConfig();if(n.contains("recoveryDraft")&&n.at("recoveryDraft").contains("environment")&&n.at("recoveryDraft").at("environment")!=Json({{"assetId",""},{"rotation",0},{"exposure",0}})){const auto required=project.value("requiredExtensions",Json::array());require(std::find(required.begin(),required.end(),Json("altangNativeEnvironment"))!=required.end(),"ENVIRONMENT_DRAFT_REQUIRED_EXTENSION");}}
    if(project.contains("sceneObjects"))for(const auto& object:project.at("sceneObjects"))if(object.contains("nativeScene")&&!object.at("nativeScene").value("alkkagiRole",std::string{}).empty()){const auto required=project.value("requiredExtensions",Json::array());require(std::find(required.begin(),required.end(),Json("altangNativeLevel"))!=required.end(),"LEVEL_REQUIRED_EXTENSION");}
    for (const char* collection : {"assets", "sceneObjects", "masterMaterials", "materialInstances"}) {
        if (!project.contains(collection)) continue;
        require((std::string_view(collection)=="assets"&&project.state_?project.state_->hasAssets:project.at(collection).is_array()) && project.rows(collection).size() <= 100000, "PROJECT_COLLECTION_LIMIT");
        std::set<std::string> ids;
        for (const auto& item : project.rows(collection)) {
            require(item.is_object() && item.contains("id") && item["id"].is_string(), "PROJECT_ITEM_ID");
            const auto id = item["id"].get<std::string>();
            require(!id.empty() && id.size() <= 128 && ids.insert(id).second, "PROJECT_ID_DUPLICATE");
        }
    }
    const bool web=project.contains("extensions")&&project["extensions"].is_object()&&project["extensions"].contains("alkkagiEditor");if(web&&schema==1){Json full;project.sections([&](const auto& key,const auto& value){full[key]=value;});full["assets"]=Json::array();for(const auto& asset:project.assets())full["assets"].push_back(asset);validateWebSchema1(full);}
    if(web&&schema<=2){Json topology;project.sections([&](const auto& key,const auto& value){topology[key]=value;});validateSceneTopology(topology);}
    auto find=[&](const char* table,const std::string& id)->const Json&{if(project.contains(table))for(const auto& item:project.rows(table))if(item["id"]==id)return item;throw std::runtime_error("PROJECT_REFERENCE:"+id);};
    auto material=[&](const Json& ref)->const Json&{const auto kind=ref.at("kind").get<std::string>();require(kind=="Master"||kind=="Instance","MATERIAL_REFERENCE_KIND");return find(kind=="Master"?"masterMaterials":"materialInstances",ref.at("id").get<std::string>());};
    if(project.contains("engineSettings")&&project["engineSettings"].contains("defaultMaterialRef"))material(project["engineSettings"]["defaultMaterialRef"]);
    if(project.contains("materialInstances"))for(const auto& instance:project["materialInstances"]){std::set<std::string> chain;const Json* current=&instance;for(unsigned depth=0;;depth++){require(depth<128&&chain.insert(current->at("id").get<std::string>()).second,"MATERIAL_PARENT_CYCLE");const auto& ref=current->at("parentRef");current=&material(ref);if(ref["kind"]=="Master")break;}}
    if(web){const auto& extension=project["extensions"]["alkkagiEditor"];for(const auto& entry:extension.value("visualTemplates",Json::array())){material(entry.at("materialRef"));std::vector<std::string> meshes{entry.at("meshAssetId").get<std::string>()};for(const auto& value:entry.value("lodMeshAssets",Json::object()))meshes.push_back(value.get<std::string>());for(const auto& id:meshes){const auto& mesh=find("assets",id);require(mesh.value("kind","")=="Mesh","VISUAL_MESH_KIND");bool slot=false;for(const auto& item:mesh.at("data").at("slots"))slot|=item.at("id")==entry.at("slotId");require(slot,"VISUAL_SLOT_REFERENCE");}}for(const auto& entry:extension.value("effectMaterialBinding",Json::object()))material(entry.at("materialRef"));}
    std::map<std::string,const Json*> verifiedAssets;
    if(previous)for(const auto& asset:previous->view().assets())verifiedAssets.emplace(asset.at("id").get<std::string>(),&asset);
    const auto unchanged=[&](const Json& asset){const auto found=verifiedAssets.find(asset.at("id").get<std::string>());return found!=verifiedAssets.end()&&(found->second==&asset||*found->second==asset);};
    if(project.contains("assets"))for(const auto& asset:project.assets())if(!unchanged(asset))validateEmbeddedAsset(asset);
    if(web)for(const auto& object:project.at("sceneObjects"))for(const auto& component:object.at("components")){
        const auto kind=component.value("type",std::string());
        if(kind=="Skybox"||kind=="AudioEmitter"){const auto& asset=find("assets",component.at(kind=="Skybox"?"environmentId":"audioAssetId").get<std::string>());require(asset.value("kind","")== (kind=="Skybox"?"Environment":"Audio"),"SCENE_ASSET_KIND");}
    }
    if(project.contains("assets"))for(const auto& asset:project.assets())if(asset.value("kind","")=="Mesh"&&!unchanged(asset))require(contentHash("mesh","1",asset.at("data"))==asset.at("metadata").at("payloadSHA256").get<std::string>(),"MESH_CONTENT_HASH");
    if(project.contains("assets"))for(const auto& asset:project.assets())if(asset.value("kind","")=="Image"&&!unchanged(asset))require(sha256(unbase64(asset.at("data").get<std::string>()))==asset.at("metadata").at("sourceSHA256").get<std::string>(),"IMAGE_SOURCE_HASH");
    // Owned rows already have safe-data/depth checks and exact counts at their document position.
    if(project.state_){
        constexpr std::size_t byteLimit=64ull*1024*1024;std::size_t bytes=2,events=2,properties=0;
        auto add=[&](std::size_t count,std::size_t eventCount){require(count<=byteLimit-bytes,"PROJECT_BYTES_LIMIT");require(eventCount<=jsonEventLimit-events,"JSON_ITEMS_LIMIT");bytes+=count;events+=eventCount;};
        for(const auto& [key,row]:project.state_->sections){require(key!="__proto__"&&key!="prototype"&&key!="constructor","UNSAFE_KEY");add(Json(key).dump().size()+1+(properties++?1:0),1);add(row.canonicalBytes,row.events);if(key=="nativeSubmission"&&project.state_->hasNativeImages){add(11+(row.value->empty()?0:1),3);bool first=true;for(const auto& image:project.state_->nativeImages){add(image.canonicalBytes+(first?0:1),image.events);first=false;}}}
        if(project.state_->hasAssets){add(9+2+(properties?1:0),3);bool first=true;for(const auto& asset:project.state_->assets){add(asset.canonicalBytes+(first?0:1),asset.events);first=false;}}
        require(events<=jsonEventLimit-7,"JSON_ITEMS_LIMIT");return;
    }
    // Reuse exact canonical byte counts only for assets owned by the validated base snapshot.
    std::map<std::string,const HistoryAsset*> assetBytes;
    if(previous&&previous->state_)for(const auto& asset:previous->state_->assets)assetBytes.emplace(asset.value->at("id").get<std::string>(),&asset);
    Json bounded=Json::object();std::size_t sharedBytes=0,sharedEvents=0,placeholderCredits=0;
    project.sections([&](const std::string& key,const Json& value){
        const HistoryAsset* cached=nullptr;if(previous&&previous->state_){const auto found=previous->state_->sections.find(key);if(found!=previous->state_->sections.end()&&(found->second.value.get()==&value||*found->second.value==value))cached=&found->second;}
        if(cached){sharedBytes+=cached->canonicalBytes;sharedEvents+=cached->events;placeholderCredits+=4;bounded[key]=nullptr;}else bounded[key]=value;
    });
    if(project.contains("assets")){
        bounded["assets"]=Json::array();
        for(const auto& asset:project.assets()){
            const auto found=assetBytes.find(asset.at("id").get<std::string>());
            if(found!=assetBytes.end()&&unchanged(asset)){
                sharedBytes+=found->second->canonicalBytes;sharedEvents+=found->second->events;placeholderCredits+=4;bounded["assets"].push_back(nullptr);
            }else bounded["assets"].push_back(asset);
        }
    }
    // Exact unchanged subtrees retain their validated depth and event count at the same document position.
    std::string encoded;const auto events=appendCanonical(encoded,bounded,1),credits=placeholderCredits/4;
    require(events>=credits&&sharedEvents<=jsonEventLimit-7&&events-credits<=jsonEventLimit-7-sharedEvents,"JSON_ITEMS_LIMIT");
    const auto encodedBytes=encoded.size();require(encodedBytes>=placeholderCredits,"PROJECT_BYTES_ACCOUNTING");const auto bytes=encodedBytes-placeholderCredits;require(sharedBytes<=64ull*1024*1024&&bytes<=64ull*1024*1024-sharedBytes,"PROJECT_BYTES_LIMIT");
}
void ProjectStore::setNativeImages(HistoryState& state,const Json& images,const History& previous){
    require(images.is_array()&&images.size()<=128,"MATERIAL_IMAGE_LIMIT");state.hasNativeImages=true;state.nativeImages.clear();state.nativeFull.reset();
    std::map<std::string,const HistoryAsset*> old;std::set<std::string> ids;
    if(previous)for(const auto& row:previous->nativeImages)old.emplace(row.value->at("id").get<std::string>(),&row);
    for(const auto& image:images){const auto id=image.at("id").get<std::string>();require(ids.insert(id).second,"MATERIAL_IMAGE_ID");const auto found=old.find(id);
        if(found!=old.end()&&*found->second->value==image){state.nativeImages.push_back(*found->second);continue;}
        std::string encoded;const auto events=appendCanonical(encoded,image,4);state.nativeImages.push_back({std::make_shared<const Json>(image),image.dump().size(),encoded.size(),events});
    }
}
ProjectStore::History ProjectStore::remember(Snapshot project,const History& previous){
    auto state=std::make_shared<HistoryState>();state->snapshot=project;state->bytes=2;state->hasAssets=project->contains("assets");
    for(auto it=project->begin();it!=project->end();++it)if(it.key()!="assets"){
        Json config;const Json* value=&it.value();if(it.key()=="nativeSubmission"&&value->is_object()&&value->contains("images")){setNativeImages(*state,value->at("images"),previous);config=Json::object();for(auto item=value->begin();item!=value->end();++item)if(item.key()!="images")config[item.key()]=item.value();value=&config;}
        if(previous){const auto found=previous->sections.find(it.key());if(found!=previous->sections.end()&&*found->second.value==*value){state->sections.emplace(it.key(),found->second);continue;}}
        std::string encoded;const auto events=appendCanonical(encoded,*value,2);state->sections.emplace(it.key(),HistoryAsset{std::make_shared<const Json>(*value),Json(it.key()).dump().size()+value->dump().size()+2,encoded.size(),events});
    }
    std::map<std::string,const HistoryAsset*> old;if(previous)for(const auto& asset:previous->assets)old.emplace(asset.value->at("id").get<std::string>(),&asset);
    if(state->hasAssets)for(const auto& asset:project->at("assets")){const auto found=old.find(asset.at("id").get<std::string>());if(found!=old.end()&&*found->second->value==asset)state->assets.push_back(*found->second);else{std::string encoded;const auto events=appendCanonical(encoded,asset,3);state->assets.push_back({std::make_shared<const Json>(asset),asset.dump().size(),encoded.size(),events});}}
    return state;
}
ProjectStore::Snapshot ProjectStore::restore(const History& state){
    std::lock_guard lock(state->mutex);if(auto snapshot=state->snapshot.lock())return snapshot;
    Json project=Json::object();for(const auto& [key,value]:state->sections)project[key]=*value.value;if(state->hasAssets){project["assets"]=Json::array();for(const auto& asset:state->assets)project["assets"].push_back(*asset.value);}
    if(state->hasNativeImages){project["nativeSubmission"]["images"]=Json::array();for(const auto& image:state->nativeImages)project["nativeSubmission"]["images"].push_back(*image.value);}
    auto snapshot=std::make_shared<const Json>(std::move(project));state->snapshot=snapshot;++state->fullJsonBuilds;return snapshot;
}
std::size_t ProjectStore::historyBytes(const std::vector<History>& states){
    std::set<const Json*> assets;std::size_t bytes=0;
    for(const auto& state:states){bytes+=state->bytes;for(const auto& [key,value]:state->sections){(void)key;if(assets.insert(value.value.get()).second)bytes+=value.bytes;}for(const auto& rows:{&state->assets,&state->nativeImages})for(const auto& asset:*rows)if(assets.insert(asset.value.get()).second)bytes+=asset.bytes;}
    return bytes;
}
ProjectStore::ProjectStore(Json project) {
    validate(project);project_=std::make_shared<const Json>(std::move(project));state_=remember(project_);validateSave();savedState_=state_;
    undo_.reserve(64);redo_.reserve(64);
}
ProjectStore::Candidate ProjectStore::prepare(const std::function<void(Json&)>& edit) const {
    auto project=*snapshot();edit(project);return prepareReplacement(std::move(project));
}
ProjectStore::Candidate ProjectStore::prepareReplacement(Json project) const {
    validate(project,this);
    Candidate candidate;candidate.generation=generation_;candidate.revision=revision_;candidate.project=std::make_shared<const Json>(std::move(project));
    candidate.history=remember(candidate.project,state_);
    validateSave(candidate.history,envelopeBytes_,envelopeEvents_);
    require(historyBytes({state_,candidate.history})<=64ull*1024*1024,"UNDO_BYTES_LIMIT");return candidate;
}
ProjectStore::Candidate ProjectStore::prepareSections(std::initializer_list<const char*> keys,const std::function<void(Json&)>& edit,std::vector<Json> upserts,bool shareNativeImages,std::vector<Json> images)const{
    std::set<std::string> allowed;Json selected=Json::object();
    for(const auto* key:keys){require(std::string_view(key)!="assets"&&allowed.insert(key).second,"DOCUMENT_EDIT_SECTION");if(view().contains(key))selected[key]=shareNativeImages&&std::string_view(key)=="nativeSubmission"?view().nativeConfig():view().at(key);}
    edit(selected);require(selected.is_object(),"DOCUMENT_EDIT_SECTION");for(auto it=selected.begin();it!=selected.end();++it)require(allowed.contains(it.key()),"DOCUMENT_EDIT_SECTION");
    auto next=std::make_shared<HistoryState>(*state_);next->snapshot.reset();next->nativeFull.reset();
    for(const auto& key:allowed){if(!selected.contains(key)){next->sections.erase(key);if(key=="nativeSubmission"){next->hasNativeImages=false;next->nativeImages.clear();}continue;}auto& value=selected.at(key);if(key=="nativeSubmission"){if(!shareNativeImages){next->hasNativeImages=false;next->nativeImages.clear();if(value.is_object()&&value.contains("images")){setNativeImages(*next,value.at("images"),state_);value.erase("images");}}else require(!value.contains("images"),"DOCUMENT_IMAGE_EDIT_USE_UPSERT");}const auto old=next->sections.find(key);if(old!=next->sections.end()&&*old->second.value==value)continue;
        const auto bytes=Json(key).dump().size()+value.dump().size()+2;std::string encoded;const auto events=appendCanonical(encoded,value,2),canonicalBytes=encoded.size();next->sections[key]={std::make_shared<const Json>(std::move(value)),bytes,canonicalBytes,events};}
    std::set<std::string> changed;
    for(auto& asset:upserts){require(asset.is_object()&&asset.contains("id")&&asset.at("id").is_string(),"PROJECT_ITEM_ID");const auto id=asset.at("id").get<std::string>();require(changed.insert(id).second,"PROJECT_ID_DUPLICATE");
        auto found=std::find_if(next->assets.begin(),next->assets.end(),[&](const auto& row){return row.value->at("id")==id;});if(found!=next->assets.end()&&*found->value==asset)continue;
        const auto bytes=asset.dump().size();std::string encoded;const auto events=appendCanonical(encoded,asset,3),canonicalBytes=encoded.size();HistoryAsset row{std::make_shared<const Json>(std::move(asset)),bytes,canonicalBytes,events};
        if(found==next->assets.end())next->assets.push_back(std::move(row));else *found=std::move(row);next->hasAssets=true;}
    if(!images.empty()){require(next->sections.contains("nativeSubmission"),"NATIVE_SUBMISSION_EXTENSION_REQUIRED");next->hasNativeImages=true;std::set<std::string> ids;for(auto& image:images){const auto id=image.at("id").get<std::string>();require(ids.insert(id).second,"MATERIAL_IMAGE_ID");auto found=std::find_if(next->nativeImages.begin(),next->nativeImages.end(),[&](const auto& row){return row.value->at("id")==id;});if(found!=next->nativeImages.end()&&*found->value==image)continue;std::string encoded;const auto events=appendCanonical(encoded,image,4);HistoryAsset row{std::make_shared<const Json>(std::move(image)),encoded.size(),encoded.size(),events};if(found==next->nativeImages.end())next->nativeImages.push_back(std::move(row));else *found=std::move(row);}require(next->nativeImages.size()<=128,"MATERIAL_IMAGE_LIMIT");}
    validate(View(next),this);validateSave(next,envelopeBytes_,envelopeEvents_);require(historyBytes({state_,next})<=64ull*1024*1024,"UNDO_BYTES_LIMIT");
    Candidate candidate;candidate.generation=generation_;candidate.revision=revision_;candidate.history=std::move(next);return candidate;
}
bool ProjectStore::commit(Candidate candidate) {
    if((!candidate.project&&!candidate.history)||candidate.generation!=generation_||candidate.revision!=revision_)return false;
    canIncrement(revision_);
    if(!candidate.history||(candidate.project&&candidate.history->snapshot.lock()!=candidate.project)){validate(*candidate.project,this);candidate.history=remember(candidate.project,state_);
    validateSave(candidate.history,envelopeBytes_,envelopeEvents_);}
    const auto next=candidate.history;validateSave(next,envelopeBytes_,envelopeEvents_);
    require(historyBytes({state_,next})<=64ull*1024*1024,"UNDO_BYTES_LIMIT");
    auto history=undo_;history.push_back(state_);std::size_t first=0;
    while(first<history.size()){
        std::vector<History> retained(history.begin()+first,history.end());retained.push_back(next);
        if(history.size()-first<=64&&historyBytes(retained)<=64ull*1024*1024)break;
        ++first;
    }
    history.erase(history.begin(),history.begin()+first);undo_.swap(history);state_=next;project_.swap(candidate.project);redo_.clear();++revision_;return true;
}
ProjectStore::Snapshot ProjectStore::undoSnapshot()const{return undo_.empty()?Snapshot{}:restore(undo_.back());}
ProjectStore::Snapshot ProjectStore::redoSnapshot()const{return redo_.empty()?Snapshot{}:restore(redo_.back());}
bool ProjectStore::undo(){
    if(undo_.empty())return false;canIncrement(revision_);
    redo_.push_back(state_);state_=undo_.back();undo_.pop_back();project_.reset();++revision_;return true;
}
bool ProjectStore::redo(){
    if(redo_.empty())return false;canIncrement(revision_);
    undo_.push_back(state_);state_=redo_.back();redo_.pop_back();project_.reset();++revision_;return true;
}
ProjectStore::Decoded ProjectStore::decode(std::string_view bytes) {
    require(bytes.size()<=512ull*1024*1024/6,"PACKAGE_WORKSPACE_512_MIB");
    auto data = parseJson(bytes);
    if (data.contains("containerVersion")) {
        require(data.value("format", "") == "altang-native-project" && data["containerVersion"] == 1, "CONTAINER_VERSION");
        require(data.contains("project"), "CONTAINER_PROJECT");
        for(auto it=data.begin();it!=data.end();++it)require(it.key()=="format"||it.key()=="containerVersion"||it.key()=="project"||it.key()=="sourceEnvelope","CONTAINER_FIELD_UNSUPPORTED");
        return {data["project"],data.value("sourceEnvelope",Json(nullptr))};
    }
    if (data.contains("packageVersion")) {
        if(data["packageVersion"]==1)validatePortabilitySchema1(data);
        require(data.contains("project") && data["packageVersion"] == data["project"].value("schemaVersion", 0), "PORTABILITY_VERSION");
        require(data.contains("validationEvidence"), "PORTABILITY_EVIDENCE");
        require(data["validationEvidence"].value("projectSHA256", "") == contentHash("project", "1", data["project"]), "PORTABILITY_PROJECT_HASH");
        auto project=data["project"];data.erase("project");return {std::move(project),std::move(data)};
    }
    if (data.value("format", "") == "alkkagi-editor-html") {
        require(data.contains("project") && data.value("version", 0) == data["project"].value("schemaVersion", -1), "WEB_ENVELOPE_VERSION");
        auto project=data["project"];data.erase("project");return {std::move(project),std::move(data)};
    }
    return {std::move(data),nullptr};
}
void ProjectStore::load(std::string_view bytes) {
    auto candidate = decode(bytes);
    validate(candidate.project);
    auto project = std::make_shared<const Json>(std::move(candidate.project));
    auto state=remember(project);std::string encodedEnvelope;const auto envelopeEvents=candidate.envelope.is_null()?0:appendCanonical(encodedEnvelope,candidate.envelope,1);
    validateSave(state,encodedEnvelope.size(),envelopeEvents);canIncrement(generation_);
    state_=std::move(state);project_.swap(project);sourceEnvelope_.swap(candidate.envelope);envelopeBytes_=encodedEnvelope.size();envelopeEvents_=envelopeEvents;savedState_=state_; undo_.clear(); redo_.clear(); ++generation_; revision_ = 0;
}
void ProjectStore::setSourceEnvelope(Json envelope){
    std::string encoded;const auto events=envelope.is_null()?0:appendCanonical(encoded,envelope,1);validateSave(state_,encoded.size(),events);sourceEnvelope_.swap(envelope);envelopeBytes_=encoded.size();envelopeEvents_=events;
}
void ProjectStore::setRecoveryDrafts(Json drafts){
    auto envelope=sourceEnvelope_;
    if(envelope.is_object()&&envelope.value("format",Json(nullptr))=="altang-web-recovery"){
        require(envelope.at("version")==1&&envelope.contains("sourceEnvelope")&&envelope.contains("drafts"),"UI_RECOVERY_VERSION");envelope=envelope.at("sourceEnvelope");
    }
    if(!drafts.is_null()){require(drafts.is_object()&&drafts.at("version")==1,"UI_RECOVERY_VERSION");envelope=Json{{"format","altang-web-recovery"},{"version",1},{"sourceEnvelope",std::move(envelope)},{"drafts",std::move(drafts)}};}
    setSourceEnvelope(std::move(envelope));
}
Json ProjectStore::recoveryDrafts()const{
    if(!sourceEnvelope_.is_object()||sourceEnvelope_.value("format",Json(nullptr))!="altang-web-recovery")return nullptr;
    require(sourceEnvelope_.at("version")==1&&sourceEnvelope_.contains("sourceEnvelope")&&sourceEnvelope_.contains("drafts"),"UI_RECOVERY_VERSION");return sourceEnvelope_.at("drafts");
}
void ProjectStore::validateSave(std::stop_token cancellation)const{validateSave(state_,envelopeBytes_,envelopeEvents_,cancellation);}
void ProjectStore::validateSave(const History& state,std::size_t envelopeBytes,std::size_t envelopeEvents,std::stop_token cancellation){
    require(!cancellation.stop_requested(),"JSON_CANCELLED");
    std::size_t events=9,bytes=std::string_view("{\"containerVersion\":1,\"format\":\"altang-native-project\",\"project\":{}").size()+1;bool first=true;
    for(const auto& [key,row]:state->sections){require(!cancellation.stop_requested(),"JSON_CANCELLED");bytes+=Json(key).dump().size()+1+(first?0:1)+row.canonicalBytes;events+=1+row.events;first=false;
        if(key=="nativeSubmission"&&state->hasNativeImages){bytes+=11+(row.value->empty()?0:1);events+=3;bool firstImage=true;for(const auto& image:state->nativeImages){bytes+=image.canonicalBytes+(firstImage?0:1);events+=image.events;firstImage=false;}}}
    if(state->hasAssets){bytes+=11+(first?0:1);events+=3;bool firstAsset=true;for(const auto& row:state->assets){bytes+=row.canonicalBytes+(firstAsset?0:1);events+=row.events;firstAsset=false;}}
    if(envelopeEvents){events+=1+envelopeEvents;bytes+=18+envelopeBytes;}
    require(events<=jsonEventLimit,"JSON_ITEMS_LIMIT");require(bytes<=packageLimit&&bytes<=512ull*1024*1024/6,"PACKAGE_BYTES_OR_WORKSPACE_LIMIT");
}
ProjectStore::SaveCapture ProjectStore::captureSave(bool retainSnapshot,std::stop_token cancellation)const {
    validateSave(cancellation);
    const auto project=retainSnapshot?snapshot():Snapshot{};
    std::string bytes="{\"containerVersion\":1,\"format\":\"altang-native-project\",\"project\":";
    std::size_t events=7;
    if(project)events+=appendCanonical(bytes,*project,1,cancellation);
    else{
        std::vector<std::string> keys;for(const auto& [key,value]:state_->sections){(void)value;keys.push_back(key);}if(state_->hasAssets)keys.push_back("assets");
        bytes+='{';events+=2;bool first=true;
        for(const auto& key:canonicalKeys(std::move(keys))){
            if(!first)bytes+=',';first=false;bytes+=canonical(Json(key));bytes+=':';++events;
            if(key=="assets"){bytes+='[';events+=2;bool firstAsset=true;for(const auto& asset:state_->assets){if(!firstAsset)bytes+=',';firstAsset=false;events+=appendCanonical(bytes,*asset.value,3,cancellation);}bytes+=']';}
            else if(key=="nativeSubmission"&&state_->hasNativeImages){const auto& n=*state_->sections.at(key).value;std::vector<std::string> fields;for(auto it=n.begin();it!=n.end();++it)fields.push_back(it.key());fields.push_back("images");bytes+='{';events+=2;bool firstField=true;for(const auto& field:canonicalKeys(std::move(fields))){if(!firstField)bytes+=',';firstField=false;bytes+=canonical(Json(field));bytes+=':';++events;if(field=="images"){bytes+='[';events+=2;bool firstImage=true;for(const auto& image:state_->nativeImages){if(!firstImage)bytes+=',';firstImage=false;events+=appendCanonical(bytes,*image.value,4,cancellation);}bytes+=']';}else events+=appendCanonical(bytes,n.at(field),3,cancellation);}bytes+='}';}
            else events+=appendCanonical(bytes,*state_->sections.at(key).value,2,cancellation);
            require(events<=jsonEventLimit,"JSON_ITEMS_LIMIT");
        }bytes+='}';
    }
    if(!sourceEnvelope_.is_null()){bytes+=",\"sourceEnvelope\":";events+=1+appendCanonical(bytes,sourceEnvelope_,1,cancellation);}
    bytes+='}';require(events<=jsonEventLimit,"JSON_ITEMS_LIMIT");require(bytes.size()<=packageLimit&&bytes.size()<=512ull*1024*1024/6,"PACKAGE_BYTES_OR_WORKSPACE_LIMIT");
    auto hash=sha256(bytes);SaveCapture capture;capture.generation=generation_;capture.project=project;capture.bytes=std::move(bytes);capture.hash=std::move(hash);capture.state=state_;return capture;
}
bool ProjectStore::completeSave(const SaveCapture& capture){
    if(capture.generation!=generation_||(!capture.project&&!capture.state))return false;require(bool(capture.state),"SAVE_CAPTURE_STATE");savedState_=capture.state;return true;
}
std::string ProjectStore::save(const std::filesystem::path& path, const std::optional<std::string>& expectedHash) {
    const auto capture=captureSave();atomicSave(path,capture.bytes,expectedHash);completeSave(capture);return capture.hash;
}
}
