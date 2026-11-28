#include "game/Alkkagi.h"

#include <iostream>
#include <limits>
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
            stone.position.x != expected.position.x || stone.position.y != expected.position.y ||
            stone.radius != 20.0) {
            return false;
        }
    }
    return true;
}

}

int main() {
    const altang::Team firstTeam = altang::Team::Enemy;
    const std::vector<altang::StoneSetup> placement{
        {altang::Team::Player, {240, 450}, 10},
        {altang::Team::Player, {480, 450}, 20},
        {altang::Team::Player, {720, 450}, 30},
        {altang::Team::Enemy, {480, 150}, 40},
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

    for (const auto center : {altang::Position{68, 150}, {892, 150}, {480, 68},
                              {480, 532}, {520, 450}}) {
        auto touchingPlacement = placement;
        touchingPlacement.back().position = center;
        altang::BattleState touching{};
        if (!altang::startFirstBattle(firstTeam, touchingPlacement, touching) ||
            !matchesStart(touching, firstTeam, touchingPlacement)) {
            std::cerr << "A placement tangent to a boundary or another stone must be accepted.\n";
            return 1;
        }
    }

    for (const auto center : {altang::Position{67, 150}, {893, 150}, {480, 67},
                              {480, 533}, {519, 450}, {480, 450},
                              {std::numeric_limits<double>::quiet_NaN(), 150}}) {
        auto invalidPlacement = placement;
        invalidPlacement.back().position = center;
        if (altang::startFirstBattle(altang::Team::Player, invalidPlacement, replay) ||
            !matchesStart(replay, firstTeam, placement)) {
            std::cerr << "Invalid geometry must be rejected without changing the battle.\n";
            return 1;
        }
    }

    auto invalidPlacement = placement;
    invalidPlacement.back().hp = 0;
    if (altang::startFirstBattle(altang::Team::Player, invalidPlacement, replay) ||
        !matchesStart(replay, firstTeam, placement)) {
        std::cerr << "Invalid HP must be rejected without changing the battle.\n";
        return 1;
    }

    for (const auto center : {altang::Position{48, 150}, {912, 150}, {480, 48}, {480, 552}}) {
        if (altang::isOutsideBattlefield(center)) {
            std::cerr << "A stone center on the boundary must remain on the board.\n";
            return 1;
        }
    }
    for (const auto center : {altang::Position{47, 150}, {913, 150}, {480, 47}, {480, 553}}) {
        if (!altang::isOutsideBattlefield(center)) {
            std::cerr << "A stone center past a boundary must be classified as out.\n";
            return 1;
        }
    }
}
