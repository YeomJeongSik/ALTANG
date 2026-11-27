#include "app/Application.h"
#include "platform/Window.h"
#include "render/RenderDevice.h"

#include <iostream>

namespace altang {

int Application::run(bool smokeTest) {
    Window window(!smokeTest);
    RenderDevice renderer;
    int frames = 0;

    while (!window.shouldClose()) {
        window.pollEvents();
        const auto [width, height] = window.framebufferSize();
        if (width > 0 && height > 0) {
            renderer.clear(width, height);
            if (smokeTest) {
                renderer.verifyClear(width, height);
            }
            window.swapBuffers();
            if (smokeTest && ++frames == 3) {
                std::cout << "Smoke test passed: 3 frames and framebuffer color.\n";
                return 0;
            }
        }
    }
    if (smokeTest) {
        std::cerr << "Window closed before the smoke test rendered 3 frames.\n";
        return 1;
    }
    return 0;
}

}
