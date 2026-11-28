#pragma once
#include "Json.h"
#include "SurfaceVertex.h"
#include <glm/glm.hpp>
#include <array>
#include <vector>

namespace altang {
struct ModelAsset;
struct RigBone {
    std::string id,name;
    int parent{-1};
    glm::mat4 bindLocal{1},inverseBind{1};
    glm::vec3 tip{0,.1f,0};
};
struct SkinWeights {
    std::array<std::uint16_t,8> joints{};
    std::array<float,8> weights{};
    bool operator==(const SkinWeights&)const=default;
};
struct SkinGroup {SkinWeights influence;std::array<glm::vec3,2> bounds;};
struct RigAsset {std::vector<RigBone> bones;std::vector<SkinWeights> vertices;std::vector<SkinGroup> groups;};
struct RigPose {
    std::vector<glm::mat4> palette,world;
    int windingParity{1}; // Zero means mixed skin parity; render conservatively without culling.
    std::array<glm::vec3,2> bounds;
};
Json rigJson(const RigAsset& rig);
RigAsset rigFromJson(const Json& data);
void validateRig(ModelAsset& model);
RigPose evaluateRig(const ModelAsset& model,const Json& deltas=Json::object());
std::vector<SurfaceVertex> deformRig(const ModelAsset& model,const RigPose& pose);
std::vector<glm::vec3> deformRigPositions(const ModelAsset& model,const RigPose& pose);
Json identityRigSrt();
}
