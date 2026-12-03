#pragma once
#include "RenderMath.h"
#include <dwrite.h>
#include <map>
#include <wrl/client.h>

namespace altang {
class NativeText2D {
public:
    explicit NativeText2D(const std::filesystem::path& font);
    struct Frame {std::string key,pixels;int height{};AtlasPatch patch;std::vector<EffectVertex> vertices;std::vector<std::array<std::size_t,2>> ranges;std::vector<double> widths;};
    Frame prepare(const Json& labels,std::string_view currentAtlas,double rasterScale=2);
private:
    struct Slot {int x{},y{},width{},height{};double left{},top{},advance{};};
    Microsoft::WRL::ComPtr<IDWriteFactory> factory_;
    Microsoft::WRL::ComPtr<IDWriteFontFace> regular_,bold_;
    std::string key_,pixels_;AtlasPatch lastPatch_;
    int height_{},x_{1},y_{1},rowHeight_{};
    std::map<std::string,Slot> slots_;
};
}
