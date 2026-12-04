#pragma once
#include "RenderMath.h"
#include <map>
#include <span>
namespace altang {
void effectTriangle(std::vector<EffectVertex>& out,glm::dvec3 a,glm::dvec3 b,glm::dvec3 c,glm::vec4 color);
void effectLine(std::vector<EffectVertex>& out,glm::dvec3 a,glm::dvec3 b,glm::vec4 color,double width=.018);
void effectRing(std::vector<EffectVertex>& out,double x,double y,double radius,glm::vec4 color,int lod=0,double width=.025,double fraction=1,double height=.003);
void effectDisk(std::vector<EffectVertex>& out,double x,double y,double radius,glm::vec4 color,int lod=0,double height=.002);
void effectWedge(std::vector<EffectVertex>& out,double x,double y,double angle,double error,double inner,double outer,glm::vec4 color,int lod=0);
void effectStatus(std::vector<EffectVertex>& out,const Json& unit,double maxHP,bool actor,int lod=0);
struct EffectSample{const Json* payload{};double age{};};
struct EffectGeometry{std::vector<EffectVertex> ground,aim,status,particles,additive,magneticLinks,outside,outsideAdditive;std::size_t particleCount{};};
using EffectLods=std::map<std::pair<std::uint64_t,std::uint64_t>,int>;
EffectGeometry buildEffects(const Json& state,std::span<const EffectSample> events,const SceneView& view,int width,int height,const ModelAsset& fallingMesh,EffectLods& lods,bool cinematic,bool reduced);
}
