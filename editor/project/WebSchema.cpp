#include "WebSchema.h"
#include <algorithm>
#include <cmath>
#include <regex>
#include <set>
#include <map>
#include <stdexcept>
namespace altang {
namespace {
#include "WebSchemas.inc"
[[noreturn]] void fail(const std::string& path){throw std::runtime_error("WEB_SCHEMA:"+path);}
bool type(const Json& value,std::string_view name){
    if(name=="object")return value.is_object();if(name=="array")return value.is_array();if(name=="string")return value.is_string();if(name=="boolean")return value.is_boolean();if(name=="null")return value.is_null();if(name=="number")return value.is_number()&&std::isfinite(value.get<double>());if(name=="integer")return value.is_number()&&std::isfinite(value.get<double>())&&std::trunc(value.get<double>())==value.get<double>();throw std::runtime_error("WEB_SCHEMA_TYPE");
}
void validate(const Json& value,const Json& schema,const std::string& file,const std::string& path,unsigned depth=0,const Json& documents=schemas){
    if(depth>128)fail(path+":depth");if(schema.is_boolean()){if(!schema.get<bool>())fail(path);return;}
    if(schema.contains("$ref")){const auto ref=schema["$ref"].get<std::string>();const auto split=ref.find('#');const auto name=ref.substr(0,split);const auto& document=documents.at(name.empty()?file:name);const auto& target=split==std::string::npos?document:document.at(Json::json_pointer(ref.substr(split+1)));validate(value,target,name.empty()?file:name,path,depth+1,documents);return;}
    if(schema.contains("anyOf")){bool matched=false;for(const auto& branch:schema["anyOf"])try{validate(value,branch,file,path,depth+1,documents);matched=true;break;}catch(const std::exception&){}if(!matched)fail(path+":anyOf");}
    if(schema.contains("oneOf")){unsigned matched=0;std::string detail;for(const auto& branch:schema["oneOf"])try{validate(value,branch,file,path,depth+1,documents);matched++;}catch(const std::exception& error){
        const Json* shape=&branch;if(branch.contains("$ref")){const auto ref=branch["$ref"].get<std::string>();const auto split=ref.find('#');if(split==std::string::npos)shape=&documents.at(ref);}
        if(value.is_object()&&value.contains("kind")&&shape->contains("properties")&&shape->at("properties").contains("kind")&&shape->at("properties").at("kind").value("const",Json())==value.at("kind"))detail=error.what();
    }if(matched!=1){if(matched==0&&!detail.empty())throw std::runtime_error(detail);fail(path+":oneOf");}}
    if(schema.contains("type")){const auto& expected=schema["type"];bool matched=false;if(expected.is_string())matched=type(value,expected.get<std::string>());else for(const auto& name:expected)matched|=type(value,name.get<std::string>());if(!matched)fail(path+":type");}
    if(schema.contains("const")&&value!=schema["const"])fail(path+":const");if(schema.contains("enum")&&std::find(schema["enum"].begin(),schema["enum"].end(),value)==schema["enum"].end())fail(path+":enum");
    if(value.is_number()){const double n=value.get<double>();if(!std::isfinite(n)||(schema.contains("minimum")&&n<schema["minimum"].get<double>())||(schema.contains("maximum")&&n>schema["maximum"].get<double>()))fail(path+":range");}
    if(value.is_string()){const auto& text=value.get_ref<const std::string&>();std::size_t length=0;for(unsigned char c:text)length+=(c&0xc0)!=0x80;if(length<schema.value("minLength",0u)||length>schema.value("maxLength",SIZE_MAX))fail(path+":length");if(schema.contains("pattern")&&!std::regex_search(text,std::regex(schema["pattern"].get<std::string>())))fail(path+":pattern");}
    if(value.is_array()){if(value.size()<schema.value("minItems",0u)||value.size()>schema.value("maxItems",SIZE_MAX))fail(path+":items");if(schema.contains("items"))for(std::size_t i=0;i<value.size();i++)validate(value[i],schema["items"],file,path+'['+std::to_string(i)+']',depth+1,documents);}
    if(value.is_object()){
        if(value.size()>schema.value("maxProperties",SIZE_MAX))fail(path+":properties");for(const auto& key:schema.value("required",Json::array()))if(!value.contains(key.get<std::string>()))fail(path+":required:"+key.get<std::string>());
        const auto properties=schema.value("properties",Json::object());for(auto it=value.begin();it!=value.end();++it){if(properties.contains(it.key()))validate(it.value(),properties[it.key()],file,path+'.'+it.key(),depth+1,documents);else if(schema.contains("additionalProperties"))validate(it.value(),schema["additionalProperties"],file,path+'.'+it.key(),depth+1,documents);}
    }
}
}
void validateWebSchema1(const Json& project){auto original=project;original.erase("nativeSubmission");if(project.contains("nativeSubmission")&&original.contains("assets"))std::erase_if(original["assets"].get_ref<Json::array_t&>(),[](const Json& asset){return asset.value("type","")=="Model"&&asset.contains("nativeModel");});validate(original,schemas.at("Project.schema.json"),"Project.schema.json","project");}
void validateEmbeddedAsset(const Json& asset){
    const auto kind=asset.value("kind",std::string());if(kind!="Audio"&&kind!="Environment")return;
    const auto file=kind+".schema.json",path="asset["+asset.at("id").get<std::string>()+"]("+kind+")";
    validate(asset,schemas.at(file),file,path);
    const auto& metadata=asset.at("metadata");const auto bytes=unbase64(asset.at("data").get<std::string>());
    if(bytes.size()!=metadata.at("byteLength").get<std::size_t>()||sha256(bytes)!=metadata.at("sourceSHA256").get<std::string>())fail(path+":sourceHashOrLength");
    const auto starts=[&](std::string_view text){return bytes.starts_with(text);};
    if(kind=="Environment"){
        if(metadata.at("width").get<int>()!=metadata.at("height").get<int>()*2||bytes.size()<16||!starts(std::string_view("\x76\x2f\x31\x01",4)))fail(path+":EXR_PROFILE");
    }else{
        const auto mime=metadata.at("mime");
        const bool wav=bytes.size()>=12&&starts("RIFF")&&bytes.substr(8,4)=="WAVE";
        const bool mp3=bytes.size()>=10&&(starts("ID3")||(static_cast<unsigned char>(bytes[0])==255&&(static_cast<unsigned char>(bytes[1])&224)==224));
        const bool ogg=bytes.size()>=27&&starts("OggS");
        if(!(mime=="audio/wav"&&wav||mime=="audio/mpeg"&&mp3||mime=="audio/ogg"&&ogg))fail(path+":AUDIO_FORMAT");
    }
}
void validateTexturePixels(const Json& view,const Json& sampler,std::string_view pixels){
    // Native decoding has its own provenance; Web documents keep the original decoder enum.
    static const Json textureSchemas=[](){auto result=schemas;result["CanonicalImage.schema.json"]["properties"]["decoder"]["enum"].push_back("Windows-WIC");return result;}();
    validate(view,textureSchemas.at("Data.schema.json").at("$defs").at("TextureView"),"Data.schema.json","textureView",0,textureSchemas);
    validate(sampler,schemas.at("Data.schema.json").at("$defs").at("Sampler"),"Data.schema.json","sampler");
    const auto& policy=view.at("policy");const auto& metadata=view.at("canonical").at("metadata");
    if(metadata.at("role")!=policy.at("role")||metadata.at("orientationPolicy")!=policy.at("orientation")||
       metadata.at("transferFunction")!=(policy.at("role")=="Color"?"sRGB":"numeric")||
       metadata.at("rowOrder")!=(policy.at("orientation")=="stored"?"stored-top-to-bottom":"normalized-top-to-bottom"))throw std::runtime_error("IMAGE_VIEW_POLICY");
    if(policy.at("mip")=="NoMip"&&sampler.at("minFilter").get<std::string>().find("MIPMAP")!=std::string::npos)throw std::runtime_error("IMAGE_MIP_FILTER");
    if(pixels.size()!=metadata.at("width").get<std::size_t>()*metadata.at("height").get<std::size_t>()*4||
       sha256("alkkagi-editor-e0/1\ncanonical-pixels\n1\n"+canonical(metadata)+'\n'+std::string(pixels))!=view.at("canonical").at("sha256").get<std::string>())throw std::runtime_error("IMAGE_CANONICAL_HASH");
}
void validatePortabilitySchema1(const Json& package){
    validate(package,schemas.at("Portability.schema.json"),"Portability.schema.json","package");std::set<std::string> profiles;for(const auto& profile:package["targetProfiles"])if(!profiles.insert(profile.get<std::string>()).second)fail("package:duplicateProfile");
    std::map<std::string,Json> expected;for(const auto& asset:package["project"]["assets"])if(asset.at("kind")=="Image")for(const auto& view:asset.at("metadata").at("views")){const auto key=canonical(Json::array({asset["id"],asset["metadata"]["imageRevision"],view["id"]}));expected.emplace(key,view.at("canonical"));}
    for(const auto& image:package["canonicalImages"]){const auto key=canonical(Json::array({image.at("imageAssetId"),image.at("imageRevision"),image.at("viewId")}));const auto found=expected.find(key);if(found==expected.end())fail("package:imageReference");auto metadata=image;for(const char* field:{"imageAssetId","imageRevision","viewId","pixelsBase64","sha256"})metadata.erase(field);if(metadata!=found->second.at("metadata")||image["sha256"]!=found->second["sha256"])fail("package:imageMetadata");const auto pixels=unbase64(image.at("pixelsBase64").get<std::string>());if(pixels.size()!=metadata.at("width").get<std::size_t>()*metadata.at("height").get<std::size_t>()*4||sha256("alkkagi-editor-e0/1\ncanonical-pixels\n1\n"+canonical(metadata)+'\n'+pixels)!=image.at("sha256").get<std::string>())fail("package:pixelHash");expected.erase(found);}
    if(!expected.empty())fail("package:imageMissing");
}
}
