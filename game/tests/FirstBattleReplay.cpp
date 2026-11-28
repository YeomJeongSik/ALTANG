#include "game/Alkkagi.h"

#include <cmath>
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
            stone.radius != 20.0 || stone.velocity.x != 0.0 || stone.velocity.y != 0.0 ||
            stone.stillSeconds != 0.0) {
            return false;
        }
    }
    return true;
}

bool closeEnough(double actual, double expected) {
    return std::abs(actual - expected) < 1e-9;
}

bool matchesMotion(const altang::StoneState& stone, double x, double y, double vx, double vy) {
    return closeEnough(stone.position.x, x) && closeEnough(stone.position.y, y) &&
        closeEnough(stone.velocity.x, vx) && closeEnough(stone.velocity.y, vy);
}

bool checkMotionReplay(const std::vector<altang::StoneSetup>& placement) {
    const auto player = altang::Team::Player;
    const auto moving = altang::BattlePhase::Moving;
    const auto settled = altang::BattlePhase::MotionSettled;
    constexpr std::uint32_t seed = 123456789;
    constexpr std::uint32_t rngAfterShot = 2238813396;

    altang::BattleState first{};
    altang::BattleState replay{};
    if (!altang::startFirstBattle(player, placement, first, seed) ||
        !altang::startFirstBattle(player, placement, replay, seed)) {
        std::cerr << "Could not set up motion replay.\n";
        return false;
    }

    const double nan = std::numeric_limits<double>::quiet_NaN();
    altang::stepBattleMotion(first);
    if (altang::launchStone(first, 999, 0, 0.3) ||
        altang::launchStone(first, 4, 0, 0.3) ||
        altang::launchStone(first, 1, -1, 0.3) ||
        altang::launchStone(first, 1, 360, 0.3) ||
        altang::launchStone(first, 1, nan, 0.3) ||
        altang::launchStone(first, 1, 0, 0) ||
        altang::launchStone(first, 1, 0, 1.01) ||
        altang::launchStone(first, 1, 0, nan) ||
        first.rngState != seed || !matchesStart(first, player, placement)) {
        std::cerr << "Invalid launches must leave the battle and RNG unchanged.\n";
        return false;
    }

    if (!altang::launchStone(first, 1, 0, 0.3) ||
        !altang::launchStone(replay, 1, 0, 0.3) ||
        first.phase != moving || first.rngState != rngAfterShot ||
        altang::launchStone(first, 1, 0, 0.3) || first.rngState != rngAfterShot ||
        !matchesMotion(first.stones.front(), 240, 450, 218.36601767451648, 6.044334407972237)) {
        std::cerr << "Launch did not match the WebGL reference.\n";
        return false;
    }

    altang::stepBattleMotion(first);
    altang::stepBattleMotion(replay);
    if (!matchesMotion(first.stones.front(), 241.8197168139543, 450.05036945339975,
                       215.83321753093963, 5.974226928707046)) {
        std::cerr << "First motion tick did not match the WebGL reference.\n";
        return false;
    }

    int steps = 1;
    while (first.phase == moving && steps < 400) {
        altang::stepBattleMotion(first);
        altang::stepBattleMotion(replay);
        ++steps;
        const auto& stone = replay.stones.front();
        if (first.phase != replay.phase || first.rngState != replay.rngState ||
            !matchesMotion(first.stones.front(), stone.position.x, stone.position.y, stone.velocity.x, stone.velocity.y)) {
            std::cerr << "Same seed and input produced a different trajectory.\n";
            return false;
        }
    }

    altang::stepBattleMotion(first);
    if (steps != 333 || first.phase != settled || first.currentTurn != player ||
        altang::launchStone(first, 1, 0, 0.3) || first.rngState != rngAfterShot ||
        !matchesMotion(first.stones.front(), 393.6636599877175, 454.2533840989085, 0, 0)) {
        std::cerr << "Settled motion did not match the WebGL reference.\n";
        return false;
    }
    for (std::size_t i = 1; i < placement.size(); ++i) {
        if (!matchesMotion(first.stones[i], placement[i].position.x, placement[i].position.y, 0, 0)) {
            std::cerr << "Unhit stones must stay at their starting positions.\n";
            return false;
        }
    }

    return true;
}

bool checkLaunchVariants(const std::vector<altang::StoneSetup>& placement) {
    altang::BattleState battle{};
    if (!altang::startFirstBattle(altang::Team::Enemy, placement, battle, 123456789) ||
        !altang::launchStone(battle, 4, 180, 0.5, true) || battle.rngState != 2238813396 ||
        !matchesMotion(battle.stones.back(), 480, 150, -719.6247994545776, -23.241084526310395)) {
        std::cerr << "Perfect launch must use full power and consume both random values.\n";
        return false;
    }

    if (!altang::startFirstBattle(altang::Team::Player, placement, battle, 0) ||
        battle.rngState != 20261007 || !altang::launchStone(battle, 1, 0, 0.3) ||
        battle.rngState != 3952130901 ||
        !matchesMotion(battle.stones.front(), 240, 450, 263.60147965786, -20.590110266242508)) {
        std::cerr << "Zero seed must produce the default WebGL trajectory.\n";
        return false;
    }

    if (!altang::startFirstBattle(altang::Team::Player, placement, battle, 1) ||
        !altang::launchStone(battle, 1, 0, 0.001) || battle.rngState != 67634689) {
        std::cerr << "Could not set up a launch whose power clamps to zero.\n";
        return false;
    }
    altang::stepBattleMotion(battle);
    if (battle.phase != altang::BattlePhase::MotionSettled ||
        !matchesMotion(battle.stones.front(), 240, 450, 0, 0)) {
        std::cerr << "Zero effective power must settle without changing position.\n";
        return false;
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

    if (!checkMotionReplay(placement) || !checkLaunchVariants(placement)) {
        return 1;
    }
}
