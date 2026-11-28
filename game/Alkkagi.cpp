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

bool isOutsideBattlefield(Position center) {
    return !std::isfinite(center.x) || !std::isfinite(center.y) ||
        center.x < board::left || center.x > board::right ||
        center.y < board::top || center.y > board::bottom;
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
        const Position center = stone.position;
        const double radius = board::normalStoneRadius;
        if (!isTeam(stone.team) || !std::isfinite(center.x) || !std::isfinite(center.y) ||
            !std::isfinite(stone.hp) || stone.hp <= 0.0 ||
            center.x < board::left + radius || center.x > board::right - radius ||
            center.y < board::top + radius || center.y > board::bottom - radius) {
            return false;
        }

        for (const StoneState& other : battle.stones) {
            if (std::hypot(center.x - other.position.x, center.y - other.position.y) <
                radius + other.radius) {
                return false;
            }
        }

        if (stone.team == Team::Player) {
            ++playerCount;
        } else {
            ++enemyCount;
        }

        battle.stones.push_back({
            battle.stones.size() + 1, stone.team, center, stone.hp, radius
        });
    }

    if (playerCount != startingPlayerStones || enemyCount == 0) {
        return false;
    }

    result = std::move(battle);
    return true;
}

}
