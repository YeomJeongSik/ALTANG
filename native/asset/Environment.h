#pragma once
#include "Json.h"
#include <array>
#include <vector>
namespace altang {
struct EnvironmentData {Json asset;int width{},height{},compression{};std::vector<std::array<float,4>> rgba;};
EnvironmentData decodeEnvironment(std::string_view bytes,std::string_view name,std::stop_token stop={});
EnvironmentData environmentFromAsset(const Json& asset,std::stop_token stop={});
}
