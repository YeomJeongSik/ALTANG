#include "game/Alkkagi.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace altang {
namespace {

constexpr std::size_t startingPlayerStones = 3;
constexpr double maxLaunchSpeed = 720.0;
constexpr double damping = 1.4;
constexpr double stopSpeed = 6.0;
constexpr double stopDelaySeconds = 0.2;

double nextRandom(std::uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<double>(state) / 4294967296.0;
}

bool isTeam(Team team) {
    return team == Team::Player || team == Team::Enemy;
}

}

bool isOutsideBattlefield(Position center) {
    return !std::isfinite(center.x) || !std::isfinite(center.y) ||
        center.x < board::left || center.x > board::right ||
        center.y < board::top || center.y > board::bottom;
}

bool startFirstBattle(Team firstTeam, const std::vector<StoneSetup>& placement, BattleState& result, std::uint32_t seed) {
    if (!isTeam(firstTeam)) {
        return false;
    }

    BattleState battle{firstTeam, BattlePhase::AwaitingAction, {}, seed == 0 ? defaultBattleSeed : seed};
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

bool launchStone(BattleState& battle, std::size_t stoneId, double angleDegrees, double power, bool perfect) {
    if (battle.phase != BattlePhase::AwaitingAction ||
        !std::isfinite(angleDegrees) || angleDegrees < 0.0 || angleDegrees >= 360.0 ||
        !std::isfinite(power) || power <= 0.0 || power > 1.0) {
        return false;
    }

    const auto stone = std::find_if(battle.stones.begin(), battle.stones.end(), [stoneId](const StoneState& candidate) {
        return candidate.id == stoneId;
    });
    if (stone == battle.stones.end() || stone->team != battle.currentTurn || stone->hp <= 0.0) {
        return false;
    }

    // The reference battle uses the standard player and medium enemy aim errors.
    const double angleError = stone->team == Team::Player ? 6.0 : 7.0;
    const double powerError = stone->team == Team::Player ? 0.08 : 0.10;
    const double angleOffset = (nextRandom(battle.rngState) * 2.0 - 1.0) * angleError;
    const double powerOffset = (nextRandom(battle.rngState) * 2.0 - 1.0) * powerError;
    const double angle = std::fmod(angleDegrees + angleOffset + 360.0, 360.0);
    const double radians = angle * std::numbers::pi / 180.0;
    const double finalPower = perfect ? 1.0 : std::clamp(power + powerOffset, 0.0, 1.0);
    const double speed = maxLaunchSpeed * finalPower;

    stone->velocity = {std::cos(radians) * speed, std::sin(radians) * speed};
    for (auto& current : battle.stones) {
        current.stillSeconds = 0.0;
    }
    battle.phase = BattlePhase::Moving;
    return true;
}

void stepBattleMotion(BattleState& battle) {
    if (battle.phase != BattlePhase::Moving) {
        return;
    }

    const double dampingFactor = std::exp(-damping * motionStepSeconds);
    bool anyMoving = false;
    for (auto& stone : battle.stones) {
        stone.position.x += stone.velocity.x * motionStepSeconds;
        stone.position.y += stone.velocity.y * motionStepSeconds;
        stone.velocity.x *= dampingFactor;
        stone.velocity.y *= dampingFactor;

        if (std::hypot(stone.velocity.x, stone.velocity.y) < stopSpeed) {
            stone.stillSeconds += motionStepSeconds;
            if (stone.stillSeconds >= stopDelaySeconds) {
                stone.velocity = {};
            }
        } else {
            stone.stillSeconds = 0.0;
        }
        anyMoving = anyMoving || stone.velocity.x != 0.0 || stone.velocity.y != 0.0;
    }

    if (!anyMoving) {
        battle.phase = BattlePhase::MotionSettled;
    }
}

}
