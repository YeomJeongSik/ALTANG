#pragma once
#include "Rig.h"
#include <optional>
#include <span>
#include <vector>

namespace altang {
struct ModelAsset {
    std::string sourceName, sourceSHA256, sourceBytes;
    std::vector<SurfaceVertex> vertices;
    std::vector<std::uint32_t> indices, triangleSlots;
    std::vector<std::string> materials, dependencies;
    Json provenance;
    std::optional<RigAsset> rig;
    bool hasUV0{},hasTangentFrame{};
};
struct ObjImportOptions{double scale{1};bool zUp{};};
ModelAsset importModel(std::span<const std::byte> bytes, std::string_view filename,const ObjImportOptions& obj={},std::stop_token cancellation={});
Json modelJson(const ModelAsset& model);
ModelAsset modelFromJson(const Json& data);
Json sceneMeshModelJson(const Json& asset);
}
