#pragma once
#include "ModelImport.h"
#include "RenderMath.h"
#include "Environment.h"
#include <memory>
#include <functional>

namespace altang {
struct DisplayStone { double x{}, y{}, radius{20}; bool enemy{}; std::size_t number{};bool boss{}; };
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
    void setBindings(const Json& definition,std::shared_ptr<const EnvironmentData> environment={},bool visual=false,const std::string& cacheKey={});
    bool useVisual(const std::string& key);
    Json displayInfo()const;
    Json bindingInfo() const;
    Json materialCall(const Json& request,std::span<std::uint8_t> output={});
    void resetPreview();
    void recover();
    Json board2D(Json state,const Json& request,std::span<std::uint8_t> output={});
    Json editorScene(const Json& request,std::span<std::uint8_t> output={},const std::function<std::shared_ptr<const Json>(const std::string&)>& imageSource={});
    Json rigPreview(std::shared_ptr<const ModelAsset> model,const Json& request,std::span<std::uint8_t> output={});
    void render(std::span<const DisplayStone> stones,bool threeD,int width,int height,bool overlayOnly=false,const Json* state=nullptr,const Json& options=Json::object());
    BaselineCamera camera(bool threeD,int width,int height)const;
    std::optional<std::array<double,2>> logicalPoint(double x,double y,int width,int height)const;
    void present(int width,int height) const;
    std::vector<unsigned char> pixels() const;
    void pixels(std::span<std::uint8_t> output,bool topDown=true)const;
    void streamPixels(std::span<std::uint8_t> output,Json& frame,const Json& request);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
