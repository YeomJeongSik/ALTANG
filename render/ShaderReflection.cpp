#include "ShaderReflection.h"
#include "GraphCompiler.h"
#include <map>
#include <stdexcept>

namespace altang {
Json programReflection(GLuint program){
    Json reflection={{"attributes",Json::array()},{"uniforms",Json::array()},{"builtins",Json::array()},{"outputs",Json::array()},{"queryAPI","OpenGL3.3 glGetActiveAttrib/glGetActiveUniform/glGetFragDataLocation"}};
    for(bool attributes:{true,false}){GLint count=0,length=0;glGetProgramiv(program,attributes?GL_ACTIVE_ATTRIBUTES:GL_ACTIVE_UNIFORMS,&count);glGetProgramiv(program,attributes?GL_ACTIVE_ATTRIBUTE_MAX_LENGTH:GL_ACTIVE_UNIFORM_MAX_LENGTH,&length);if(length<0||length>1048576)throw std::runtime_error("REFLECTION_NAME_LIMIT");std::string name(std::max(length,1),0);
        for(GLint i=0;i<count;i++){GLsizei written=0;GLint arrayLength=0;GLenum type=0;if(attributes)glGetActiveAttrib(program,i,length,&written,&arrayLength,&type,name.data());else glGetActiveUniform(program,i,length,&written,&arrayLength,&type,name.data());std::string value(name.data(),written);const auto location=attributes?glGetAttribLocation(program,value.c_str()):glGetUniformLocation(program,value.c_str());const char* group=attributes?(location<0&&value.starts_with("gl_")?"builtins":"attributes"):"uniforms";reflection[group].push_back({{"name",value},{"location",location},{"type",type},{"arrayLength",arrayLength}});}}
    for(const auto* name:{"o_Color","outColor"}){const auto location=glGetFragDataLocation(program,name);if(location>=0)reflection["outputs"].push_back({{"name",name},{"location",location}});}return reflection;
}
void validateShaderLayout(const Json& reflection,std::string_view layout){
    using Input=std::pair<GLint,GLenum>;std::map<std::string,Input> attributes;std::string required;
    if(layout=="Surface"||layout=="DepthSurface"){attributes={{"a_Position",{0,GL_FLOAT_VEC3}},{"a_Normal",{1,GL_FLOAT_VEC3}},{"a_UV0",{2,GL_FLOAT_VEC2}},{"a_Tangent",{3,GL_FLOAT_VEC4}}};required="a_Position";}
    else if(layout=="Legacy"||layout=="DepthLegacy"){attributes={{"aPosition",{0,GL_FLOAT_VEC3}},{"aNormal",{1,GL_FLOAT_VEC3}},{"aUV",{2,GL_FLOAT_VEC2}},{"aTangent",{3,GL_FLOAT_VEC4}}};required="aPosition";if(layout=="DepthLegacy")attributes.emplace("aInstanceModel",Input{4,GL_FLOAT_MAT4});}
    else if(layout=="Effect"){attributes={{"aPosition",{0,GL_FLOAT_VEC3}},{"aColor",{1,GL_FLOAT_VEC4}},{"aUV",{2,GL_FLOAT_VEC2}}};required="aPosition";}
    else if(layout!="Fullscreen")throw std::runtime_error("SHADER_LAYOUT_UNKNOWN");
    for(const auto& builtin:reflection["builtins"])if(layout!="Fullscreen"||builtin["name"]!="gl_VertexID"||builtin["location"]!=-1||builtin["type"]!=GL_INT||builtin["arrayLength"]!=1)throw std::runtime_error("SHADER_BUILTIN_ABI");
    bool found=required.empty();for(const auto& a:reflection["attributes"]){const auto name=a.at("name").get<std::string>();const auto expected=attributes.find(name);if(expected==attributes.end()||a["location"]!=expected->second.first||a["type"]!=expected->second.second||a["arrayLength"]!=1)throw std::runtime_error("SHADER_ATTRIBUTE_ABI:"+name);found|=name==required;}if(!found)throw std::runtime_error("SHADER_POSITION_REQUIRED");
    static const auto uniforms=[](){std::map<std::string,GLenum> values;
        auto add=[&](GLenum type,std::initializer_list<const char*> names){for(auto name:names)values.emplace(name,type);};
        add(GL_FLOAT_MAT4,{"u_Model","u_View","u_Projection","u_LightViewProjection","uModel","uView","uProjection","uLightViewProjection"});add(GL_FLOAT_MAT3,{"u_NormalMatrix","uNormalMatrix"});add(GL_FLOAT_MAT4,{"uSkyInverseProjection","uSkyInverseView"});add(GL_FLOAT,{"uSkyRotation","uSkyExposure","uSkyIntensity"});add(GL_FLOAT_MAT3,{"uSkyRotationMatrix"});add(GL_SAMPLER_2D,{"uSky"});
        add(GL_FLOAT_VEC3,{"u_CameraPosition","u_AmbientColor","u_DirectionalDirection","u_DirectionalColor","uCameraPosition","uLightDirection","uLightColor","uEmissive","uDebugColor","uWireColor"});
        add(GL_FLOAT_VEC2,{"u_Resolution","u_ShadowTexel"});add(GL_FLOAT_VEC4,{"uBaseColor","u_ShadowRegion","u_PointShadowAtlas"});add(GL_FLOAT,{"u_ModelParity","u_Time","u_TextureLODBias","u_AlphaCutoff","uSpecularStrength","uShininess","uReflectionStrength","uNormalScale","uMipBias"});
        add(GL_BOOL,{"u_HasUV0","u_HasTangentFrame","u_ShadowEnabled","u_Encode","uUseNormalMap","uShadowEnabled","uWood","uInstanced","uClipField","uUseAtlas"});add(GL_INT,{"u_AlphaMode","uDebugMode","uDebugMipCount","uTextureQuality","uLightCount"});
        add(GL_SAMPLER_2D,{"u_Image","uBaseColorMap","uNormalMap","uAtlas","uSceneColor","u_AltangOpaque","u_AltangDepth","u_AltangEnvironment"});add(GL_BOOL,{"u_AltangHasOpaque","u_AltangHasEnvironment"});add(GL_FLOAT_MAT3,{"u_AltangEnvironmentRotation"});add(GL_FLOAT,{"u_AltangEnvironmentYaw","u_AltangEnvironmentScale"});add(GL_SAMPLER_2D_SHADOW,{"u_ShadowMap","uShadowMap"});
        for(int i=0;i<4;i++){values.emplace("u_PointPosition"+std::to_string(i),GL_FLOAT_VEC3);values.emplace("u_PointColor"+std::to_string(i),GL_FLOAT_VEC3);values.emplace("u_PointRange"+std::to_string(i),GL_FLOAT);values.emplace("u_PointShadowFar"+std::to_string(i),GL_FLOAT);values.emplace("u_PointShadowNear"+std::to_string(i),GL_FLOAT);}
        values.emplace(parameterUniform("MM_Unlit_color"),GL_FLOAT_VEC4);values.emplace(parameterUniform("MM_Transparent_color"),GL_FLOAT_VEC4);
        for(const auto* id:{"base_map","metallic_map","roughness_map","ao_map","emissive_map","normal_map","height_map"})values.emplace(parameterUniform("MM_StandardPBR_"+std::string(id)),GL_SAMPLER_2D);
        for(const auto* id:{"metallic","roughness","ao","normal_strength","height_scale","height_bias"})values.emplace(parameterUniform("MM_StandardPBR_"+std::string(id)),GL_FLOAT);
        for(const auto* id:{"color","emissive"})values.emplace(parameterUniform("MM_StandardPBR_"+std::string(id)),GL_FLOAT_VEC4);
        for(const auto* id:{"tiling","offset"})values.emplace(parameterUniform("MM_StandardPBR_"+std::string(id)),GL_FLOAT_VEC2);values.emplace(parameterUniform("MM_StandardPBR_green_flip"),GL_BOOL);return values;
    }();
    for(const auto& uniform:reflection["uniforms"]){const auto name=uniform.at("name").get<std::string>();if(name.starts_with("uSky")&&layout!="Fullscreen")throw std::runtime_error("SHADER_SKYBOX_FULLSCREEN_ONLY");if(name.starts_with("u_Altang")&&layout!="Surface")throw std::runtime_error("SHADER_OPTICS_SURFACE_ONLY");const auto expected=uniforms.find(name);if(expected==uniforms.end()||uniform["type"]!=expected->second||uniform["arrayLength"]!=1)throw std::runtime_error("SHADER_UNIFORM_ABI:"+name);}
    if(!layout.starts_with("Depth")){if(reflection["outputs"].size()!=1||reflection["outputs"][0]["location"]!=0)throw std::runtime_error("SHADER_OUTPUT_ABI");}
}
}
