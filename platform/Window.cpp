#include "platform/Window.h"

#include <GLFW/glfw3.h>
#include <iostream>
#include <stdexcept>

namespace altang {
namespace {

void reportGlfwError(int code, const char* message) {
    std::cerr << "GLFW " << code << ": " << message << '\n';
}

}

Window::Window(bool visible) {
    glfwSetErrorCallback(reportGlfwError);
    if (!glfwInit()) {
        throw std::runtime_error("GLFW initialization failed.");
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, visible ? GLFW_TRUE : GLFW_FALSE);
    handle_ = glfwCreateWindow(960, 600, "ALTANG", nullptr, nullptr);
    if (!handle_) {
        glfwTerminate();
        throw std::runtime_error("OpenGL 3.3 window creation failed.");
    }

    glfwMakeContextCurrent(handle_);
    glfwSwapInterval(visible ? 1 : 0);
}

Window::~Window() {
    glfwDestroyWindow(handle_);
    glfwTerminate();
}

void Window::pollEvents() {
    glfwPollEvents();
}

bool Window::shouldClose() const {
    return glfwWindowShouldClose(handle_) != 0;
}

void Window::swapBuffers() {
    glfwSwapBuffers(handle_);
}

std::pair<int, int> Window::framebufferSize() const {
    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(handle_, &width, &height);
    return {width, height};
}

}

namespace altang { bool Window::toggleViewPressed(){const bool down=glfwGetKey(handle_,GLFW_KEY_TAB)==GLFW_PRESS;const bool pressed=down&&!viewKeyDown_;viewKeyDown_=down;return pressed;} }
