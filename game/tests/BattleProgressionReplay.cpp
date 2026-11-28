#include "game/Alkkagi.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string_view>
#include <vector>

namespace {

const std::vector<altang::StoneSetup> placement{
    {altang::Team::Player, {380, 470}, 100},
    {altang::Team::Player, {480, 470}, 100},
    {altang::Team::Player, {580, 470}, 100},
    {altang::Team::Enemy, {380, 130}, 70},
    {altang::Team::Enemy, {480, 130}, 70},
    {altang::Team::Enemy, {580, 130}, 70},
};

bool near(double actual, double expected) {
    return std::abs(actual - expected) < 1e-9;
}

bool winBattle(altang::BattleState& battle) {
    for (auto& stone : battle.stones) {
        if (stone.team == altang::Team::Enemy) {
            stone.position.x = 913.0;
        }
    }
    battle.phase = altang::BattlePhase::Moving;
    altang::stepBattleMotion(battle);
    return altang::finishBattleAction(battle) && battle.phase == altang::BattlePhase::Won;
}

bool cardsMatch(const altang::BattleState& battle, const std::vector<std::string_view>& expected) {
    return std::equal(battle.rewardChoices.begin(), battle.rewardChoices.end(), expected.begin(), expected.end(),
        [](const altang::RewardCard& card, std::string_view key) { return card.key == key; });
}

bool checkHealthAndAdvance() {
    altang::BattleState battle{};
    if (!altang::startFirstBattle(altang::Team::Player, placement, battle, 493827156) ||
        altang::confirmBattleReward(battle, 1, "hp|0|") || altang::advanceBattleStage(battle, 1) ||
        !winBattle(battle) || !cardsMatch(battle, {"material|0|fire", "accuracy|0|", "hp|0|"}) ||
        battle.rngState != 1360765320 ||
        altang::advanceBattleStage(battle, 1) || altang::confirmBattleReward(battle, 2, "hp|0|") ||
        altang::confirmBattleReward(battle, 1, "hp|1|")) {
        return false;
    }

    battle.stones.front().hp = 3;
    if (!altang::confirmBattleReward(battle, 1, "hp|0|") ||
        altang::confirmBattleReward(battle, 1, "hp|0|") || battle.playerGrowth.hpBonus != 20 ||
        battle.stones.front().hp != 3 || altang::battleMaxHP(battle, battle.stones.front()) != 120 ||
        !altang::advanceBattleStage(battle, 1) || altang::advanceBattleStage(battle, 1)) {
        return false;
    }

    if (battle.stage != 2 || battle.round != 1 || battle.currentTurn != altang::Team::Player ||
        battle.actionQueue.size() != 6 || battle.actionQueue[0].stoneId != 1 ||
        battle.actionQueue[1].stoneId != 4 || !battle.rewardChoices.empty() || battle.rewardSelected ||
        battle.playerGrowth.grades[0] != 1 || battle.rngState != 1360765320) {
        return false;
    }
    for (std::size_t i = 0; i < battle.stones.size(); ++i) {
        const auto& stone = battle.stones[i];
        if (stone.id != i + 1 || stone.hp != (i < 3 ? 120 : 70) ||
            stone.position.x != (380.0 + 100.0 * static_cast<double>(i % 3)) ||
            stone.position.y != (i < 3 ? 470 : 130)) {
            return false;
        }
    }

    battle.stones.front().hp = 1;
    return altang::restartBattleRound(battle) && battle.stage == 2 &&
        battle.stones.front().hp == 120 && battle.playerGrowth.hpBonus == 20;
}

bool checkCloneAndMaterials() {
    altang::BattleState clone{};
    if (!altang::startFirstBattle(altang::Team::Player, placement, clone, 1234567890) || !winBattle(clone) ||
        !cardsMatch(clone, {"material|0|ice", "charge|0|heal", "clone|1|"}) ||
        altang::confirmBattleReward(clone, 1, "clone|1|", 4) ||
        !altang::confirmBattleReward(clone, 1, "clone|1|", 1) ||
        clone.stones.size() != 4 || clone.stones.back().id != 7 || clone.stones.back().position.x != 425 ||
        !altang::advanceBattleStage(clone, 1) || clone.stones.size() != 7 ||
        clone.stones[1].id != 2 || clone.stones[1].position.x != 430 || clone.stones[1].priority != 10) {
        return false;
    }

    altang::BattleState imbue{};
    if (!altang::startFirstBattle(altang::Team::Player, placement, imbue, 123456789) || !winBattle(imbue) ||
        !cardsMatch(imbue, {"material|0|glass", "material|0|electric", "charge|0|resist"}) ||
        altang::confirmBattleReward(imbue, 1, "material|0|glass", 0) ||
        !altang::confirmBattleReward(imbue, 1, "material|0|glass", 1) ||
        !altang::advanceBattleStage(imbue, 1) || imbue.stones.front().material != altang::StoneMaterial::Glass) {
        return false;
    }

    altang::BattleState level{};
    if (!altang::startFirstBattle(altang::Team::Player, placement, level, 4197530826)) {
        return false;
    }
    constexpr auto glass = static_cast<std::size_t>(altang::StoneMaterial::Glass);
    level.stones.front().material = altang::StoneMaterial::Glass;
    level.playerGrowth.materialLevels[glass] = 1;
    if (!winBattle(level) || !cardsMatch(level, {"level|2|glass", "material|0|electric", "charge|0|heal"}) ||
        !altang::confirmBattleReward(level, 1, "level|2|glass") ||
        !altang::advanceBattleStage(level, 1) || level.playerGrowth.materialLevels[glass] != 2) {
        return false;
    }
    level.stones.front().position.x = 913;
    level.phase = altang::BattlePhase::Moving;
    altang::stepBattleMotion(level);
    return altang::finishBattleAction(level) && level.playerGrowth.materialLevels[glass] == 0 &&
        altang::restartBattleRound(level) && level.playerGrowth.materialLevels[glass] == 2;
}

bool checkOtherGrowth() {
    altang::BattleState battle{};
    if (!altang::startFirstBattle(altang::Team::Player, placement, battle, 246913578) || !winBattle(battle) ||
        !altang::confirmBattleReward(battle, 1, "accuracy|0|") || !altang::advanceBattleStage(battle, 1) ||
        !altang::launchStone(battle, 1, 0, 0.3) || battle.rngState != 1625560568 ||
        !near(battle.stones.front().velocity.x, 205.4618367133469) ||
        !near(battle.stones.front().velocity.y, 3.99637009059676)) {
        return false;
    }
    if (!altang::startFirstBattle(altang::Team::Player, placement, battle, 864197523) || !winBattle(battle) ||
        !altang::confirmBattleReward(battle, 1, "resistance|0|") || !altang::advanceBattleStage(battle, 1) ||
        battle.playerGrowth.resistance != 3) {
        return false;
    }
    if (!altang::startFirstBattle(altang::Team::Player, placement, battle, 1728395046) || !winBattle(battle) ||
        !altang::confirmBattleReward(battle, 1, "push|0|") || !altang::advanceBattleStage(battle, 1) ||
        battle.playerGrowth.push != 2) {
        return false;
    }
    if (!altang::startFirstBattle(altang::Team::Player, placement, battle, 123456789) || !winBattle(battle) ||
        !altang::confirmBattleReward(battle, 1, "charge|0|resist") || !altang::advanceBattleStage(battle, 1)) {
        return false;
    }
    return battle.playerGrowth.activeCharges[static_cast<std::size_t>(altang::ActiveItem::Resist)] == 1;
}

bool checkLaterStages() {
    altang::BattleState battle{};
    if (!altang::startFirstBattle(altang::Team::Player, placement, battle, 493827156)) {
        return false;
    }
    battle.stage = 5;
    if (!winBattle(battle) || !altang::confirmBattleReward(battle, 5, "hp|0|") ||
        !altang::advanceBattleStage(battle, 5) || battle.stage != 6 || battle.stones.size() != 8 ||
        battle.stones[3].hp != 80 || battle.stones[3].baseResistance != 3 || battle.stones[3].basePush != 2 ||
        battle.stones[3].material != altang::StoneMaterial::Fire || battle.stones[4].material != altang::StoneMaterial::None) {
        return false;
    }

    if (!altang::startFirstBattle(altang::Team::Player, placement, battle, 493827156)) {
        return false;
    }
    battle.stage = 9;
    return winBattle(battle) && altang::confirmBattleReward(battle, 9, "hp|0|") &&
        !altang::advanceBattleStage(battle, 9) && battle.stage == 9 && battle.rewardSelected;
}

}

int main() {
    if (!checkHealthAndAdvance()) {
        std::cerr << "Health reward, duplicate rejection, or stage transition differs.\n";
        return 1;
    }
    if (!checkCloneAndMaterials()) {
        std::cerr << "Clone order or material growth carry-over differs.\n";
        return 1;
    }
    if (!checkOtherGrowth() || !checkLaterStages()) {
        std::cerr << "Other rewards or later stage generation differ.\n";
        return 1;
    }
}
