#include "game/Alkkagi.h"
#include "game/BattleProgression.h"
#include "game/BattleMaterials.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <limits>
#include <tuple>
#include <utility>

namespace altang {
namespace {

constexpr std::size_t startingPlayerStones = 3;
constexpr double stopSpeed = 6.0;
constexpr double stopDelaySeconds = 0.2;
constexpr double maxCollisionSpeed = 1000.0;
constexpr int separationPasses = 4;
constexpr double overlapTolerance = 0.001;
constexpr std::size_t enemyWaitTicks = 60;

struct CollisionChange {
    Position displacement{};
    Position velocity{};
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

void rebuildBossActions(BattleState& battle, Team firstSide) {
    const auto remaining = std::vector<ActionSlot>(battle.actionQueue.begin() + battle.actionIndex,
        battle.actionQueue.end());
    battle.actionQueue.resize(battle.actionIndex);
    std::vector<const StoneState*> players;
    std::vector<const StoneState*> enemies;
    for (const auto& stone : battle.stones) {
        if (stone.hp <= 0.0 || stone.bornRound >= battle.round) {
            continue;
        }
        if (stone.team == Team::Enemy) {
            enemies.push_back(&stone);
        } else if (std::none_of(battle.actionQueue.begin(), battle.actionQueue.end(),
            [&](const ActionSlot& slot) { return slot.stoneId == stone.id; })) {
            players.push_back(&stone);
        }
    }
    const auto priorityOrder = [](const StoneState* a, const StoneState* b) {
        return a->priority != b->priority ? a->priority > b->priority : a->id < b->id;
    };
    std::sort(players.begin(), players.end(), priorityOrder);
    std::sort(enemies.begin(), enemies.end(), priorityOrder);
    std::size_t response = 0;
    if (!enemies.empty()) {
        const auto seek = [&](std::size_t id) {
            return std::find_if(enemies.begin(), enemies.end(), [id](const StoneState* stone) {
                return stone->id == id;
            });
        };
        const auto prior = std::find_if(battle.actionQueue.rbegin(), battle.actionQueue.rend(),
            [&](const ActionSlot& slot) { return slot.team == Team::Enemy && seek(slot.stoneId) != enemies.end(); });
        if (prior != battle.actionQueue.rend()) {
            response = (static_cast<std::size_t>(seek(prior->stoneId) - enemies.begin()) + 1) % enemies.size();
        }
        const auto upcoming = std::find_if(remaining.begin(), remaining.end(), [&](const ActionSlot& slot) {
            return slot.team == Team::Enemy && seek(slot.stoneId) != enemies.end();
        });
        if (upcoming != remaining.end()) {
            response = static_cast<std::size_t>(seek(upcoming->stoneId) - enemies.begin());
        }
    }

    const auto addResponse = [&] {
        if (!enemies.empty()) {
            battle.actionQueue.push_back({enemies[response]->id, Team::Enemy});
            response = (response + 1) % enemies.size();
        }
    };
    if (firstSide == Team::Enemy) {
        addResponse();
    }
    for (const auto* player : players) {
        battle.actionQueue.push_back({player->id, Team::Player});
        addResponse();
    }
}

void rebuildPendingActions(BattleState& battle, Team firstSide) {
    if (battle.stage % 10 == 0) {
        rebuildBossActions(battle, firstSide);
        return;
    }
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

void planEnemyShot(BattleState& battle, const StoneState& attacker) {
    const StoneState* target = nullptr;
    std::tuple<bool, double, double, std::size_t> bestRank{};
    for (const auto& stone : battle.stones) {
        if (stone.team != Team::Player || stone.hp <= 0.0) {
            continue;
        }
        const bool blocked = std::any_of(battle.stones.begin(), battle.stones.end(), [&](const StoneState& other) {
            return other.id != attacker.id && other.id != stone.id && other.hp > 0.0 &&
                materials::segmentDistance(other.position, attacker.position, stone.position) <= other.radius + attacker.radius;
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
    const double speed = battle.settings.maxSpeed * (attacker.boss ? 0.7 : 1.0);
    battle.enemyPower = std::clamp(battle.settings.damping * (distance + 70.0) / speed, 0.25, 1.0);
}

void beginAction(BattleState& battle) {
    ++battle.materialBattle.action;
    battle.materialContacts.clear();
    battle.endAbilityApplied = false;
    battle.ignitionTicks = 0;
    battle.launchedStoneId = 0;
    battle.currentTurn = battle.actionQueue[battle.actionIndex].team;
    battle.phase = BattlePhase::AwaitingAction;
    battle.paused = false;
    battle.aiming = false;
    battle.aimAngleDegrees = battle.currentTurn == Team::Player ? 270.0 : 90.0;
    battle.actionTicks = 0;
    battle.enemyTargetId = 0;
    battle.enemyPower = 0.0;
    const auto actingId = battle.actionQueue[battle.actionIndex].stoneId;
    for (auto& stone : battle.stones) {
        if (stone.corrosionSourceId == actingId) {
            stone.corrosionTier = 0;
            stone.corrosionSourceId = 0;
        }
        if (stone.shock && stone.shock->sourceStoneId == actingId) {
            stone.shock.reset();
        }
    }
    const auto actor = std::find_if(battle.stones.begin(), battle.stones.end(), [actingId](const StoneState& stone) {
        return stone.id == actingId;
    });
    if (actor != battle.stones.end()) {
        actor->activeUsed = false;
        actor->resistBuff = 0.0;
        actor->iceZone = false;
        std::erase_if(battle.materialBattle.trails, [actingId](const StoneTrail& trail) { return trail.owner == actingId; });
    }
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
    battle.actionQueue.clear();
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
    battle.roundStartBossActions = battle.bossActions;
    battle.roundStartEnemyLevels = battle.enemyMaterialLevels;
    battle.roundStartMaterialBattle = battle.materialBattle;
    battle.roundStartEventTick = battle.eventTick;
    battle.roundStartDamage = battle.damage;
    prepareRound(battle);
}

void resolveFieldOuts(BattleState& battle) {
    auto& stones = battle.stones;
    if (hasBothTeams(stones)) {
        std::erase_if(stones, [&](const StoneState& stone) {
            if (!isOutsideBattlefield(stone.position)) {
                return false;
            }
            battle.recordRemoval(stone, RemovalReason::FieldOut);
            return true;
        });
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

double pushStrength(const BattleState& battle, const StoneState& stone) {
    const double bonus = stone.team == Team::Player ? battle.playerGrowth.push : 0.0;
    return std::clamp(stone.basePush + bonus + stone.pushBuff, 0.0, 40.0);
}

void separateStones(BattleState& battle, const std::vector<double>& inverseMass) {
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
                const double inverseA = inverseMass[i];
                const double inverseB = inverseMass[j];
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
    std::vector<materials::StoneContact> contacts;
    std::vector<materials::Damage> damage;
    std::vector<double> inverseMass;
    inverseMass.reserve(stones.size());
    for (const auto& stone : stones) {
        inverseMass.push_back(1.0 / materials::mass(battle, stone));
    }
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
            const double inverseA = inverseMass[i];
            const double inverseB = inverseMass[j];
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

            const double surfaceOffset = (a.radius - b.radius) / 2;
            const Position contact{
                (a.position.x + b.position.x) / 2 + normal.x * surfaceOffset,
                (a.position.y + b.position.y) / 2 + normal.y * surfaceOffset
            };
            const double approachA = a.velocity.x * normal.x + a.velocity.y * normal.y;
            const double approachB = -(b.velocity.x * normal.x + b.velocity.y * normal.y);
            const bool fromB = b.id == battle.launchedStoneId || (a.id != battle.launchedStoneId && approachB > approachA);
            Position approach = fromB ? b.velocity : a.velocity;
            if (std::hypot(approach.x, approach.y) < 1e-6) {
                const double sign = fromB ? -1.0 : 1.0;
                approach = {normal.x * sign, normal.y * sign};
            }
            battle.recordEvent(BattleEventKind::Contact, a, b.id, contact, RemovalReason::None, approach);
            contacts.push_back({i,j,approachA>0.0,approachB>0.0});
            double impulseFactor = 1.0;
            const bool aAttacked = a.id == battle.launchedStoneId;
            if (aAttacked || b.id == battle.launchedStoneId) {
                const std::size_t targetIndex = aAttacked ? j : i;
                const std::size_t targetId = stones[targetIndex].id;
                auto& directHits = battle.contactedStoneIds;
                if (std::find(directHits.begin(), directHits.end(), targetId) == directHits.end()) {
                    directHits.push_back(targetId);
                    const std::size_t sourceIndex = aAttacked ? i : j;
                    const auto& source = stones[sourceIndex];
                    const double push = pushStrength(battle, source);
                    impulseFactor = 1.0 + push / 40.0;
                    if (source.material == StoneMaterial::Water && materials::level(battle, source) >= 1) {
                        impulseFactor *= 1.25;
                        if (a.team != b.team) {
                            battle.recordEvent(BattleEventKind::WaterPush,source,targetId,contact,
                                               RemovalReason::None,source.velocity);
                        }
                    }
                    if (a.team != b.team ||
                        (source.team == Team::Player && battle.settings.difficulty == Difficulty::Hard)) {
                        damage.push_back({sourceIndex, targetIndex,
                            std::min(8.0 + closingSpeed * 0.08 + push * 0.5, 80.0), materials::DamageKind::Basic});
                        contacts.back().directDamage = true;
                    }
                }
            }

            const double impulse = (1.0 + battle.settings.restitution) * closingSpeed / inverseSum * impulseFactor;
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
    separateStones(battle, inverseMass);
    materials::resolveContacts(battle, contacts, damage);
}

}

void BattleState::recordEvent(BattleEventKind kind, const StoneState& stone, std::size_t otherStoneId,
                              std::optional<Position> position, RemovalReason reason, std::optional<Position> approach,
                              double amount, std::optional<Position> otherPosition) {
    events.push_back({++eventSequence, eventTick, stage, round, materialBattle.action, kind,
        stone.id, otherStoneId, position.value_or(stone.position), approach.value_or(stone.velocity),
        stone.radius, stone.team, stone.material, stone.boss, reason, amount, otherPosition});
    if (events.size() > battleEventCapacity) {
        events.pop_front();
    }
}

void BattleState::recordRemoval(const StoneState& stone, RemovalReason reason) {
    if(reason==RemovalReason::FieldOut){if(stone.team==Team::Player)++damage.outPlayer;else ++damage.outEnemy;}
    recordEvent(BattleEventKind::Removed, stone, 0, std::nullopt, reason);
    if (stone.boss) {
        recordEvent(BattleEventKind::BossBurst, stone, 0, std::nullopt, reason);
    }
}

bool isOutsideBattlefield(Position center) {
    return !std::isfinite(center.x) || !std::isfinite(center.y) ||
        center.x < board::left || center.x > board::right ||
        center.y < board::top || center.y > board::bottom;
}

namespace {

bool startBattle(Team firstTeam, const std::vector<StoneSetup>& placement, BattleState& result,
                 const BattleSettings& settings, std::size_t expectedPlayers) {
    if (!isTeam(firstTeam)) {
        return false;
    }

    BattleState battle{firstTeam, BattlePhase::AwaitingAction, {}, settings.seed};
    battle.settings = settings;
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
        placed.baseResistance = settings.resistance;
        placed.basePush = settings.push;
        if (stone.team == Team::Player && (playerCount == 1 ||
            (settings.material == StoneMaterial::Electric && settings.materialLevel >= 2))) {
            placed.material = settings.material;
        }
    }

    if (playerCount != expectedPlayers || enemyCount == 0) {
        return false;
    }

    battle.firstTeam = firstTeam;
    battle.playerGrowth.materialLevels[static_cast<std::size_t>(settings.material)] = settings.materialLevel;
    battle.nextStoneId = battle.stones.size() + 1;
    beginRound(battle);
    result = std::move(battle);
    return true;
}

bool validEditedSettings(const BattleSettings& settings) {
    const auto inRange = [](double value, double low, double high) {
        return std::isfinite(value) && value >= low && value <= high;
    };
    return settings.seed != 0 &&
        (settings.difficulty == Difficulty::Easy || settings.difficulty == Difficulty::Medium ||
         settings.difficulty == Difficulty::Hard) &&
        inRange(settings.playerCount, 1, 10) && inRange(settings.enemyCount, 1, 10) &&
        inRange(settings.hp, 1.0, 1000.0) && inRange(settings.resistance, 0.0, 100.0) &&
        inRange(settings.push, 0.0, 40.0) && inRange(settings.maxSpeed, 100.0, 900.0) &&
        inRange(settings.damping, 0.5, 3.0) && inRange(settings.restitution, 0.0, 1.0) &&
        inRange(static_cast<int>(settings.material), 0, static_cast<int>(StoneMaterial::Electric)) &&
        inRange(settings.materialLevel, 0, 3);
}

}

bool startFirstBattle(Team firstTeam, const std::vector<StoneSetup>& placement, BattleState& result, std::uint32_t seed) {
    BattleSettings settings;
    settings.seed = seed == 0 ? defaultBattleSeed : seed;
    return startBattle(firstTeam, placement, result, settings, startingPlayerStones);
}

bool startCampaignBattle(const BattleSettings& settings, const BattleStageSetup& stage, BattleState& result) {
    if (!validEditedSettings(settings)) return false;
    BattleState battle{stage.firstTeam, BattlePhase::AwaitingAction, {}, settings.seed};
    battle.settings = settings;
    for (int i = 0; i < startingPlayerStones; ++i) {
        StoneState stone{battle.nextStoneId++, Team::Player, {360.0 + i * 120.0, 440.0}, 100.0};
        stone.priority = 10 - i;
        battle.stones.push_back(stone);
    }
    if (!progression::appendStageEnemies(battle, stage)) return false;
    beginRound(battle);
    result = std::move(battle);
    return true;
}

bool startEditedBattle(Team firstTeam, const BattleSettings& settings,
                       const std::vector<PlacementEdit>& edits, BattleState& result) {
    if (!validEditedSettings(settings) ||
        edits.size() > static_cast<std::size_t>(settings.playerCount + settings.enemyCount)) {
        return false;
    }

    std::vector<StoneSetup> placement;
    for (const auto team : {Team::Player, Team::Enemy}) {
        const int count = team == Team::Player ? settings.playerCount : settings.enemyCount;
        for (int i = 0; i < count; ++i) {
            const int row = i / 5;
            const int rowSize = std::min(5, count - row * 5);
            const double x = 480.0 + (i % 5 - (rowSize - 1) / 2.0) * 120.0;
            const double y = team == Team::Player ? 440.0 - row * 55.0 : 160.0 + row * 55.0;
            placement.push_back({team, {x, y}, settings.hp});
        }
    }

    std::array<bool, 20> edited{};
    for (const auto& edit : edits) {
        const int count = edit.team == Team::Player ? settings.playerCount : settings.enemyCount;
        if (!isTeam(edit.team) || edit.number < 1 || edit.number > count) {
            return false;
        }
        const int index = (edit.team == Team::Player ? 0 : settings.playerCount) + edit.number - 1;
        if (edited[index]) {
            return false;
        }
        edited[index] = true;
        placement[index].position = edit.center;
    }
    return startBattle(firstTeam, placement, result, settings, static_cast<std::size_t>(settings.playerCount));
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

    constexpr std::array enemyAngle{12.0, 7.0, 3.0};
    constexpr std::array enemyPower{0.15, 0.10, 0.05};
    const auto difficulty = static_cast<std::size_t>(battle.settings.difficulty);
    const bool player = stone->team == Team::Player;
    const double angleError = !battle.settings.noise ? 0.0 :
        (player ? battle.playerGrowth.angleError : enemyAngle[difficulty]);
    const double powerError = !battle.settings.noise ? 0.0 :
        (player ? battle.playerGrowth.powerError : enemyPower[difficulty]);
    const double angleOffset = (progression::nextRandom(battle.rngState) * 2.0 - 1.0) * angleError;
    const double powerOffset = (progression::nextRandom(battle.rngState) * 2.0 - 1.0) * powerError;
    const double angle = std::fmod(angleDegrees + angleOffset + 360.0, 360.0);
    const double radians = angle * std::numbers::pi / 180.0;
    const double finalPower = perfect ? 1.0 : std::clamp(power + powerOffset, 0.0, 1.0);
    const double speed = battle.settings.maxSpeed * finalPower * (stone->boss ? 0.7 : 1.0);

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
    if (stone->material == StoneMaterial::Fire && materials::level(battle, *stone) >= 1) {
        battle.recordEvent(BattleEventKind::FireTrailStart, *stone);
    }
    if (stone->boss) {
        battle.recordEvent(BattleEventKind::BossLaunch, *stone);
    }
    return true;
}

namespace {

void advanceMotion(BattleState& battle) {

    for (auto& stone : battle.stones) {
        const Position previous = stone.position;
        stone.position.x += stone.velocity.x * motionStepSeconds;
        stone.position.y += stone.velocity.y * motionStepSeconds;
        materials::appendTrail(battle, stone, previous);
    }

    resolveFieldOuts(battle);
    resolveCollisions(battle);
    resolveFieldOuts(battle);

    const double dampingFactor = std::exp(-battle.settings.damping * motionStepSeconds);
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

    if (!anyMoving && !battle.endAbilityApplied) {
        battle.endAbilityApplied = true;
        materials::applyEndAbility(battle);
        anyMoving = std::any_of(battle.stones.begin(), battle.stones.end(), [](const StoneState& stone) {
            return stone.velocity.x != 0.0 || stone.velocity.y != 0.0;
        });
    }
    if (!anyMoving) {
        materials::settleWaterHeals(battle);
        const auto actor = std::find_if(battle.stones.begin(), battle.stones.end(), [&](const StoneState& stone) {
            return stone.id == battle.launchedStoneId;
        });
        if (actor != battle.stones.end() && actor->material == StoneMaterial::Fire && materials::level(battle, *actor) >= 1) {
            battle.recordEvent(BattleEventKind::FireTrailEnd, *actor);
        }
        if (materials::settleFireHits(battle)) {
            battle.ignitionTicks = static_cast<std::size_t>(fireIgnitionSeconds / motionStepSeconds + 0.5);
        }
        materials::settleShock(battle);
        battle.phase = BattlePhase::MotionSettled;
    }
}

}

void stepBattleMotion(BattleState& battle) {
    if (battle.paused || battle.phase != BattlePhase::Moving) {
        return;
    }
    ++battle.eventTick;
    advanceMotion(battle);
}

bool finishBattleAction(BattleState& battle) {
    if (battle.paused || battle.phase != BattlePhase::MotionSettled || battle.ignitionTicks != 0) {
        return false;
    }

    const auto actor = std::find_if(battle.stones.begin(), battle.stones.end(), [&](const StoneState& stone) {
        return stone.id == battle.launchedStoneId;
    });
    materials::finishAction(battle, actor == battle.stones.end() ? nullptr : &*actor);
    if (actor != battle.stones.end() && actor->boss) {
        progression::summonAfterBossAction(battle, *actor);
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
        progression::purgeMaterials(battle);
        materials::clearStage(battle);
        battle.phase = won ? BattlePhase::Won : BattlePhase::Lost;
        if (won) {
            progression::prepareRewards(battle);
        }
        return true;
    }

    progression::purgeMaterials(battle);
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
    battle.bossActions = battle.roundStartBossActions;
    battle.enemyMaterialLevels = battle.roundStartEnemyLevels;
    battle.materialBattle = battle.roundStartMaterialBattle;
    battle.eventTick = battle.roundStartEventTick;
    battle.damage = battle.roundStartDamage;
    battle.events.clear();
    battle.rewardChoices.clear();
    battle.rewardSelected = false;
    prepareRound(battle);
    return true;
}

bool advanceBattleStage(BattleState& battle, std::size_t expectedStage, const BattleStageSetup* stage) {
    if (battle.phase != BattlePhase::Won || battle.stage != expectedStage || !battle.rewardSelected ||
        battle.stage == std::numeric_limits<std::size_t>::max()) {
        return false;
    }
    if (stage) {
        auto next = battle;
        if (!progression::prepareNextStage(next, stage)) return false;
        battle = std::move(next);
    } else {
        progression::prepareNextStage(battle, nullptr);
    }
    battle.events.clear();
    beginRound(battle);
    return true;
}

namespace {

PowerGauge powerGaugeAt(std::size_t actionTicks) {
    const double elapsed = static_cast<double>(actionTicks) * motionStepSeconds;
    const double marker = 0.5 - 0.5 * std::cos(elapsed * std::numbers::pi / 2.7);
    const double center = 0.5 + 0.3 * std::sin(elapsed * std::numbers::pi * 2.0 / 3.2);
    constexpr double halfWidth = 0.07;
    const double power = std::clamp(1.0 - std::max(0.0, std::abs(marker - center) - halfWidth) / 0.65, 0.1, 1.0);
    return {marker, center, halfWidth, power};
}

}

PowerGauge getBattlePowerGauge(const BattleState& battle) {
    return powerGaugeAt(battle.actionTicks);
}

double previewBattlePlayerPower(const BattleState& battle,double nominalPower) {
    if (!battle.settings.noise || nominalPower == 1.0) return nominalPower;
    auto rng = battle.rngState;
    progression::nextRandom(rng); // The shot draws its direction error before its power error.
    const double offset = (progression::nextRandom(rng) * 2.0 - 1.0) * battle.playerGrowth.powerError;
    return std::clamp(nominalPower + offset,0.0,1.0);
}

bool applyBattleCommand(BattleState& battle, BattleCommand command, std::size_t stoneId, double angleDegrees,
                        std::optional<std::size_t> displayedGaugeTick) {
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
        const auto tick = displayedGaugeTick.value_or(battle.actionTicks);
        if (tick > battle.actionTicks) return false;
        const auto gauge = powerGaugeAt(tick);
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
    ++battle.eventTick;
    if (battle.ignitionTicks != 0) {
        if (--battle.ignitionTicks == 0) {
            finishBattleAction(battle);
        }
        return;
    }
    materials::stepTimedEffects(battle);
    if (battle.phase == BattlePhase::Moving) {
        advanceMotion(battle);
    } else if (!hasBothTeams(battle.stones)) {
        battle.phase = BattlePhase::MotionSettled;
    } else if (battle.phase == BattlePhase::AwaitingAction && !activeStone(battle)) {
        rebuildPendingActions(battle, battle.currentTurn);
        if (battle.actionIndex >= battle.actionQueue.size()) {
            beginRound(battle);
        } else {
            beginAction(battle);
        }
        return;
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
