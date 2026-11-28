#pragma once
#include "game/Alkkagi.h"
#include <utility>

namespace altang::materials {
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
void resolveContacts(BattleState& battle, const std::vector<std::pair<std::size_t, std::size_t>>& contacts,
                     std::vector<Damage>& damage);
void stepTimedEffects(BattleState& battle);
void applyEndAbility(BattleState& battle);
void finishAction(BattleState& battle, StoneState* actor);
void clearStage(BattleState& battle);
}
