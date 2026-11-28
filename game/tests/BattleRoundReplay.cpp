#include "game/Alkkagi.h"

#include <algorithm>
#include <iostream>
#include <vector>

namespace {

const std::vector<altang::StoneSetup> placement{
    {altang::Team::Player, {200, 440}, 100},
    {altang::Team::Player, {500, 440}, 100},
    {altang::Team::Player, {760, 440}, 100},
    {altang::Team::Enemy, {200, 160}, 100},
    {altang::Team::Enemy, {500, 160}, 100},
    {altang::Team::Enemy, {760, 160}, 100},
};

bool queueMatches(const altang::BattleState& battle, const std::vector<std::size_t>& expected) {
    return std::equal(battle.actionQueue.begin(), battle.actionQueue.end(), expected.begin(), expected.end(),
        [](const altang::ActionSlot& slot, std::size_t id) { return slot.stoneId == id; });
}

bool settleMotion(altang::BattleState& battle) {
    for (int tick = 0; tick < 600 && battle.phase == altang::BattlePhase::Moving; ++tick) {
        altang::stepBattleMotion(battle);
    }
    return battle.phase == altang::BattlePhase::MotionSettled;
}

bool checkTurnCycle() {
    altang::BattleState battle{};
    const std::vector<std::size_t> order{4, 1, 5, 2, 6, 3};
    if (altang::restartBattleRound(battle) ||
        !altang::startFirstBattle(altang::Team::Enemy, placement, battle, 123456789) ||
        battle.round != 1 || battle.actionIndex != 0 || !queueMatches(battle, order) ||
        altang::finishBattleAction(battle)) {
        return false;
    }

    for (std::size_t index = 0; index < order.size(); ++index) {
        const auto expectedTeam = index % 2 == 0 ? altang::Team::Enemy : altang::Team::Player;
        const auto rngBefore = battle.rngState;
        const auto idleTeammate = order[(index + 2) % order.size()];
        if (battle.round != 1 || battle.actionIndex != index || battle.currentTurn != expectedTeam ||
            altang::launchStone(battle, idleTeammate, 0, 0.001) || battle.rngState != rngBefore ||
            !altang::launchStone(battle, order[index], 0, 0.001) || altang::finishBattleAction(battle) ||
            !settleMotion(battle) || !altang::finishBattleAction(battle) || altang::finishBattleAction(battle)) {
            return false;
        }
    }

    if (battle.round != 2 || battle.actionIndex != 0 || !queueMatches(battle, order)) {
        return false;
    }

    const auto roundStartRng = battle.rngState;
    const auto roundStartPosition = battle.stones[3].position;
    if (!altang::launchStone(battle, 4, 90, 0.3)) {
        return false;
    }
    const auto velocity = battle.stones[3].velocity;
    const auto shotRng = battle.rngState;
    altang::stepBattleMotion(battle);
    if (!altang::restartBattleRound(battle) || battle.round != 2 || battle.actionIndex != 0 ||
        battle.phase != altang::BattlePhase::AwaitingAction || battle.rngState != roundStartRng ||
        !queueMatches(battle, order) || battle.stones[3].position.x != roundStartPosition.x ||
        battle.stones[3].position.y != roundStartPosition.y ||
        battle.stones[3].velocity.x != 0.0 || battle.stones[3].velocity.y != 0.0 ||
        !altang::launchStone(battle, 4, 90, 0.3)) {
        return false;
    }
    return battle.rngState == shotRng &&
        battle.stones[3].velocity.x == velocity.x && battle.stones[3].velocity.y == velocity.y;
}

bool checkRemovedSlot() {
    const std::vector<altang::StoneSetup> setup{
        {altang::Team::Player, {240, 450}, 100},
        {altang::Team::Player, {520, 450}, 100},
        {altang::Team::Player, {650, 470}, 100},
        {altang::Team::Enemy, {284, 450}, 10},
        {altang::Team::Enemy, {328, 450}, 100},
    };
    altang::BattleState battle{};
    if (!altang::startFirstBattle(altang::Team::Player, setup, battle, 123456789) ||
        !queueMatches(battle, {1, 4, 2, 5, 3}) || !altang::launchStone(battle, 1, 0, 0.3) ||
        !settleMotion(battle) || !altang::finishBattleAction(battle) ||
        battle.round != 1 || battle.actionIndex != 1 || battle.currentTurn != altang::Team::Enemy ||
        !queueMatches(battle, {1, 5, 2, 3}) || battle.stones.size() != 4) {
        return false;
    }

    return altang::restartBattleRound(battle) && battle.actionIndex == 0 &&
        battle.currentTurn == altang::Team::Player && battle.stones.size() == 5 &&
        battle.stones[3].id == 4 && battle.stones[3].hp == 10 &&
        battle.stones[3].position.x == 284 && battle.stones[3].position.y == 450 &&
        battle.rngState == 123456789 && queueMatches(battle, {1, 4, 2, 5, 3});
}

bool checkOutcome(altang::Team attacker, bool playerOut, bool enemyOut, altang::BattlePhase expected) {
    altang::BattleState battle{};
    const std::size_t actor = attacker == altang::Team::Player ? 1 : 4;
    if (!altang::startFirstBattle(attacker, placement, battle) ||
        !altang::launchStone(battle, actor, 0, 0.3)) {
        return false;
    }

    // Start the final tick with the selected teams past the boundary.
    for (auto& stone : battle.stones) {
        if (stone.team == altang::Team::Player ? playerOut : enemyOut) {
            stone.position.x = 913;
        }
        stone.velocity = {};
    }

    if (!settleMotion(battle) || !altang::finishBattleAction(battle) || battle.phase != expected ||
        !battle.actionQueue.empty() || altang::finishBattleAction(battle) ||
        altang::launchStone(battle, actor, 0, 0.3)) {
        return false;
    }

    if (playerOut && enemyOut && expected == altang::BattlePhase::Won) {
        if (battle.stones.size() != 1) {
            return false;
        }
        const auto& restored = battle.stones.front();
        if (restored.id != actor || restored.team != altang::Team::Player || restored.hp != 1 ||
            restored.position.x != 480 || restored.position.y != 470 ||
            restored.velocity.x != 0.0 || restored.velocity.y != 0.0) {
            return false;
        }
    } else if (battle.stones.size() != (playerOut && enemyOut ? 0 : 3)) {
        return false;
    }

    return altang::restartBattleRound(battle) && battle.round == 1 &&
        battle.phase == altang::BattlePhase::AwaitingAction && battle.currentTurn == attacker &&
        battle.stones.size() == placement.size() && battle.rngState == altang::defaultBattleSeed;
}

}

int main() {
    if (!checkTurnCycle()) {
        std::cerr << "Turn cycle or second-round restart did not match the expected state.\n";
        return 1;
    }
    if (!checkRemovedSlot()) {
        std::cerr << "A removed actor's slot must be reassigned and restored on restart.\n";
        return 1;
    }
    if (!checkOutcome(altang::Team::Player, false, true, altang::BattlePhase::Won) ||
        !checkOutcome(altang::Team::Enemy, true, false, altang::BattlePhase::Lost) ||
        !checkOutcome(altang::Team::Player, true, true, altang::BattlePhase::Won) ||
        !checkOutcome(altang::Team::Enemy, true, true, altang::BattlePhase::Lost)) {
        std::cerr << "Win, loss, mutual elimination, or round restart did not match the reference rules.\n";
        return 1;
    }
}
