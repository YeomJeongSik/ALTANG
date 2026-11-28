#pragma once

#include "game/Alkkagi.h"

namespace altang::progression {

double nextRandom(std::uint32_t& state);
void purgePlayerMaterials(BattleState& battle);
void prepareRewards(BattleState& battle);
void prepareNextStage(BattleState& battle);

}
