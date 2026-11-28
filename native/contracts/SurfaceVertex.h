#pragma once
#include <array>
namespace altang {
struct SurfaceVertex {
    std::array<float,3> position{}, normal{};
    std::array<float,2> uv{};
    std::array<float,4> tangent{1,0,0,1};
};
static_assert(sizeof(SurfaceVertex)==48);
}
