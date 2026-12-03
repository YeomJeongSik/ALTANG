#include "game/Alkkagi.h"
#include "game/BattleMaterials.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

namespace {

const std::vector<altang::StoneSetup> placement{
    {altang::Team::Player, {160, 440}, 100},
    {altang::Team::Player, {480, 440}, 100},
    {altang::Team::Player, {800, 440}, 50},
    {altang::Team::Enemy, {480, 160}, 100},
};

constexpr std::uint32_t seed = 123456789;
constexpr std::uint32_t afterShot = 2238813396;

bool near(double actual, double expected) {
    return std::abs(actual - expected) < 1e-9;
}

void advanceTicks(altang::BattleState& battle, std::size_t ticks) {
    for (std::size_t i = 0; i < ticks; ++i) {
        altang::stepBattleTick(battle);
    }
}

bool checkPlayerCommands() {
    altang::BattleState battle{};
    if (altang::applyBattleCommand(battle, altang::BattleCommand::Pause) ||
        !altang::startFirstBattle(altang::Team::Player, placement, battle, seed) ||
        !near(altang::getBattlePowerGauge(battle).power, 0.3384615384615385) ||
        battle.aimAngleDegrees != 270.0 ||
        altang::applyBattleCommand(battle, altang::BattleCommand::Aim, 2, 90.0) ||
        altang::applyBattleCommand(battle, altang::BattleCommand::Aim, 1, 360.0) ||
        altang::applyBattleCommand(battle, altang::BattleCommand::Aim, 1, std::numeric_limits<double>::quiet_NaN()) ||
        altang::applyBattleCommand(battle, altang::BattleCommand::Resume) || battle.rngState != seed ||
        !altang::applyBattleCommand(battle, altang::BattleCommand::Aim, 1, 90.0) || !battle.aiming ||
        altang::applyBattleCommand(battle, altang::BattleCommand::CancelAim, 2)) {
        return false;
    }
    advanceTicks(battle, 36);
    const auto gauge = altang::getBattlePowerGauge(battle);
    if (!near(gauge.marker, 0.030153689607045786) || !near(gauge.center, 0.6666710699058807) ||
        !near(gauge.power, 0.12843479954025416) ||
        !altang::applyBattleCommand(battle, altang::BattleCommand::CancelAim, 1) || battle.aiming ||
        battle.aimAngleDegrees != 90.0 ||
        !altang::applyBattleCommand(battle, altang::BattleCommand::Aim, 1, 90.0) ||
        !altang::applyBattleCommand(battle, altang::BattleCommand::Pause) || battle.aiming ||
        altang::applyBattleCommand(battle, altang::BattleCommand::Pause)) {
        return false;
    }

    advanceTicks(battle, 120);
    if (battle.actionTicks != 36 || battle.rngState != seed ||
        altang::getBattlePowerGauge(battle).power != gauge.power ||
        altang::applyBattleCommand(battle, altang::BattleCommand::Fire, 1) ||
        altang::launchStone(battle, 1, 90, 0.3) ||
        !altang::applyBattleCommand(battle, altang::BattleCommand::Resume)) {
        return false;
    }

    advanceTicks(battle, 24);
    if (battle.actionTicks != 60 || !near(altang::getBattlePowerGauge(battle).power, 0.1) ||
        !altang::applyBattleCommand(battle, altang::BattleCommand::Fire, 1) ||
        battle.phase != altang::BattlePhase::Moving || battle.rngState != afterShot ||
        !near(battle.stones.front().velocity.x, -2.059964847822064) ||
        !near(battle.stones.front().velocity.y, 74.42115045373593) ||
        altang::applyBattleCommand(battle, altang::BattleCommand::Fire, 1) ||
        battle.rngState != afterShot) {
        return false;
    }

    const auto beforePause = battle.stones.front().position;
    if (!altang::applyBattleCommand(battle, altang::BattleCommand::Pause)) {
        return false;
    }
    advanceTicks(battle, 120);
    const auto afterPause = battle.stones.front().position;
    if (beforePause.x != afterPause.x || beforePause.y != afterPause.y ||
        !altang::applyBattleCommand(battle, altang::BattleCommand::Resume)) {
        return false;
    }
    for (int tick = 0; tick < 600 && battle.phase == altang::BattlePhase::Moving; ++tick) {
        altang::stepBattleTick(battle);
    }
    return battle.phase == altang::BattlePhase::AwaitingAction && battle.actionIndex == 1 &&
        battle.currentTurn == altang::Team::Enemy && battle.actionTicks == 0;
}

bool checkPerfectShot() {
    altang::BattleState battle{};
    if (!altang::startFirstBattle(altang::Team::Player, placement, battle, seed)) {
        return false;
    }
    advanceTicks(battle, 170);
    if (altang::getBattlePowerGauge(battle).power != 1.0 ||
        !altang::applyBattleCommand(battle, altang::BattleCommand::Fire, 1) || battle.rngState != afterShot) {
        return false;
    }
    const auto velocity = battle.stones.front().velocity;
    return near(std::hypot(velocity.x, velocity.y), 720.0) && altang::restartBattleRound(battle) &&
        !battle.paused && !battle.aiming && battle.actionTicks == 0 && battle.rngState == seed &&
        near(altang::getBattlePowerGauge(battle).power, 0.3384615384615385);
}

bool checkEnemyShot(const std::vector<altang::StoneSetup>& setup, std::size_t target, double angle, double power, double vx, double vy) {
    altang::BattleState battle{};
    if (!altang::startFirstBattle(altang::Team::Enemy, setup, battle, seed) ||
        battle.enemyTargetId != target || !near(battle.aimAngleDegrees, angle) || !near(battle.enemyPower, power) ||
        altang::applyBattleCommand(battle, altang::BattleCommand::Aim, 4, 90) ||
        altang::applyBattleCommand(battle, altang::BattleCommand::Fire, 4)) {
        return false;
    }

    advanceTicks(battle, 59);
    if (battle.phase != altang::BattlePhase::AwaitingAction || battle.rngState != seed ||
        !altang::applyBattleCommand(battle, altang::BattleCommand::Pause)) {
        return false;
    }
    advanceTicks(battle, 120);
    if (battle.actionTicks != 59 || battle.rngState != seed ||
        !altang::applyBattleCommand(battle, altang::BattleCommand::Resume)) {
        return false;
    }
    altang::stepBattleTick(battle);
    return battle.phase == altang::BattlePhase::Moving && battle.launchedStoneId == 4 &&
        battle.rngState == afterShot && near(battle.stones[3].velocity.x, vx) &&
        near(battle.stones[3].velocity.y, vy);
}

}

int main() {
    altang::BattleDamageStatistics observed;
    observed.applied(10,40,{10,30});
    if(std::abs(observed.player-2.5)>1e-9||std::abs(observed.enemy-7.5)>1e-9)return 1;
    observed.applied(-1,20,{20,0});
    if(observed.player!=2.5||observed.enemy!=7.5)return 1;
    auto restored=observed;restored.stagePlayer=restored.stageEnemy=0;
    if(restored.player!=2.5||restored.enemy!=7.5)return 1;
    {
        altang::BattleState battle{};
        if(!altang::startFirstBattle(altang::Team::Player,placement,battle,seed))return 1;
        battle.stones[3].hp=10; battle.stones[3].material=altang::StoneMaterial::Rock;
        battle.enemyMaterialLevels[static_cast<std::size_t>(altang::StoneMaterial::Rock)]=1;
        std::vector<altang::materials::Damage> hits{{0,3,40,altang::materials::DamageKind::Basic}};
        altang::materials::resolveContacts(battle,{},hits);
        if(!near(battle.damage.player,10)||!near(battle.damage.enemy,8))return 1;
        if(!altang::restartBattleRound(battle)||battle.damage.player!=0||battle.damage.enemy!=0)return 1;
        battle.stones[0].material=altang::StoneMaterial::Water; battle.stones[1].hp=50;
        hits={{0,1,5,altang::materials::DamageKind::Basic}};
        altang::materials::resolveContacts(battle,{{0,1}},hits);
        if(!near(battle.damage.player,5)||!near(battle.stones[1].hp,55))return 1;
    }
    if (!checkPlayerCommands() || !checkPerfectShot()) {
        std::cerr << "Player commands, pause/resume, or the timed launch did not match the reference.\n";
        return 1;
    }

    auto occluded = placement;
    occluded.push_back({altang::Team::Enemy, {640, 300}, 100});
    auto allBlocked = occluded;
    allBlocked.push_back({altang::Team::Enemy, {320, 300}, 100});
    allBlocked.push_back({altang::Team::Enemy, {480, 300}, 100});
    if (!checkEnemyShot(placement, 3, 41.18592516570965, 0.8851224521015838, 468.0502108370098, 437.0096363132879) ||
        !checkEnemyShot(occluded, 1, 138.81407483429035, 0.8851224521015838, -495.27285335967576, 405.8980448588124) ||
        !checkEnemyShot(allBlocked, 2, 90, 0.6027777777777777, -14.108050660193202, 436.83431018648247)) {
        std::cerr << "Enemy target, waiting time, or launch velocity did not match the reference.\n";
        return 1;
    }
}
