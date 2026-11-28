#include "game/Alkkagi.h"
#include "game/BattleProgression.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <tuple>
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
constexpr std::size_t enemyWaitTicks = 60;

struct CollisionChange {
    Position displacement{};
    Position velocity{};
    double damage = 0.0;
};


bool isTeam(Team team) {
    return team == Team::Player || team == Team::Enemy;
}

bool hasLivingStone(const std::vector<StoneState>& stones, Team team) {
    return std::any_of(stones.begin(), stones.end(), [team](const StoneState& stone) {
        return stone.team == team && stone.hp > 0.0;
    });
}

bool hasBothTeams(const std::vector<StoneState>& stones) {
    return hasLivingStone(stones, Team::Player) && hasLivingStone(stones, Team::Enemy);
}

bool hasLivingStone(const std::vector<StoneState>& stones, std::size_t id) {
    return std::any_of(stones.begin(), stones.end(), [id](const StoneState& stone) {
        return stone.id == id && stone.hp > 0.0;
    });
}

void rebuildPendingActions(BattleState& battle, Team firstSide) {
    battle.actionQueue.resize(battle.actionIndex);
    std::vector<ActionSlot> first;
    std::vector<ActionSlot> second;
    for (const auto& stone : battle.stones) {
        const bool alreadyActed = std::any_of(battle.actionQueue.begin(), battle.actionQueue.end(),
            [&stone](const ActionSlot& slot) { return slot.stoneId == stone.id; });
        if (stone.hp > 0.0 && !alreadyActed) {
            auto& side = stone.team == firstSide ? first : second;
            side.push_back({stone.id, stone.team});
        }
    }

    for (std::size_t index = 0; index < std::max(first.size(), second.size()); ++index) {
        if (index < first.size()) {
            battle.actionQueue.push_back(first[index]);
        }
        if (index < second.size()) {
            battle.actionQueue.push_back(second[index]);
        }
    }
}

const StoneState* activeStone(const BattleState& battle) {
    if (battle.actionIndex >= battle.actionQueue.size()) {
        return nullptr;
    }
    const auto id = battle.actionQueue[battle.actionIndex].stoneId;
    const auto stone = std::find_if(battle.stones.begin(), battle.stones.end(), [id](const StoneState& candidate) {
        return candidate.id == id && candidate.hp > 0.0;
    });
    return stone == battle.stones.end() ? nullptr : &*stone;
}

double segmentDistance(Position point, Position from, Position to) {
    const Position offset{to.x - from.x, to.y - from.y};
    const Position relative{point.x - from.x, point.y - from.y};
    const double lengthSquared = offset.x * offset.x + offset.y * offset.y;
    const double progress = lengthSquared == 0.0 ? 0.0 :
        std::clamp((relative.x * offset.x + relative.y * offset.y) / lengthSquared, 0.0, 1.0);
    return std::hypot(relative.x - progress * offset.x, relative.y - progress * offset.y);
}

void planEnemyShot(BattleState& battle, const StoneState& attacker) {
    const StoneState* target = nullptr;
    std::tuple<bool, double, double, std::size_t> bestRank{};
    for (const auto& stone : battle.stones) {
        if (stone.team != Team::Player || stone.hp <= 0.0) {
            continue;
        }
        const bool blocked = std::any_of(battle.stones.begin(), battle.stones.end(), [&](const StoneState& other) {
            return other.id != attacker.id && other.id != stone.id && other.hp > 0.0 &&
                segmentDistance(other.position, attacker.position, stone.position) <= other.radius + attacker.radius;
        });
        const double distance = std::hypot(stone.position.x - attacker.position.x,
                                           stone.position.y - attacker.position.y);
        const double edge = std::min({stone.position.x - board::left, board::right - stone.position.x,
                                      stone.position.y - board::top, board::bottom - stone.position.y});
        const auto rank = blocked ? std::tuple{true, distance, 0.0, stone.id} :
            std::tuple{false, edge, stone.hp, stone.id};
        if (!target || rank < bestRank) {
            target = &stone;
            bestRank = rank;
        }
    }
    if (!target) {
        return;
    }

    const Position offset{target->position.x - attacker.position.x, target->position.y - attacker.position.y};
    battle.enemyTargetId = target->id;
    battle.aimAngleDegrees = std::fmod(std::atan2(offset.y, offset.x) * 180.0 / std::numbers::pi + 360.0, 360.0);
    const double distance = std::max(0.0, std::hypot(offset.x, offset.y) - attacker.radius - target->radius);
    battle.enemyPower = std::clamp(damping * (distance + 70.0) / maxLaunchSpeed, 0.25, 1.0);
}

void beginAction(BattleState& battle) {
    battle.currentTurn = battle.actionQueue[battle.actionIndex].team;
    battle.phase = BattlePhase::AwaitingAction;
    battle.paused = false;
    battle.aiming = false;
    battle.aimAngleDegrees = battle.currentTurn == Team::Player ? 270.0 : 90.0;
    battle.actionTicks = 0;
    battle.enemyTargetId = 0;
    battle.enemyPower = 0.0;
    if (battle.currentTurn == Team::Enemy) {
        if (const StoneState* attacker = activeStone(battle)) {
            planEnemyShot(battle, *attacker);
        }
    }
}

bool isTerminal(const BattleState& battle) {
    return battle.phase == BattlePhase::Won || battle.phase == BattlePhase::Lost;
}

void prepareRound(BattleState& battle) {
    battle.actionIndex = 0;
    rebuildPendingActions(battle, battle.firstTeam);
    beginAction(battle);
    battle.launchedStoneId = 0;
    battle.contactedStoneIds.clear();
    battle.attackerBeforeLaunch = {};
}

void beginRound(BattleState& battle) {
    ++battle.round;
    battle.roundStartStones = battle.stones;
    battle.roundStartRngState = battle.rngState;
    battle.roundStartGrowth = battle.playerGrowth;
    battle.roundStartNextStoneId = battle.nextStoneId;
    prepareRound(battle);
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

double inverseMass(const BattleState& battle, const StoneState& stone) {
    const double bonus = stone.team == Team::Player ? battle.playerGrowth.resistance : 0.0;
    const double resistance = std::clamp(stone.baseResistance + bonus, 0.0, 100.0);
    return 1.0 / (1.0 + resistance / 50.0);
}

double pushStrength(const BattleState& battle, const StoneState& stone) {
    const double bonus = stone.team == Team::Player ? battle.playerGrowth.push : 0.0;
    return std::clamp(stone.basePush + bonus, 0.0, 40.0);
}

void separateStones(BattleState& battle) {
    auto& stones = battle.stones;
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
                const double inverseA = inverseMass(battle, a);
                const double inverseB = inverseMass(battle, b);
                const double inverseSum = inverseA + inverseB;
                const double offsetA = overlap * inverseA / inverseSum;
                const double offsetB = overlap * inverseB / inverseSum;
                a.position.x -= normal.x * offsetA;
                a.position.y -= normal.y * offsetA;
                b.position.x += normal.x * offsetB;
                b.position.y += normal.y * offsetB;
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
            const double inverseA = inverseMass(battle, a);
            const double inverseB = inverseMass(battle, b);
            const double inverseSum = inverseA + inverseB;
            const double offsetA = overlap * inverseA / inverseSum;
            const double offsetB = overlap * inverseB / inverseSum;
            changes[i].displacement.x -= normal.x * offsetA;
            changes[i].displacement.y -= normal.y * offsetA;
            changes[j].displacement.x += normal.x * offsetB;
            changes[j].displacement.y += normal.y * offsetB;

            const double closingSpeed = (a.velocity.x - b.velocity.x) * normal.x +
                (a.velocity.y - b.velocity.y) * normal.y;
            if (closingSpeed <= 0.0) {
                continue;
            }

            double push = 0.0;
            if (a.id == battle.launchedStoneId || b.id == battle.launchedStoneId) {
                const bool aAttacked = a.id == battle.launchedStoneId;
                const std::size_t targetIndex = aAttacked ? j : i;
                const std::size_t targetId = stones[targetIndex].id;
                auto& contacts = battle.contactedStoneIds;
                if (std::find(contacts.begin(), contacts.end(), targetId) == contacts.end()) {
                    contacts.push_back(targetId);
                    push = pushStrength(battle, aAttacked ? a : b);
                    if (a.team != b.team) {
                        changes[targetIndex].damage += std::min(8.0 + closingSpeed * 0.08 + push * 0.5, 80.0);
                    }
                }
            }

            const double impulse = (1.0 + restitution) * closingSpeed / inverseSum * (1.0 + push / 40.0);
            changes[i].velocity.x -= impulse * normal.x * inverseA;
            changes[i].velocity.y -= impulse * normal.y * inverseA;
            changes[j].velocity.x += impulse * normal.x * inverseB;
            changes[j].velocity.y += impulse * normal.y * inverseB;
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
    separateStones(battle);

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

        auto& placed = battle.stones.emplace_back(StoneState{
            battle.stones.size() + 1, stone.team, center, stone.hp, radius
        });
        placed.priority = 11 - static_cast<int>(stone.team == Team::Player ? playerCount : enemyCount);
    }

    if (playerCount != startingPlayerStones || enemyCount == 0) {
        return false;
    }

    battle.firstTeam = firstTeam;
    battle.nextStoneId = battle.stones.size() + 1;
    beginRound(battle);
    result = std::move(battle);
    return true;
}

bool launchStone(BattleState& battle, std::size_t stoneId, double angleDegrees, double power, bool perfect) {
    if (battle.paused || battle.phase != BattlePhase::AwaitingAction ||
        !std::isfinite(angleDegrees) || angleDegrees < 0.0 || angleDegrees >= 360.0 ||
        !std::isfinite(power) || power <= 0.0 || power > 1.0 ||
        battle.actionIndex >= battle.actionQueue.size() ||
        battle.actionQueue[battle.actionIndex].stoneId != stoneId) {
        return false;
    }

    const auto stone = std::find_if(battle.stones.begin(), battle.stones.end(), [stoneId](const StoneState& candidate) {
        return candidate.id == stoneId;
    });
    if (stone == battle.stones.end() || stone->team != battle.currentTurn || stone->hp <= 0.0) {
        return false;
    }

    // The reference battle uses the standard player and medium enemy aim errors.
    const double angleError = stone->team == Team::Player ? battle.playerGrowth.angleError : 7.0;
    const double powerError = stone->team == Team::Player ? battle.playerGrowth.powerError : 0.10;
    const double angleOffset = (progression::nextRandom(battle.rngState) * 2.0 - 1.0) * angleError;
    const double powerOffset = (progression::nextRandom(battle.rngState) * 2.0 - 1.0) * powerError;
    const double angle = std::fmod(angleDegrees + angleOffset + 360.0, 360.0);
    const double radians = angle * std::numbers::pi / 180.0;
    const double finalPower = perfect ? 1.0 : std::clamp(power + powerOffset, 0.0, 1.0);
    const double speed = maxLaunchSpeed * finalPower;

    battle.attackerBeforeLaunch = *stone;
    battle.materialLevelsBeforeLaunch = battle.playerGrowth.materialLevels;
    stone->velocity = {std::cos(radians) * speed, std::sin(radians) * speed};
    for (auto& current : battle.stones) {
        current.stillSeconds = 0.0;
    }
    battle.launchedStoneId = stoneId;
    battle.contactedStoneIds.clear();
    battle.aiming = false;
    battle.phase = BattlePhase::Moving;
    return true;
}

void stepBattleMotion(BattleState& battle) {
    if (battle.paused || battle.phase != BattlePhase::Moving) {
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

bool finishBattleAction(BattleState& battle) {
    if (battle.paused || battle.phase != BattlePhase::MotionSettled) {
        return false;
    }

    const bool playerAlive = hasLivingStone(battle.stones, Team::Player);
    const bool enemyAlive = hasLivingStone(battle.stones, Team::Enemy);
    if (!playerAlive || !enemyAlive) {
        const bool playerAttacked = battle.attackerBeforeLaunch.id != 0 &&
            battle.attackerBeforeLaunch.team == Team::Player;
        const bool won = playerAlive || (!enemyAlive && playerAttacked);
        if (won && !playerAlive) {
            StoneState survivor = battle.attackerBeforeLaunch;
            survivor.position = {480.0, 470.0};
            survivor.hp = 1.0;
            survivor.velocity = {};
            survivor.stillSeconds = 0.0;
            battle.stones.push_back(survivor);
            battle.playerGrowth.materialLevels = battle.materialLevelsBeforeLaunch;
        }
        battle.actionQueue.clear();
        battle.actionIndex = 0;
        progression::purgePlayerMaterials(battle);
        battle.phase = won ? BattlePhase::Won : BattlePhase::Lost;
        if (won) {
            progression::prepareRewards(battle);
        }
        return true;
    }

    progression::purgePlayerMaterials(battle);
    ++battle.actionIndex;
    if (battle.actionIndex < battle.actionQueue.size()) {
        const ActionSlot next = battle.actionQueue[battle.actionIndex];
        if (!hasLivingStone(battle.stones, next.stoneId)) {
            rebuildPendingActions(battle, next.team);
        }
    }
    if (battle.actionIndex >= battle.actionQueue.size()) {
        beginRound(battle);
    } else {
        beginAction(battle);
    }
    return true;
}

bool restartBattleRound(BattleState& battle) {
    if (battle.roundStartStones.empty()) {
        return false;
    }

    battle.stones = battle.roundStartStones;
    battle.rngState = battle.roundStartRngState;
    battle.playerGrowth = battle.roundStartGrowth;
    battle.nextStoneId = battle.roundStartNextStoneId;
    battle.rewardChoices.clear();
    battle.rewardSelected = false;
    prepareRound(battle);
    return true;
}

bool advanceBattleStage(BattleState& battle, std::size_t expectedStage) {
    // Stage ten needs the boss rules introduced after normal stage progression.
    if (battle.phase != BattlePhase::Won || battle.stage != expectedStage || !battle.rewardSelected ||
        battle.stage >= 9) {
        return false;
    }
    progression::prepareNextStage(battle);
    beginRound(battle);
    return true;
}

PowerGauge getBattlePowerGauge(const BattleState& battle) {
    const double elapsed = static_cast<double>(battle.actionTicks) * motionStepSeconds;
    const double marker = 0.5 - 0.5 * std::cos(elapsed * std::numbers::pi / 2.7);
    const double center = 0.5 + 0.3 * std::sin(elapsed * std::numbers::pi * 2.0 / 3.2);
    constexpr double halfWidth = 0.07;
    const double power = std::clamp(1.0 - std::max(0.0, std::abs(marker - center) - halfWidth) / 0.65, 0.1, 1.0);
    return {marker, center, halfWidth, power};
}

bool applyBattleCommand(BattleState& battle, BattleCommand command, std::size_t stoneId, double angleDegrees) {
    if (battle.round == 0 || isTerminal(battle)) {
        return false;
    }

    if (command == BattleCommand::Pause || command == BattleCommand::Resume) {
        const bool pause = command == BattleCommand::Pause;
        if (battle.paused == pause) {
            return false;
        }
        battle.paused = pause;
        if (pause) {
            battle.aiming = false;
        }
        return true;
    }

    if (battle.paused || battle.phase != BattlePhase::AwaitingAction || battle.currentTurn != Team::Player) {
        return false;
    }

    const StoneState* actor = activeStone(battle);
    if (!actor) {
        return false;
    }
    if (command == BattleCommand::CancelAim) {
        if (!battle.aiming || (stoneId != 0 && stoneId != actor->id)) {
            return false;
        }
        battle.aiming = false;
        return true;
    }
    if (stoneId != actor->id) {
        return false;
    }

    switch (command) {
    case BattleCommand::Aim:
        if (!std::isfinite(angleDegrees) || angleDegrees < 0.0 || angleDegrees >= 360.0) {
            return false;
        }
        battle.aimAngleDegrees = angleDegrees;
        battle.aiming = true;
        return true;
    case BattleCommand::Fire: {
        const auto gauge = getBattlePowerGauge(battle);
        return launchStone(battle, stoneId, battle.aimAngleDegrees, gauge.power, gauge.power == 1.0);
    }
    default:
        return false;
    }
}

void stepBattleTick(BattleState& battle) {
    if (battle.paused || isTerminal(battle)) {
        return;
    }
    if (battle.phase == BattlePhase::Moving) {
        stepBattleMotion(battle);
    }
    if (battle.phase == BattlePhase::MotionSettled) {
        finishBattleAction(battle);
        return;
    }
    if (battle.phase != BattlePhase::AwaitingAction) {
        return;
    }

    const StoneState* actor = activeStone(battle);
    if (!actor) {
        return;
    }
    ++battle.actionTicks;
    if (battle.currentTurn == Team::Enemy && battle.actionTicks >= enemyWaitTicks && battle.enemyTargetId != 0) {
        launchStone(battle, actor->id, battle.aimAngleDegrees, battle.enemyPower);
    }
}

}
