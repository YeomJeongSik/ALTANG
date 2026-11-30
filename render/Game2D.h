#pragma once
#include "Effects.h"

namespace altang {
struct BoardViewport { double scale{},x{},y{}; };
// width/height are framebuffer pixels; dockHeight is in CSS pixels, ratio is pixels per CSS pixel.
BoardViewport visibleBoardViewport(double width,double height,double dockHeight=0,double ratio=1,bool fullscreen=false);
// Logical 960x600 coordinates match the play UI's pointer mapping.
std::vector<EffectVertex> game2DGeometry(const Json& state,std::span<const EffectSample> events,bool reduced,bool cinematic,std::vector<EffectVertex> reuse={},double pixelScale=1);
SceneView game2DView(int width,int height,double scale,double x,double y,glm::vec4 background);
std::vector<EffectVertex> gameHandSprite();
std::size_t game2DBackgroundVertices();
}
