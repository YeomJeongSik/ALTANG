#include "SurfaceMaterial.h"
#include <cmath>
#include <stdexcept>
namespace altang {
Surface readSurface(const Json& color){
    if(!color.is_array()||color.size()!=4)throw std::runtime_error("NATIVE_UNLIT_COLOR");Surface surface;surface.pbr=false;
    for(int i=0;i<4;i++){surface.color[i]=color[i].get<float>();if(!std::isfinite(surface.color[i]))throw std::runtime_error("NATIVE_UNLIT_COLOR");}return surface;
}
Surface pbrSurface(const Json& values,const Json& settings,const std::map<std::string,std::shared_ptr<Texture>>& images){
    auto parameter=[&](const char* name)->const Json&{return values.at("MM_StandardPBR_"+std::string(name));};

    auto number=[&](const char* name){const auto scalar=parameter(name).get<float>();if(!std::isfinite(scalar))throw std::runtime_error("NATIVE_PBR_VALUE");return scalar;};
    auto vector2=[&](const char* name){const auto& vector=parameter(name);if(!vector.is_array()||vector.size()!=2)throw std::runtime_error("NATIVE_PBR_VALUE");glm::vec2 result(vector[0].get<float>(),vector[1].get<float>());if(!std::isfinite(result.x)||!std::isfinite(result.y))throw std::runtime_error("NATIVE_PBR_VALUE");return result;};
    Surface surface=readSurface(parameter("color"));surface.pbr=true;surface.emission=glm::vec3(readSurface(parameter("emissive")).color);surface.metallic=number("metallic");surface.roughness=number("roughness");surface.ao=number("ao");surface.normalStrength=number("normal_strength");surface.heightScale=number("height_scale");surface.heightBias=number("height_bias");surface.tiling=vector2("tiling");surface.offset=vector2("offset");
    const std::array names{"base_map","metallic_map","roughness_map","ao_map","emissive_map","normal_map","height_map"};
    for(std::size_t i=0;i<names.size();i++)if(!parameter(names[i]).is_null()){
        if(!parameter(names[i]).is_string())throw std::runtime_error("NATIVE_IMAGE_REFERENCE");const auto found=images.find(parameter(names[i]).get<std::string>());
        if(found==images.end())throw std::runtime_error("NATIVE_IMAGE_EXPIRED");
        if(found->second->role()!=(i==0||i==4?"Color":i==5?"Normal":"Data"))throw std::runtime_error("NATIVE_IMAGE_ROLE");surface.images[i]=found->second;
    }
    if(!parameter("green_flip").is_boolean())throw std::runtime_error("NATIVE_PBR_VALUE");surface.flipGreen=parameter("green_flip").get<bool>();const auto mode=settings.at("mode").get<std::string>();if(mode!="Opaque"&&mode!="Mask"&&mode!="Blend")throw std::runtime_error("NATIVE_PBR_MODE");surface.alpha=mode=="Blend"?AlphaMode::Blend:mode=="Mask"?AlphaMode::Mask:AlphaMode::Opaque;surface.cutoff=settings.at("alphaCutoff").get<float>();if(!std::isfinite(surface.cutoff)||surface.cutoff<0||surface.cutoff>1||!settings.at("doubleSided").is_boolean())throw std::runtime_error("NATIVE_PBR_VALUE");surface.doubleSided=settings.at("doubleSided").get<bool>();return surface;
}
}
