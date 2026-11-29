#pragma once
#include <GL/glew.h>
#include "Json.h"
namespace altang {
Json programReflection(GLuint program);
void validateShaderLayout(const Json& reflection,std::string_view layout);
}
