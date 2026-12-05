#pragma once
#include "ModelImport.h"
#include <glm/glm.hpp>
#include <span>

namespace altang {
struct AtlasPatch {std::string baseKey;glm::ivec4 region{};};
struct SceneView {
    glm::vec3 eye{0,9,9},target{0};
    glm::vec3 ambient{.3f},direction{-1,8,-10},directionColor{2.4f,2.25f,2.f};
    std::array<glm::vec3,4> pointPosition{},pointColor{};std::array<float,4> pointRange{};
    int textureQuality{2},shadowSize{2048};float mipDistance{1};std::size_t particleLimit{512};
    bool orthographic{true},shadow{true},opticsBackdrop{};float span{11},time{},nearPlane{.05f},farPlane{100},fov{45},offset{};glm::vec4 background{.025f,.035f,.055f,1};
    std::optional<glm::mat4> lightViewProjection;
    std::optional<glm::vec3> cameraUp;
};
std::pair<glm::mat4,glm::mat4> viewMatrices(const SceneView& view,int width,int height);
SceneView topViewTransition(const SceneView& destination,int height,double scale,double progress);
SceneView frameCamera(SceneView view,const Json& camera,int width,int height);
glm::mat4 shadowMatrix();
glm::mat4 sceneShadowMatrix(glm::vec3 direction,std::span<const std::array<glm::vec3,2>> receivers,std::span<const std::array<glm::vec3,2>> casters);
ModelAsset sphereMesh(unsigned slices=36,unsigned stacks=12);
ModelAsset planeMesh();
ModelAsset stoneMesh(bool medium=false);
ModelAsset boxMesh();
glm::vec3 gameWorld(double x,double y,double height=0);
glm::mat4 stoneModel(const Json& unit,bool reduced=false);
glm::mat4 stoneDeformation(const Json& unit,bool reduced=false);
glm::mat4 srt(glm::vec3 translation,glm::vec3 degrees,glm::vec3 scale);
glm::mat3 validatedNormalMatrix(const glm::mat4& matrix);
glm::vec4 linearColor(std::string_view hex,float alpha=1);
double projectedStoneDiameter(const SceneView& view,int width,int height,const glm::mat4& model);
bool lowStone(double diameter,int height,bool previousLow,bool actor,double lodDistance=1);
glm::vec3 boardRay(const SceneView& view,int width,int height,float x,float y);
std::optional<glm::vec2> screenPoint(const SceneView& view,int width,int height,glm::vec3 world);
struct BossCamera{double x{},y{},radius{38};std::uint64_t id{};};
class GameCamera {
public:
    SceneView update(const Json& state,double delta,bool paused,bool snap=false,bool reduced=false,std::optional<BossCamera> boss={},double aspect=1.6);
    void reset(){initialized_=false;key_.clear();turning_=false;}
private:
    bool initialized_{},turning_{};std::string key_;
    glm::dvec3 center_{};double distance_{},elevation_{},theta_{},offset_{};
};
}
