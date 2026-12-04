#include "SurfaceMaterial.h"
#include <cmath>
#include <algorithm>
#include <stdexcept>
#include <limits>
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
namespace altang {
std::string texturePixels(const Json& row){
    if(!row.contains("sourcePNG"))return unbase64(row.at("pixelsBase64").get_ref<const std::string&>());
    const auto source=unbase64(row.at("sourcePNG").get_ref<const std::string&>());
    if(source.size()<33||source.size()>32ull*1024*1024||sha256(source)!=row.at("sourceSHA256").get<std::string>())throw std::runtime_error("IMAGE_SOURCE_HASH");
    using Microsoft::WRL::ComPtr;
    auto check=[](HRESULT hr){if(FAILED(hr))throw std::runtime_error("IMAGE_PNG_DECODE");};
    ComPtr<IWICImagingFactory> factory;check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)));
    ComPtr<IWICStream> stream;check(factory->CreateStream(&stream));check(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<char*>(source.data())),static_cast<DWORD>(source.size())));
    ComPtr<IWICBitmapDecoder> decoder;check(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder));
    GUID format{};check(decoder->GetContainerFormat(&format));if(format!=GUID_ContainerFormatPng)throw std::runtime_error("IMAGE_PNG_FORMAT");
    ComPtr<IWICBitmapFrameDecode> frame;check(decoder->GetFrame(0,&frame));UINT width{},height{};check(frame->GetSize(&width,&height));
    const auto& metadata=row.at("view").at("canonical").at("metadata");
    if(!width||!height||width>4096||height>4096||width!=metadata.at("width").get<UINT>()||height!=metadata.at("height").get<UINT>()||row.at("view").at("policy").at("orientation")!="stored")throw std::runtime_error("IMAGE_PNG_SIZE");
    ComPtr<IWICFormatConverter> converter;check(factory->CreateFormatConverter(&converter));check(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
    std::string pixels(std::size_t(width)*height*4,'\0');check(converter->CopyPixels(nullptr,width*4,static_cast<UINT>(pixels.size()),reinterpret_cast<BYTE*>(pixels.data())));
    // Texture construction verifies these exact bytes against the reference canonical hash.
    return pixels;
}
namespace {
GLenum parameterType(const std::string& type){
    static const std::map<std::string,GLenum> types={{"Scalar",GL_FLOAT},{"Integer",GL_INT},{"Boolean",GL_BOOL},{"Vector2",GL_FLOAT_VEC2},{"Vector3",GL_FLOAT_VEC3},{"Vector4",GL_FLOAT_VEC4},{"Color",GL_FLOAT_VEC4},{"Matrix",GL_FLOAT_MAT4},{"Texture2D",GL_SAMPLER_2D},{"Normal",GL_SAMPLER_2D}};
    const auto found=types.find(type);if(found==types.end())throw std::runtime_error("SURFACE_PARAMETER_TYPE");return found->second;
}
}
Json surfaceParameterABI(const Json& parameters){
    if(!parameters.is_array()||parameters.size()>256)throw std::runtime_error("SURFACE_PARAMETERS");Json types=Json::object();
    for(const auto& row:parameters){const auto name=row.at("name").get<std::string>();if(name!=parameterUniform(row.at("id").get<std::string>())||types.contains(name))throw std::runtime_error("SURFACE_PARAMETER_NAME");types[name]=parameterType(row.at("type"));}return types;
}
Surface customSurface(const Json& parameters,const Json& settings,const std::map<std::string,std::shared_ptr<Texture>>& images){
    (void)surfaceParameterABI(parameters);Surface surface;surface.pbr=false;surface.generic=true;
    const auto mode=settings.at("mode").get<std::string>();if(mode!="Opaque"&&mode!="Mask"&&mode!="Blend")throw std::runtime_error("SURFACE_ALPHA_MODE");surface.alpha=mode=="Blend"?AlphaMode::Blend:mode=="Mask"?AlphaMode::Mask:AlphaMode::Opaque;surface.cutoff=settings.at("alphaCutoff");surface.doubleSided=settings.at("doubleSided");if(!std::isfinite(surface.cutoff)||surface.cutoff<0||surface.cutoff>1)throw std::runtime_error("SURFACE_ALPHA_CUTOFF");
    std::size_t textures=0;float refractionIndex=1;
    for(const auto& row:parameters){SurfaceParameter parameter;parameter.name=row.at("name");const auto type=row.at("type").get<std::string>();parameter.type=parameterType(type);parameter.normal=type=="Normal";const auto& value=row.at("value");
        if(parameter.type==GL_SAMPLER_2D){if(++textures>15)throw std::runtime_error("SURFACE_TEXTURE_LIMIT");if(!value.is_null()){const auto found=images.find(value.get<std::string>());if(found==images.end())throw std::runtime_error("SURFACE_IMAGE_REFERENCE");if(parameter.normal&&found->second->role()!="Normal")throw std::runtime_error("SURFACE_IMAGE_ROLE");parameter.image=found->second;}}
        else{const auto add=[&](const Json& v){if(!v.is_number())throw std::runtime_error("SURFACE_PARAMETER_VALUE");const double n=v.get<double>();if(!std::isfinite(n)||std::abs(n)>std::numeric_limits<float>::max())throw std::runtime_error("SURFACE_PARAMETER_VALUE");parameter.value.push_back(float(n));};
            const std::size_t count=parameter.type==GL_FLOAT_VEC2?2:parameter.type==GL_FLOAT_VEC3?3:parameter.type==GL_FLOAT_VEC4?4:parameter.type==GL_FLOAT_MAT4?16:1;
            if(parameter.type==GL_BOOL){if(!value.is_boolean())throw std::runtime_error("SURFACE_PARAMETER_VALUE");parameter.integer=value.get<bool>()?1:0;}
            else if(parameter.type==GL_INT){if(!value.is_number_integer()||value.get<double>()<std::numeric_limits<GLint>::min()||value.get<double>()>std::numeric_limits<GLint>::max())throw std::runtime_error("SURFACE_PARAMETER_VALUE");parameter.integer=value.get<GLint>();}
            else if(count==1)add(value);else{if(!value.is_array()||value.size()!=count)throw std::runtime_error("SURFACE_PARAMETER_VALUE");for(const auto& v:value)add(v);}
        }
        if(parameter.type==GL_FLOAT&&(row.value("optical",std::string())=="refraction_pixels"||row.at("id")=="MM_ClearPBR_refraction_pixels"))surface.refractionPixels=std::clamp(parameter.value.front(),0.f,128.f);
        if(parameter.type==GL_FLOAT&&(row.value("optical",std::string())=="ior"||row.at("id")=="MM_ClearPBR_ior"))refractionIndex=parameter.value.front();
        surface.parameters.push_back(std::move(parameter));
    }
    if(refractionIndex<=1)surface.refractionPixels=0;
    return surface;
}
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
