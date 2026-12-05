#pragma once

#include "game/Alkkagi.h"

namespace altang::progression {

double nextRandom(std::uint32_t& state);
void purgeMaterials(BattleState& battle);
void summonAfterBossAction(BattleState& battle, const StoneState& boss);
void prepareRewards(BattleState& battle);
bool appendStageEnemies(BattleState& battle, const BattleStageSetup& stage);
bool prepareNextStage(BattleState& battle, const BattleStageSetup* stage);

}
