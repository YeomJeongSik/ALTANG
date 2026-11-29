#pragma once
#include "Json.h"
namespace altang {void validateWebSchema1(const Json& project);void validateEmbeddedAsset(const Json& asset);void validatePortabilitySchema1(const Json& package);void validateTexturePixels(const Json& view,const Json& sampler,std::string_view pixels);}
