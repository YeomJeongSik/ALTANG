#include "app/Application.h"
#include "platform/Window.h"
#include "render/RenderDevice.h"

#include "app/BaselineBattle.h"
#include <algorithm>
#include <memory>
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
    // A's valid reference-board fixture, not the game's default placement.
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

int Application::run(bool smokeTest,bool baselineProof) {
    readInitialBattle();
    Window window(!smokeTest&&!baselineProof);
    RenderDevice renderer;
    int frames = 0;
    const auto stones=displayStones(baselineBattle());
    std::unique_ptr<BaselineScene> scene;
    if(!smokeTest)scene=std::make_unique<BaselineScene>(runtimeResources());
    if(baselineProof){
        const auto center=gameWorld(480,300),corner=gameWorld(48,48);
        if(center!=glm::vec3(0)||std::abs(corner.x+4.32f)>.0001f||std::abs(corner.z+2.52f)>.0001f)throw std::runtime_error("BASELINE_COORDINATES");
        scene->render(stones,false,960,600);const auto flat=scene->pixels();
        scene->render(stones,true,960,600);const auto perspective=scene->pixels();
        const auto foreground=[](const auto& pixels){std::size_t count=0;for(std::size_t i=0;i<pixels.size();i+=4)if(pixels[i]>50)++count;return count;};
        if(foreground(flat)<10000||foreground(perspective)<10000||flat==perspective)throw std::runtime_error("BASELINE_IMAGE");
        std::cout<<"Baseline render passed: imported FBX, reference stone, same 6 placements, 2D/3D.\n";return 0;
    }
    bool threeD=true;

    while (!window.shouldClose()) {
        window.pollEvents();
        if(window.toggleViewPressed())threeD=!threeD;
        const auto [width, height] = window.framebufferSize();
        if (width > 0 && height > 0) {
            renderer.clear(width, height);
            if (smokeTest) {
                renderer.verifyClear(width, height);
            }
            if(scene){scene->render(stones,threeD,width,height);scene->present(width,height);}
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
