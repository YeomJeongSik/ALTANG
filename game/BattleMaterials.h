#pragma once
#include "game/Alkkagi.h"
#include <array>
#include <utility>

namespace altang::materials {
inline constexpr double firePillarRadius = 90.0;
inline constexpr double waterWaveRadius = 100.0;

struct MagneticField {
    Team team;
    std::array<std::size_t,2> stoneIds;
    std::array<Position,2> points;
};

struct StoneContact {
    std::size_t first,second;
    bool firstApproaching,secondApproaching;
    bool directDamage{};
};

std::vector<MagneticField> magneticFields(const BattleState& battle);
enum class DamageKind { Basic, Fire, Other };
struct Damage {
    std::size_t source;
    std::size_t target;
    double amount;
    DamageKind kind = DamageKind::Other;
};

int level(const BattleState& battle, const StoneState& stone);
double mass(const BattleState& battle, const StoneState& stone);
double segmentDistance(Position point, Position from, Position to);
void resetStone(StoneState& stone);
void appendTrail(BattleState& battle, const StoneState& stone, Position previous);
void resolveContacts(BattleState& battle, const std::vector<StoneContact>& contacts,
                     std::vector<Damage>& damage);
void stepTimedEffects(BattleState& battle);
void applyEndAbility(BattleState& battle);
bool settleFireHits(BattleState& battle);
void settleShock(BattleState& battle);
void settleWaterHeals(BattleState& battle);
void finishAction(BattleState& battle, StoneState* actor);
void clearStage(BattleState& battle);
}
