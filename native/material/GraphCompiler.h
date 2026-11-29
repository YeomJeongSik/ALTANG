#pragma once
#include "Json.h"
#include <map>

namespace altang {
struct GraphProgram {
    std::string vertex, fragment;
    Json sourceMap;
    std::map<std::string,std::string> parameters;
};
std::string parameterUniform(std::string_view id);
GraphProgram compileUnlitGraph(const Json& graph, std::string_view referenceVertex, std::string_view referenceFragment);
}
