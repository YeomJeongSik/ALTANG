#pragma once
#include "game/Alkkagi.h"
#include "render/BaselineScene.h"
namespace altang {
std::filesystem::path runtimeResources();
BattleState baselineBattle();
std::vector<DisplayStone> displayStones(const BattleState& state);
}
