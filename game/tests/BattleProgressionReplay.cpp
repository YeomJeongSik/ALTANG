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
        altang::advanceBattleStage(battle, 9) && battle.stage == 10 && !battle.rewardSelected;
}

bool checkBoss() {
    using namespace altang;
    BattleState battle{};
    if (!startFirstBattle(Team::Player, placement, battle, 493827156)) {
        return false;
    }
    std::erase_if(battle.stones, [](const StoneState& stone) { return stone.team == Team::Enemy; });
    battle.stage = 9;
    battle.phase = BattlePhase::Won;
    battle.rewardSelected = true;
    const auto queue = [&] {
        std::vector<std::size_t> ids;
        for (const auto& slot : battle.actionQueue) {
            ids.push_back(slot.stoneId);
        }
        return ids;
    };
    const auto settle = [&](std::size_t id) {
        if (!launchStone(battle, id, 0, 0.5, true)) {
            return false;
        }
        for (auto& stone : battle.stones) {
            if (stone.id == id && stone.boss && !near(std::hypot(stone.velocity.x, stone.velocity.y), 504)) {
                return false;
            }
            stone.velocity = {};
            stone.stillSeconds = 0.2;
        }
        stepBattleTick(battle);
        return battle.phase == BattlePhase::AwaitingAction;
    };
    if (!advanceBattleStage(battle, 9) || battle.stones.size() != 4 ||
        queue() != std::vector<std::size_t>{1, 4, 2, 4, 3, 4}) {
        return false;
    }
    const auto boss = battle.stones.back();
    if (!boss.boss || boss.hp != 300 || boss.radius != 38 || boss.baseResistance != 60 ||
        !settle(1) || !settle(4) || battle.stones.size() != 4 ||
        !settle(2) || !settle(4) || battle.stones.size() != 5) {
        return false;
    }
    const auto minion = battle.stones.back();
    if (battle.events.size() != 3) {
        return false;
    }
    const auto& launch = battle.events.front();
    const auto& summon = battle.events.back();
    if (launch.kind != BattleEventKind::BossLaunch || launch.stoneId != 4 || launch.tick != 1 ||
        launch.action != 2 || launch.stage != 10 || launch.round != 1 ||
        launch.position != Position{480, 130} || !launch.boss ||
        summon.kind != BattleEventKind::BossSummon || summon.stoneId != 5 || summon.otherStoneId != 4 ||
        summon.position != Position{418, 108} || summon.tick != 4 || summon.action != 4 ||
        summon.sequence != 3 || summon.boss) {
        return false;
    }
    if (minion.id != 5 || minion.bornRound != 1 || minion.position.x != 418 || minion.position.y != 108 ||
        minion.hp != 80 || minion.baseResistance != 3 || minion.basePush != 2 ||
        queue() != std::vector<std::size_t>{1, 4, 2, 4, 3, 4} || !settle(3) || !settle(4) ||
        battle.round != 2 || queue() != std::vector<std::size_t>{1, 4, 2, 5, 3, 4}) {
        return false;
    }

    const auto rng = battle.rngState;
    if (!settle(1) || !settle(4) || battle.stones.size() != 6 || !restartBattleRound(battle) ||
        battle.rngState != rng || battle.bossActions != 3 || battle.stones.size() != 5 || battle.nextStoneId != 6 ||
        battle.actionIndex != 0 || queue() != std::vector<std::size_t>{1, 4, 2, 5, 3, 4}) {
        return false;
    }
    if (!battle.events.empty() || battle.eventTick != 6) {
        return false;
    }
    const auto priorSequence = battle.eventSequence;
    battle.stones[3].position.x = 913.0;
    battle.phase = BattlePhase::Moving;
    stepBattleTick(battle);
    if (queue() != std::vector<std::size_t>{1, 5, 2, 5, 3, 5} ||
        battle.actionQueue[battle.actionIndex].stoneId != 5) {
        return false;
    }
    if (battle.events.size() != 2 || battle.events.front().kind != BattleEventKind::Removed ||
        battle.events.back().kind != BattleEventKind::BossBurst ||
        battle.events.front().removalReason != RemovalReason::FieldOut ||
        battle.events.back().removalReason != RemovalReason::FieldOut ||
        battle.events.front().sequence != priorSequence + 1 || battle.events.back().sequence != priorSequence + 2 ||
        battle.events.front().tick != 7 || battle.events.back().tick != 7 ||
        battle.events.back().position != Position{913, 130} || battle.events.back().stoneId != 4) {
        return false;
    }
    battle.rngState = 493827156;
    if (!winBattle(battle) || !cardsMatch(battle, {"material|1|fire", "accuracy|1|", "hp|1|"}) ||
        !confirmBattleReward(battle, 10, "hp|1|") || !advanceBattleStage(battle, 10) ||
        battle.stage != 11 || battle.stones.front().hp != 140 || battle.stones.back().boss || !battle.events.empty()) {
        return false;
    }
    std::erase_if(battle.stones, [](const StoneState& stone) { return stone.team == Team::Enemy; });
    battle.phase = BattlePhase::Won;
    battle.stage = 19;
    battle.rewardSelected = true;
    return advanceBattleStage(battle, 19) && battle.stones.back().boss && battle.stones.back().hp == 350;
}

bool checkCollisionEvents() {
    using namespace altang;
    BattleSettings settings;
    settings.enemyCount = 2;
    settings.hp = 10;
    settings.noise = false;
    BattleState battle{};
    const std::vector<PlacementEdit> edits{{Team::Player, 1, {300, 300}}, {Team::Enemy, 1, {344, 300}}};
    if (!startEditedBattle(Team::Player, settings, edits, battle) ||
        !launchStone(battle, 1, 0, 1, true) || !applyBattleCommand(battle, BattleCommand::Pause)) {
        return false;
    }
    stepBattleTick(battle);
    if (!battle.events.empty() || battle.eventTick != 0 || !applyBattleCommand(battle, BattleCommand::Resume)) {
        return false;
    }
    stepBattleTick(battle);
    if (battle.events.size() != 2) {
        return false;
    }
    const auto first = battle.events;
    const auto& contact = first[0];
    const auto& removal = first[1];
    if (contact.kind != BattleEventKind::Contact || contact.position != Position{325, 300} ||
        contact.stoneId != 1 || contact.otherStoneId != 4 || contact.sequence != 1 ||
        removal.kind != BattleEventKind::Removed || removal.position != Position{345, 300} ||
        removal.stoneId != 4 || removal.sequence != 2 || removal.removalReason != RemovalReason::Health ||
        contact.tick != 1 || removal.tick != 1 || contact.stage != 1 || removal.round != 1 ||
        removal.action != contact.action) {
        return false;
    }
    if (!restartBattleRound(battle) || !battle.events.empty() || !launchStone(battle, 1, 0, 1, true)) {
        return false;
    }
    stepBattleMotion(battle);
    if (battle.events.size() != first.size()) {
        return false;
    }
    for (std::size_t i = 0; i < first.size(); ++i) {
        auto replay = battle.events[i];
        replay.sequence -= first.size();
        if (replay != first[i]) {
            return false;
        }
    }

    // Exercise the same health-removal path with a boss so the burst carries the cause.
    if (!restartBattleRound(battle) || !launchStone(battle, 1, 0, 1, true)) {
        return false;
    }
    battle.stones[3].boss = true;
    battle.stones[3].radius = 38;
    battle.stones[3].position = {364, 300};
    stepBattleTick(battle);
    if (battle.events.size() != 3 || battle.events[1].kind != BattleEventKind::Removed ||
        battle.events[2].kind != BattleEventKind::BossBurst ||
        battle.events[2].removalReason != RemovalReason::Health ||
        battle.events[2].position != battle.events[1].position || battle.events[2].tick != battle.events[1].tick) {
        return false;
    }

    for (std::size_t i = 0; i < battleEventCapacity; ++i) {
        battle.recordEvent(BattleEventKind::Contact, battle.stones.front());
    }
    return battle.events.size() == battleEventCapacity &&
        battle.events.back().sequence - battle.events.front().sequence == battleEventCapacity - 1;
}

altang::BattleState materialBattle(altang::StoneMaterial material, int level) {
    altang::BattleState battle{};
    altang::startFirstBattle(altang::Team::Player, placement, battle, 493827156);
    battle.stones.front().material = material;
    battle.playerGrowth.materialLevels[static_cast<std::size_t>(material)] = level;
    return battle;
}

void placeForImpact(altang::BattleState& battle, std::size_t target, double x = 340, double speed = 120) {
    battle.stones[0].position = {300, 300};
    battle.stones[0].velocity = {speed, 0};
    battle.stones[target].position = {x, 300};
    battle.launchedStoneId = 1;
    battle.phase = altang::BattlePhase::Moving;
    altang::stepBattleMotion(battle);
}

bool checkContactEffects() {
    using altang::StoneMaterial;
    auto fire = materialBattle(StoneMaterial::Fire, 0);
    placeForImpact(fire, 3);
    if (!near(fire.stones[3].hp, 52.4) || fire.materialBattle.fireHits.size() != 1 ||
        fire.events.back().kind != altang::BattleEventKind::Contact) {
        return false;
    }
    placeForImpact(fire, 3);
    if (!near(fire.stones[3].hp, 52.4) || fire.materialBattle.fireHits.size() != 1) {
        return false;
    }
    for (auto& stone : fire.stones) {
        stone.position = stone.id == 4 ? altang::Position{430, 300} : stone.position;
        stone.velocity = {};
    }
    fire.stones[2].velocity = {300, 0};
    altang::stepBattleMotion(fire);
    if (!near(fire.stones[3].hp, 52.4) || fire.ignitionTicks != 0) {
        return false;
    }
    fire.stones[2].velocity = {};
    altang::stepBattleMotion(fire);
    if (!near(fire.stones[3].hp, 44.4) || !fire.materialBattle.fireHits.empty() ||
        fire.ignitionTicks == 0 || fire.events.back().kind != altang::BattleEventKind::FireIgnition ||
        fire.events.back().position != fire.stones[3].position ||
        fire.events.back().otherPosition != fire.stones.front().position ||
        altang::finishBattleAction(fire)) {
        return false;
    }
    const auto pending = fire.ignitionTicks;
    for (std::size_t i = 1; i < pending; ++i) {
        altang::stepBattleTick(fire);
        if (fire.phase != altang::BattlePhase::MotionSettled || !near(fire.stones[3].hp, 44.4)) {
            return false;
        }
    }
    altang::stepBattleTick(fire);
    if (fire.ignitionTicks != 0 || fire.phase == altang::BattlePhase::MotionSettled) {
        return false;
    }
    auto rock = materialBattle(StoneMaterial::None, 0);
    rock.stones[3].material = StoneMaterial::Rock;
    rock.enemyMaterialLevels[static_cast<std::size_t>(StoneMaterial::Rock)] = 2;
    placeForImpact(rock, 3);
    if (!near(rock.stones[0].hp, 96.48) || rock.stones[3].rockGrowth != 5) {
        return false;
    }
    auto glass = materialBattle(StoneMaterial::Glass, 2);
    placeForImpact(glass, 3);
    if (!near(glass.stones[3].hp, 52.4) || glass.stones[3].corrosionTier != 2) {
        return false;
    }
    glass.contactedStoneIds.clear();
    glass.materialContacts.clear();
    glass.stones[3].velocity = {};
    placeForImpact(glass, 3);
    if (!near(glass.stones[3].hp, 52.4 - 17.6 * 1.35 * 1.15)) {
        return false;
    }
    auto water = materialBattle(StoneMaterial::Water, 3);
    water.stones[1].hp = 70;
    placeForImpact(water, 1);
    if (water.stones[1].hp != 70 || water.materialBattle.waterHeals.size() != 1) {
        return false;
    }
    for (auto& stone : water.stones) stone.velocity = {};
    water.stones[2].velocity = {300,0};
    altang::stepBattleMotion(water);
    if (water.stones[1].hp != 70 || water.materialBattle.waterHeals.size() != 1) {
        return false;
    }
    water.stones[2].velocity = {};
    altang::stepBattleMotion(water);
    if (water.stones[1].hp != 88 || !water.materialBattle.waterHeals.empty() ||
        water.events.back().kind != altang::BattleEventKind::WaterHeal || water.events.back().amount != 18) {
        return false;
    }
    auto ice = materialBattle(StoneMaterial::Ice, 3);
    placeForImpact(ice, 1);
    if (ice.stones[1].iceContact != 12) {
        return false;
    }
    auto electric = materialBattle(StoneMaterial::Electric, 1);
    electric.stones[4].position = {380, 300};
    electric.stones[3].velocity = {10, 0};
    placeForImpact(electric, 3);
    if (!(electric.stones[3].shock && electric.stones[3].shock->relayAction == electric.materialBattle.action &&
        electric.stones[4].shock && electric.stones[4].shock->relayAction == 0 &&
        electric.stones[4].shock->transmitted &&
        electric.stones[4].shock->sourceStoneId == electric.stones[0].id)) {
        return false;
    }

    auto defender = materialBattle(StoneMaterial::None, 0);
    defender.stones[3].material = StoneMaterial::Electric;
    defender.enemyMaterialLevels[static_cast<std::size_t>(StoneMaterial::Electric)] = 1;
    placeForImpact(defender,3);
    if (defender.stones[0].shock) return false;

    auto carrier = materialBattle(StoneMaterial::None, 0);
    carrier.stones[3].position = {340,300};
    carrier.stones[3].shock = altang::ShockState{carrier.stones[0].id,carrier.materialBattle.action,false};
    carrier.stones[4].position = {380,300};
    carrier.stones[4].velocity = {-120,0};
    carrier.phase = altang::BattlePhase::Moving;
    carrier.launchedStoneId = 1;
    altang::stepBattleMotion(carrier);
    if (carrier.stones[4].shock) return false;

    auto field = materialBattle(StoneMaterial::Electric, 3);
    field.stones[1].material = StoneMaterial::Electric;
    field.stones[2].material = StoneMaterial::Electric;
    field.stones[0].position = {480,380};
    field.stones[1].position = {400,241};
    field.stones[2].position = {560,241};
    field.stones[3].position = {480,287};
    for (int tick=0;tick<60;++tick) altang::stepBattleTick(field);
    if (field.stones[3].hp != 70) return false;
    field.stones[1].position = {300,241};
    field.stones[2].position = {660,241};
    field.stones[3].position = {480,241};
    altang::stepBattleTick(field);
    if (field.stones[3].hp != 68) return false;
    for (int tick=0;tick<120;++tick) altang::stepBattleTick(field);
    if (field.stones[3].hp != 68) return false;
    field.stones[3].position = {480,287};
    altang::stepBattleTick(field);
    field.stones[3].position = {480,241};
    altang::stepBattleTick(field);
    if (field.stones[3].hp != 68) return false;

    field.launchedStoneId = 1;
    field.phase = altang::BattlePhase::MotionSettled;
    if (!altang::finishBattleAction(field)) return false;
    altang::stepBattleTick(field);
    return field.stones[3].hp == 66;
}

bool checkAreaAndActiveEffects() {
    using namespace altang;
    auto fire = materialBattle(StoneMaterial::Fire, 2);
    placeForImpact(fire, 3, 380, 0);
    auto water = materialBattle(StoneMaterial::Water, 2);
    placeForImpact(water, 3, 380, 0);
    if (fire.stones[3].hp != 52 || fire.phase != BattlePhase::MotionSettled ||
        !near(water.stones[3].velocity.x, 180) || water.phase != BattlePhase::Moving) {
        return false;
    }
    auto ice = materialBattle(StoneMaterial::Ice, 2);
    placeForImpact(ice, 3, 380, 0);
    ice.materialBattle.iceTicks = 59;
    if (!ice.stones[0].iceZone || !finishBattleAction(ice)) {
        return false;
    }
    stepBattleTick(ice);
    if (ice.stones[3].hp != 69 || !restartBattleRound(ice) || ice.stones[0].iceZone ||
        ice.materialBattle.iceTicks != 0) {
        return false;
    }
    auto electric = materialBattle(StoneMaterial::Electric, 2);
    electric.stones[0].position = {300, 300};
    electric.stones[1].position = {430, 300};
    electric.stones[1].material = StoneMaterial::Electric;
    electric.stones[3].position = {360, 300};
    for (int i = 0; i < 60; ++i) {
        stepBattleTick(electric);
    }
    if (electric.stones[3].hp != 70) {
        return false;
    }
    electric.playerGrowth.materialLevels[static_cast<std::size_t>(StoneMaterial::Electric)] = 3;
    for (int i = 0; i < 60; ++i) {
        stepBattleTick(electric);
    }
    if (electric.stones[3].hp != 68) {
        return false;
    }
    auto active = materialBattle(StoneMaterial::None, 0);
    active.playerGrowth.activeCharges = {1, 1, 1};
    if (useBattleActive(active, ActiveItem::Heal, 1) || useBattleActive(active, ActiveItem::Push, 2)) {
        return false;
    }
    active.stones[0].hp = 85;
    return useBattleActive(active, ActiveItem::Heal, 1) && active.stones[0].hp == 100 &&
        !useBattleActive(active, ActiveItem::Push, 1) && active.playerGrowth.activeCharges == std::array{0, 1, 1};
}

bool checkShockDuration(int level) {
    using altang::BattlePhase;
    using altang::StoneMaterial;
    using altang::Team;
    auto battle = materialBattle(StoneMaterial::Electric, level);
    battle.settings.noise = false;
    const auto sourceId = battle.stones.front().id;
    const auto startingStones = battle.stones;
    battle.stones[4].position = {380, 300};
    battle.stones[3].velocity = {10, 0};
    placeForImpact(battle, 3);
    const auto& direct = battle.stones[3];
    const auto& relayed = battle.stones[4];
    if (!direct.shock || direct.shock->transmitted || direct.shock->sourceStoneId != sourceId ||
        relayed.shock.has_value() != (level >= 1)) return false;
    if (relayed.shock && (!relayed.shock->transmitted || relayed.shock->sourceStoneId != sourceId)) return false;
    for (std::size_t i = 0; i < battle.stones.size(); ++i) {
        battle.stones[i].position = startingStones[i].position;
        battle.stones[i].velocity = {};
    }
    double directHp = direct.hp;
    double relayedHp = relayed.hp;
    const auto matchHealth = [&] { return near(direct.hp, directHp) && near(relayed.hp, relayedHp); };
    const auto turnCount = battle.actionQueue.size();
    for (std::size_t turn = 0; turn < turnCount; ++turn) {
        if (turn != 0 && battle.currentTurn == Team::Player) {
            for (int tick = 0; tick < 240; ++tick) stepBattleTick(battle);
            if (!matchHealth()) return false;
        }
        const auto actorId = battle.actionQueue[battle.actionIndex].stoneId;
        if (turn != 0 && !launchStone(battle, actorId, 90.0, .001)) return false;
        for (int tick = 0; tick < 120 && battle.phase == BattlePhase::Moving; ++tick) stepBattleMotion(battle);
        --directHp;
        if (level >= 1) --relayedHp;
        if (battle.phase != BattlePhase::MotionSettled || !matchHealth()) return false;
        if (!finishBattleAction(battle)) return false;
        const bool sourceReturned = battle.actionQueue[battle.actionIndex].stoneId == sourceId;
        if (sourceReturned != (turn + 1 == turnCount) || direct.shock.has_value() == sourceReturned ||
            relayed.shock.has_value() != (level >= 1 && !sourceReturned)) return false;
    }
    if (!launchStone(battle, sourceId, 90.0, .001)) return false;
    for (int tick = 0; tick < 120 && battle.phase == BattlePhase::Moving; ++tick) stepBattleMotion(battle);
    return battle.phase == BattlePhase::MotionSettled && matchHealth();
}

}

int main() {
    if (!checkBoss()) {
        std::cerr << "Boss stats, response queue, summoning, replay, or rewards differ.\n";
        return 1;
    }
    if (!checkCollisionEvents()) {
        std::cerr << "Collision event positions, ordering, or deterministic replay differ.\n";
        return 1;
    }
    if (!checkContactEffects()) {
        std::cerr << "Material contact effects differ.\n";
        return 1;
    }
    if (!checkShockDuration(0) || !checkShockDuration(1)) {
        std::cerr << "Direct or relayed shock damage or source-turn expiry differs.\n";
        return 1;
    }
    if (!checkAreaAndActiveEffects()) {
        std::cerr << "Area, timed effect, or active charge differs.\n";
        return 1;
    }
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
