#pragma once

#include <utility>

struct GLFWwindow;

namespace altang {

class Window {
public:
    explicit Window(bool visible);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    void pollEvents();
    bool toggleViewPressed();
    bool shouldClose() const;
    void swapBuffers();
    std::pair<int, int> framebufferSize() const;

private:
    bool viewKeyDown_{};
    GLFWwindow* handle_ = nullptr;
};

}
