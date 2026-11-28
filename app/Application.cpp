#include "app/Application.h"
#include "platform/Window.h"
#include "render/RenderDevice.h"

#include <iostream>
#include <stdexcept>

#if ALTANG_HAS_GAME
#include "game/Alkkagi.h"
#include <vector>
#endif

namespace altang {
namespace {

void readInitialBattle() {
#if ALTANG_HAS_GAME
    // Use a valid connection fixture on the reference board.
    const std::vector<StoneSetup> placement{
        {Team::Player, {240, 450}, 10},
        {Team::Player, {480, 450}, 20},
        {Team::Player, {720, 450}, 30},
        {Team::Enemy, {480, 150}, 40},
    };
    BattleState battle{};
    if (!startFirstBattle(Team::Enemy, placement, battle)) {
        throw std::runtime_error("The initial battle connection fixture was rejected.");
    }

    std::cout << "Initial battle: turn="
              << (battle.currentTurn == Team::Player ? "Player" : "Enemy")
              << " stones=" << battle.stones.size() << '\n';
    for (const auto& stone : battle.stones) {
        std::cout << "Stone " << stone.id << " team="
                  << (stone.team == Team::Player ? "Player" : "Enemy")
                  << " position=" << stone.position.x << ',' << stone.position.y
                  << " hp=" << stone.hp << '\n';
    }
#else
    // The independent B checkout stays runnable until the stage-13 A/B merge.
    std::cout << "Game module not linked: stage-12 B scaffold only.\n";
#endif
}

}

int Application::run(bool smokeTest) {
    readInitialBattle();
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
