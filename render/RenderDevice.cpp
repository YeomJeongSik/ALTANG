#include "render/RenderDevice.h"

#include <GL/glew.h>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace altang {
namespace {

constexpr std::array clearColor{0.07f, 0.10f, 0.15f, 1.0f};

}

RenderDevice::RenderDevice() {
    glewExperimental = GL_TRUE;
    const GLenum result = glewInit();
    if (result != GLEW_OK) {
        throw std::runtime_error(reinterpret_cast<const char*>(glewGetErrorString(result)));
    }
    // GLEW 2.2 may probe a legacy enum while initializing a core context.
    const GLenum initializationError = glGetError();
    if (initializationError != GL_NO_ERROR && initializationError != GL_INVALID_ENUM) {
        throw std::runtime_error("OpenGL reported an error during loader initialization.");
    }
    if (!GLEW_VERSION_3_3) {
        throw std::runtime_error("OpenGL 3.3 is required.");
    }
    std::cout << "OpenGL " << glGetString(GL_VERSION)
              << " / " << glGetString(GL_RENDERER) << '\n';
}

void RenderDevice::clear(int width, int height) {
    glViewport(0, 0, width, height);
    glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void RenderDevice::verifyClear(int width, int height) const {
    std::array<unsigned char, 4> pixel{};
    glReadPixels(width / 2, height / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
    if (glGetError() != GL_NO_ERROR) {
        throw std::runtime_error("Framebuffer readback failed.");
    }
    for (int channel = 0; channel < 4; ++channel) {
        const int expected = static_cast<int>(std::lround(clearColor[channel] * 255.0f));
        if (std::abs(static_cast<int>(pixel[channel]) - expected) > 2) {
            throw std::runtime_error("Framebuffer clear color differs from the expected color.");
        }
    }
}

}
