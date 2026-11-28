#include "game/Alkkagi.h"

#include <cmath>
#include <utility>

namespace altang {
namespace {

constexpr std::size_t startingPlayerStones = 3;

bool isTeam(Team team) {
    return team == Team::Player || team == Team::Enemy;
}

}

bool startFirstBattle(
    Team firstTeam, const std::vector<StoneSetup>& placement, BattleState& result) {
    if (!isTeam(firstTeam)) {
        return false;
    }

    BattleState battle{firstTeam, BattlePhase::AwaitingAction, {}};
    battle.stones.reserve(placement.size());
    std::size_t playerCount = 0;
    std::size_t enemyCount = 0;

    for (const StoneSetup& stone : placement) {
        if (!isTeam(stone.team) || !std::isfinite(stone.position.x) ||
            !std::isfinite(stone.position.y) || !std::isfinite(stone.hp) ||
            stone.hp <= 0.0) {
            return false;
        }

        if (stone.team == Team::Player) {
            ++playerCount;
        } else {
            ++enemyCount;
        }

        battle.stones.push_back({
            battle.stones.size() + 1, stone.team, stone.position, stone.hp
        });
    }

    if (playerCount != startingPlayerStones || enemyCount == 0) {
        return false;
    }

    result = std::move(battle);
    return true;
}

}
