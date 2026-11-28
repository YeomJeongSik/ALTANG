#include "game/Alkkagi.h"

#include <iostream>
#include <vector>

namespace {

bool matchesStart(const altang::BattleState& battle, altang::Team firstTeam, const std::vector<altang::StoneSetup>& placement) {
    if (battle.phase != altang::BattlePhase::AwaitingAction || battle.currentTurn != firstTeam ||
        battle.stones.size() != placement.size()) {
        return false;
    }

    for (std::size_t i = 0; i < placement.size(); ++i) {
        const auto& expected = placement[i];
        const auto& stone = battle.stones[i];
        if (stone.id != i + 1 || stone.team != expected.team || stone.hp != expected.hp ||
            stone.position.x != expected.position.x || stone.position.y != expected.position.y) {
            return false;
        }
    }
    return true;
}

}

int main() {
    const altang::Team firstTeam = altang::Team::Enemy;
    const std::vector<altang::StoneSetup> placement{
        {altang::Team::Player, {1, 2}, 10},
        {altang::Team::Player, {3, 4}, 20},
        {altang::Team::Player, {5, 6}, 30},
        {altang::Team::Enemy, {7, 8}, 40},
    };

    altang::BattleState first{};
    altang::BattleState replay{};
    if (!altang::startFirstBattle(firstTeam, placement, first) || !matchesStart(first, firstTeam, placement)) {
        std::cerr << "Initial battle differs from the expected state.\n";
        return 1;
    }
    if (!altang::startFirstBattle(firstTeam, placement, replay) || !matchesStart(replay, firstTeam, placement)) {
        std::cerr << "Repeating the start input produced a different state.\n";
        return 1;
    }

    auto invalidPlacement = placement;
    invalidPlacement.back().hp = 0;
    if (altang::startFirstBattle(altang::Team::Player, invalidPlacement, replay) ||
        !matchesStart(replay, firstTeam, placement)) {
        std::cerr << "Invalid placement must be rejected without changing the battle.\n";
        return 1;
    }
}
