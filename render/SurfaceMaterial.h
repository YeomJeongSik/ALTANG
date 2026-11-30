#pragma once
#include "SurfaceRenderer.h"
namespace altang {
Surface readSurface(const Json& color);
Surface pbrSurface(const Json& values,const Json& settings,const std::map<std::string,std::shared_ptr<Texture>>& images);
Surface customSurface(const Json& parameters,const Json& settings,const std::map<std::string,std::shared_ptr<Texture>>& images);
Json surfaceParameterABI(const Json& parameters);
}
