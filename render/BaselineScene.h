#pragma once
#include "ModelImport.h"
#include <memory>

namespace altang {
struct DisplayStone { double x{}, y{}, radius{20}; bool enemy{}; std::size_t number{};bool boss{}; };
glm::vec3 gameWorld(double x,double y,double height=0);
ModelAsset stoneMesh(bool medium=false);
ModelAsset boxMesh();
struct BaselineCamera {glm::mat4 projection{1},view{1};glm::vec3 eye{},right{},up{};};
BaselineCamera baselineCamera(bool threeD,int width,int height);
glm::mat4 baselineViewProjection(bool threeD,int width,int height);
std::optional<std::array<double,2>> baselineLogicalPoint(double x,double y,int width,int height);


class BaselineScene {
public:
    explicit BaselineScene(const std::filesystem::path& resources);
    ~BaselineScene();
    BaselineScene(const BaselineScene&)=delete;
    BaselineScene& operator=(const BaselineScene&)=delete;
    void setBindings(const Json& definition);
    Json bindingInfo() const;
    void render(std::span<const DisplayStone> stones,bool threeD,int width,int height,bool overlayOnly=false);
    void present(int width,int height) const;
    std::vector<unsigned char> pixels() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
