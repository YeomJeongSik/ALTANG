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
constexpr double restitution = 0.85;
constexpr double maxCollisionSpeed = 1000.0;
constexpr int separationPasses = 4;
constexpr double overlapTolerance = 0.001;

struct CollisionChange {
    Position displacement{};
    Position velocity{};
    double damage = 0.0;
};

double nextRandom(std::uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<double>(state) / 4294967296.0;
}

bool isTeam(Team team) {
    return team == Team::Player || team == Team::Enemy;
}

bool hasBothTeams(const std::vector<StoneState>& stones) {
    bool hasPlayer = false;
    bool hasEnemy = false;
    for (const auto& stone : stones) {
        hasPlayer = hasPlayer || stone.team == Team::Player;
        hasEnemy = hasEnemy || stone.team == Team::Enemy;
    }
    return hasPlayer && hasEnemy;
}

void resolveFieldOuts(std::vector<StoneState>& stones) {
    if (hasBothTeams(stones)) {
        std::erase_if(stones, [](const StoneState& stone) { return isOutsideBattlefield(stone.position); });
        if (hasBothTeams(stones)) {
            return;
        }
    }

    // Once one team is gone, keep the survivors on the board.
    for (auto& stone : stones) {
        if (stone.position.x < board::left || stone.position.x > board::right) {
            stone.position.x = std::clamp(stone.position.x, board::left, board::right);
            stone.velocity.x = 0.0;
        }
        if (stone.position.y < board::top || stone.position.y > board::bottom) {
            stone.position.y = std::clamp(stone.position.y, board::top, board::bottom);
            stone.velocity.y = 0.0;
        }
    }
}

Position contactNormal(Position offset, double distance) {
    return distance == 0.0 ? Position{1.0, 0.0} : Position{offset.x / distance, offset.y / distance};
}

void separateStones(std::vector<StoneState>& stones) {
    for (int pass = 0; pass < separationPasses; ++pass) {
        for (std::size_t i = 0; i < stones.size(); ++i) {
            for (std::size_t j = i + 1; j < stones.size(); ++j) {
                auto& a = stones[i];
                auto& b = stones[j];
                const Position offset{b.position.x - a.position.x, b.position.y - a.position.y};
                const double distance = std::hypot(offset.x, offset.y);
                const double overlap = a.radius + b.radius - distance;
                if (overlap <= overlapTolerance) {
                    continue;
                }

                const Position normal = contactNormal(offset, distance);
                const Position displacement{normal.x * overlap / 2.0, normal.y * overlap / 2.0};
                a.position.x -= displacement.x;
                a.position.y -= displacement.y;
                b.position.x += displacement.x;
                b.position.y += displacement.y;
            }
        }
    }
}

void resolveCollisions(BattleState& battle) {
    auto& stones = battle.stones;
    std::vector<CollisionChange> changes(stones.size());
    // Read positions and velocities before applying any pair's result.
    for (std::size_t i = 0; i < stones.size(); ++i) {
        for (std::size_t j = i + 1; j < stones.size(); ++j) {
            const auto& a = stones[i];
            const auto& b = stones[j];
            const Position offset{b.position.x - a.position.x, b.position.y - a.position.y};
            const double distance = std::hypot(offset.x, offset.y);
            const double overlap = a.radius + b.radius - distance;
            if (overlap < 0.0) {
                continue;
            }

            const Position normal = contactNormal(offset, distance);
            const Position displacement{normal.x * overlap / 2.0, normal.y * overlap / 2.0};
            changes[i].displacement.x -= displacement.x;
            changes[i].displacement.y -= displacement.y;
            changes[j].displacement.x += displacement.x;
            changes[j].displacement.y += displacement.y;

            const double closingSpeed = (a.velocity.x - b.velocity.x) * normal.x +
                (a.velocity.y - b.velocity.y) * normal.y;
            if (closingSpeed <= 0.0) {
                continue;
            }

            const double impulse = (1.0 + restitution) * closingSpeed / 2.0;
            changes[i].velocity.x -= impulse * normal.x;
            changes[i].velocity.y -= impulse * normal.y;
            changes[j].velocity.x += impulse * normal.x;
            changes[j].velocity.y += impulse * normal.y;

            if (a.team == b.team || (a.id != battle.launchedStoneId && b.id != battle.launchedStoneId)) {
                continue;
            }

            const std::size_t targetIndex = a.id == battle.launchedStoneId ? j : i;
            const std::size_t targetId = stones[targetIndex].id;
            auto& damagedIds = battle.damagedStoneIds;
            if (std::find(damagedIds.begin(), damagedIds.end(), targetId) == damagedIds.end()) {
                changes[targetIndex].damage += std::min(8.0 + closingSpeed * 0.08, 80.0);
                damagedIds.push_back(targetId);
            }
        }
    }

    for (std::size_t i = 0; i < stones.size(); ++i) {
        auto& stone = stones[i];
        const auto& change = changes[i];
        stone.position.x += change.displacement.x;
        stone.position.y += change.displacement.y;
        stone.velocity.x += change.velocity.x;
        stone.velocity.y += change.velocity.y;
        const double speed = std::hypot(stone.velocity.x, stone.velocity.y);
        if (speed > maxCollisionSpeed) {
            stone.velocity.x *= maxCollisionSpeed / speed;
            stone.velocity.y *= maxCollisionSpeed / speed;
        }
    }
    separateStones(stones);

    for (std::size_t i = 0; i < stones.size(); ++i) {
        stones[i].hp -= changes[i].damage;
    }
    std::erase_if(stones, [](const StoneState& stone) { return stone.hp <= 0.0; });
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
    battle.launchedStoneId = stoneId;
    battle.damagedStoneIds.clear();
    battle.phase = BattlePhase::Moving;
    return true;
}

void stepBattleMotion(BattleState& battle) {
    if (battle.phase != BattlePhase::Moving) {
        return;
    }

    for (auto& stone : battle.stones) {
        stone.position.x += stone.velocity.x * motionStepSeconds;
        stone.position.y += stone.velocity.y * motionStepSeconds;
    }

    resolveFieldOuts(battle.stones);
    resolveCollisions(battle);
    resolveFieldOuts(battle.stones);

    const double dampingFactor = std::exp(-damping * motionStepSeconds);
    bool anyMoving = false;
    for (auto& stone : battle.stones) {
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
