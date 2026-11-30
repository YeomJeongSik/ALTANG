#pragma once
#include "RenderMath.h"
#include <array>
#include <cmath>
#include <stdexcept>
namespace altang {
struct BattleGraphics {
    int samples{4};double lod{.8};bool reduced{};SceneView view;
    explicit BattleGraphics(const Json& options=Json::object(),bool reduce=false):reduced(reduce){
        const auto integer=[&](const char* name,int fallback,int maximum){const auto value=options.value(name,Json(fallback));if(!value.is_number_integer())throw std::runtime_error("BATTLE_GRAPHICS");const int n=value.get<int>();if(n<0||n>maximum)throw std::runtime_error("BATTLE_GRAPHICS");return n;};
        const int quality=integer("quality",2,2),aa=integer("aa",quality,3),shadow=integer("shadow",2,3);
        samples=std::array{1,2,4,8}[aa];view.textureQuality=integer("texture",2,2);view.shadowSize=std::array{0,1024,2048,4096}[shadow];
        view.particleLimit=std::array<std::size_t,3>{128,256,512}[quality];view.mipDistance=options.value("mip",1.f);lod=options.value("lod",.8);
        if(!std::isfinite(view.mipDistance)||view.mipDistance<.1f||view.mipDistance>4||!std::isfinite(lod)||lod<.1||lod>4)throw std::runtime_error("BATTLE_GRAPHICS");
    }
};
}
