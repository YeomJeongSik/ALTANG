#include "game/BattleProgression.h"
#include "game/BattleMaterials.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace altang {
namespace {

constexpr std::size_t maximumPlayerStones = 10;
constexpr std::array elements{StoneMaterial::Fire, StoneMaterial::Water, StoneMaterial::Glass,
    StoneMaterial::Rock, StoneMaterial::Ice, StoneMaterial::Electric};
constexpr std::array<std::string_view, 7> materialKeys{"", "fire", "water", "glass", "rock", "ice", "electric"};
constexpr std::array<std::string_view, 3> itemKeys{"heal", "push", "resist"};
constexpr std::array<std::string_view, 4> upgradeKeys{"hp", "resistance", "push", "accuracy"};
constexpr std::array weights{50, 30, 15, 5};

bool ownsMaterial(const BattleState& battle, StoneMaterial material, Team team = Team::Player) {
    return std::any_of(battle.stones.begin(), battle.stones.end(), [material, team](const StoneState& stone) {
        return stone.team == team && stone.hp > 0.0 && stone.material == material;
    });
}

void layoutTeam(std::vector<StoneState>& stones, Team team) {
    std::vector<StoneState*> lineup;
    for (auto& stone : stones) {
        if (stone.team == team) {
            lineup.push_back(&stone);
        }
    }

    constexpr std::size_t columns = 5;
    for (std::size_t i = 0; i < lineup.size(); ++i) {
        const std::size_t row = i / columns;
        const std::size_t rowCount = std::min(columns, lineup.size() - row * columns);
        const double slot = static_cast<double>(i % columns) - (static_cast<double>(rowCount) - 1.0) / 2.0;
        const double rowOffset = static_cast<double>(row) * 55.0;
        lineup[i]->position = {480.0 + slot * 100.0, team == Team::Player ? 470.0 - rowOffset : 130.0 + rowOffset};
        lineup[i]->velocity = {};
        lineup[i]->stillSeconds = 0.0;
    }
}

StoneState makeStone(BattleState& battle, Team team, double baseHP) {
    StoneState stone{battle.nextStoneId++, team, {}, baseHP};
    stone.hp = battleMaxHP(battle, stone);
    return stone;
}

std::vector<RewardCard> rewardPool(const BattleState& battle) {
    std::vector<RewardCard> cards;
    const auto add = [&](RewardKind kind, int grade, std::string_view name, std::string_view detail = {},
                         StoneMaterial material = StoneMaterial::None, ActiveItem item = ActiveItem::Heal) {
        if (battle.stage % 10 == 0) {
            grade = std::min(3, grade + 1);
        }
        std::string key(name);
        key += '|';
        key += std::to_string(grade);
        key += '|';
        key += detail;
        cards.push_back({kind, grade, std::move(key), material, item});
    };
    const auto& growth = battle.playerGrowth;
    for (std::size_t i = 0; i < upgradeKeys.size(); ++i) {
        const auto kind = static_cast<RewardKind>(i);
        const bool accuracyMaxed = kind == RewardKind::Accuracy &&
            growth.angleError <= 0.5 && growth.powerError <= 0.01;
        if (growth.grades[i] < 4 && !accuracyMaxed) {
            add(kind, growth.grades[i], upgradeKeys[i]);
        }
    }

    const bool hasPlainStone = ownsMaterial(battle, StoneMaterial::None);
    for (const auto material : elements) {
        const auto index = static_cast<std::size_t>(material);
        if (hasPlainStone) {
            add(RewardKind::Imbue, 0, "material", materialKeys[index], material);
        }
        if (ownsMaterial(battle, material) && growth.materialLevels[index] < 3) {
            add(RewardKind::UpgradeMaterial, growth.materialLevels[index] + 1, "level", materialKeys[index], material);
        }
    }
    if (!battle.stones.empty() && battle.stones.size() < maximumPlayerStones) {
        add(RewardKind::Clone, 1, "clone");
    }
    for (std::size_t i = 0; i < itemKeys.size(); ++i) {
        if (growth.activeCharges[i] < 3) {
            add(RewardKind::Charge, 0, "charge", itemKeys[i], StoneMaterial::None, static_cast<ActiveItem>(i));
        }
    }

    std::sort(cards.begin(), cards.end(), [](const RewardCard& a, const RewardCard& b) { return a.key < b.key; });
    return cards;
}

bool cloneStone(BattleState& battle, const StoneState& target) {
    if (battle.stones.size() >= maximumPlayerStones) {
        return false;
    }

    constexpr double radius = board::normalStoneRadius;
    const auto available = [&](Position center) {
        return center.x >= board::left + radius && center.x <= board::right - radius &&
            center.y >= board::top + radius && center.y <= board::bottom - radius &&
            std::none_of(battle.stones.begin(), battle.stones.end(), [center](const StoneState& stone) {
                return std::hypot(center.x - stone.position.x, center.y - stone.position.y) < radius + stone.radius + 4.0;
            });
    };
    const auto addClone = [&](Position center) {
        auto copy = target;
        copy.id = battle.nextStoneId++;
        copy.position = center;
        copy.hp = battleMaxHP(battle, copy);
        copy.velocity = {};
        copy.stillSeconds = 0.0;
        materials::resetStone(copy);
        copy.completedActions = 0;
        copy.activeUsed = false;
        battle.stones.push_back(copy);
    };
    const auto [x, y] = target.position;
    for (const Position center : {Position{x + 45, y}, {x - 45, y}, {x, y + 45}, {x, y - 45}}) {
        if (available(center)) {
            addClone(center);
            return true;
        }
    }
    for (double row = board::top + radius; row <= board::bottom - radius; row += 44.0) {
        for (double column = board::left + radius; column <= board::right - radius; column += 44.0) {
            if (available({column, row})) {
                addClone({column, row});
                return true;
            }
        }
    }
    return false;
}

}

double battleMaxHP(const BattleState& battle, const StoneState& stone) {
    return stone.baseHP + (stone.team == Team::Player ? battle.playerGrowth.hpBonus : 0.0);
}

bool confirmBattleReward(BattleState& battle, std::size_t expectedStage, std::string_view key, std::size_t targetId) {
    if (battle.phase != BattlePhase::Won || battle.stage != expectedStage || battle.rewardSelected) {
        return false;
    }
    const auto card = std::find_if(battle.rewardChoices.begin(), battle.rewardChoices.end(),
        [key](const RewardCard& candidate) { return candidate.key == key; });
    if (card == battle.rewardChoices.end()) {
        return false;
    }

    auto& growth = battle.playerGrowth;
    const double weight = card->grade + 1;
    switch (card->kind) {
    case RewardKind::Health:
        growth.hpBonus += 20.0 * weight;
        break;
    case RewardKind::Resistance:
        growth.resistance += 3.0 * weight;
        break;
    case RewardKind::Push:
        growth.push += 2.0 * weight;
        break;
    case RewardKind::Accuracy:
        growth.angleError = std::max(0.5, growth.angleError - weight);
        growth.powerError = std::max(0.01, growth.powerError - 0.02 * weight);
        break;
    case RewardKind::Imbue:
    case RewardKind::Clone: {
        const auto target = std::find_if(battle.stones.begin(), battle.stones.end(), [targetId](const StoneState& stone) {
            return stone.id == targetId && stone.team == Team::Player && stone.hp > 0.0;
        });
        if (target == battle.stones.end()) {
            return false;
        }
        if (card->kind == RewardKind::Clone) {
            if (!cloneStone(battle, *target)) {
                return false;
            }
        } else {
            if (target->material != StoneMaterial::None) {
                return false;
            }
            target->material = card->material;
        }
        break;
    }
    case RewardKind::UpgradeMaterial:
        ++growth.materialLevels[static_cast<std::size_t>(card->material)];
        break;
    case RewardKind::Charge:
        ++growth.activeCharges[static_cast<std::size_t>(card->item)];
        break;
    }
    const auto kind = static_cast<std::size_t>(card->kind);
    if (kind < growth.grades.size()) {
        ++growth.grades[kind];
    }
    battle.rewardSelected = true;
    return true;
}

namespace progression {

double nextRandom(std::uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<double>(state) / 4294967296.0;
}

void purgeMaterials(BattleState& battle) {
    for (const auto material : elements) {
        const auto index = static_cast<std::size_t>(material);
        if (!ownsMaterial(battle, material, Team::Player)) {
            battle.playerGrowth.materialLevels[index] = 0;
        }
        if (!ownsMaterial(battle, material, Team::Enemy)) {
            battle.enemyMaterialLevels[index] = 0;
        }
    }
}

void summonAfterBossAction(BattleState& battle, const StoneState& boss) {
    const auto enemies = std::count_if(battle.stones.begin(), battle.stones.end(),
        [](const StoneState& stone) { return stone.team == Team::Enemy; });
    if (++battle.bossActions % 2 != 0 || enemies >= 10 ||
        enemies == static_cast<std::ptrdiff_t>(battle.stones.size())) {
        return;
    }

    std::optional<Position> nearest;
    double bestDistance = 0.0;
    for (double y = 108.0; y <= 480.0; y += 62.0) {
        for (double x = 108.0; x <= 852.0; x += 62.0) {
            const double distance = std::hypot(x - boss.position.x, y - boss.position.y);
            if ((!nearest || distance < bestDistance) &&
                std::none_of(battle.stones.begin(), battle.stones.end(), [&](const StoneState& stone) {
                    return std::hypot(x - stone.position.x, y - stone.position.y) < stone.radius + 24.0;
                })) {
                nearest = Position{x, y};
                bestDistance = distance;
            }
        }
    }
    if (nearest) {
        const double difficulty = static_cast<double>(std::min<std::size_t>(4, (battle.stage - 1) / 5));
        auto summoned = makeStone(battle, Team::Enemy, 70.0 + 10.0 * difficulty);
        summoned.position = *nearest;
        summoned.baseResistance = 3.0 * difficulty;
        summoned.basePush = 2.0 * difficulty;
        summoned.bornRound = battle.round;
        const auto bossId = boss.id;
        battle.stones.push_back(summoned);
        battle.recordEvent(BattleEventKind::BossSummon, summoned, bossId);
    }
}

void prepareRewards(BattleState& battle) {
    if (battle.stones.size() == 1) {
        for (int count = 0; count < 2; ++count) {
            const int priority = battle.stones.back().priority - 1;
            auto added = makeStone(battle, Team::Player, 100.0);
            added.priority = priority;
            battle.stones.push_back(added);
        }
        layoutTeam(battle.stones, Team::Player);
    }

    auto pool = rewardPool(battle);
    battle.rewardChoices.clear();
    while (!pool.empty() && battle.rewardChoices.size() < 3) {
        int total = 0;
        for (const auto& card : pool) {
            total += weights[card.grade];
        }
        double pick = nextRandom(battle.rngState) * total;
        std::size_t index = 0;
        for (; index + 1 < pool.size(); ++index) {
            pick -= weights[pool[index].grade];
            if (pick < 0.0) {
                break;
            }
        }
        battle.rewardChoices.push_back(std::move(pool[index]));
        pool.erase(pool.begin() + index);
    }
    battle.rewardSelected = battle.rewardChoices.empty();
}

bool appendStageEnemies(BattleState& battle, const BattleStageSetup& stage) {
    if (stage.enemies.empty() || stage.enemies.size() > 10) return false;
    for (auto enemy : stage.enemies) {
        const auto [x, y] = enemy.position;
        const auto radius = enemy.radius;
        if (x - radius < board::left || x + radius > board::right ||
            y - radius < board::top || y + radius > board::bottom ||
            std::any_of(battle.stones.begin(), battle.stones.end(), [&](const StoneState& stone) {
                return std::hypot(x - stone.position.x, y - stone.position.y) < radius + stone.radius;
            })) return false;
        enemy.id = battle.nextStoneId++;
        enemy.hp = battleMaxHP(battle, enemy);
        battle.stones.push_back(enemy);
    }
    battle.firstTeam = stage.firstTeam;
    battle.enemyMaterialLevels = stage.enemyMaterialLevels;
    return true;
}

bool prepareNextStage(BattleState& battle, const BattleStageSetup* stage) {
    ++battle.stage;
    battle.damage.stagePlayer=battle.damage.stageEnemy=0;
    battle.firstTeam = Team::Player;
    battle.round = 0;
    battle.rewardChoices.clear();
    battle.rewardSelected = false;
    battle.nextStoneId = 1;
    battle.bossActions = 0;
    battle.materialBattle = {};
    std::sort(battle.stones.begin(), battle.stones.end(), [](const StoneState& a, const StoneState& b) {
        return a.priority != b.priority ? a.priority > b.priority : a.id < b.id;
    });
    for (auto& stone : battle.stones) {
        stone.id = battle.nextStoneId++;
        stone.hp = battleMaxHP(battle, stone);
        stone.bornRound = 0;
        stone.activeUsed = false;
        materials::resetStone(stone);
    }

    if (stage) {
        layoutTeam(battle.stones, Team::Player);
        return appendStageEnemies(battle, *stage);
    }

    const auto stagesCleared = battle.stage - 1;
    const double difficulty = static_cast<double>(std::min<std::size_t>(4, stagesCleared / 5));
    if (battle.stage % 10 == 0) {
        auto boss = makeStone(battle, Team::Enemy, 300.0 + 50.0 * static_cast<double>(battle.stage / 10 - 1));
        boss.boss = true;
        boss.radius = 38.0;
        boss.baseResistance = 60.0;
        boss.priority = 11;
        battle.enemyMaterialLevels.fill(0);
        battle.stones.push_back(boss);
        layoutTeam(battle.stones, Team::Player);
        layoutTeam(battle.stones, Team::Enemy);
        return true;
    }

    const auto enemies = std::min<std::size_t>(10, 3 + stagesCleared / 2);
    const auto special = std::min(enemies, stagesCleared / 3);
    battle.enemyMaterialLevels.fill(static_cast<int>(std::min<std::size_t>(3, stagesCleared / 5)));
    battle.enemyMaterialLevels[0] = 0;
    for (std::size_t i = 0; i < enemies; ++i) {
        auto enemy = makeStone(battle, Team::Enemy, 70.0 + 10.0 * difficulty);
        enemy.baseResistance = 3.0 * difficulty;
        enemy.basePush = 2.0 * difficulty;
        enemy.priority = 10 - static_cast<int>(i);
        if (i < special) {
            enemy.material = elements[i % elements.size()];
        }
        battle.stones.push_back(enemy);
    }
    layoutTeam(battle.stones, Team::Player);
    layoutTeam(battle.stones, Team::Enemy);
    return true;
}

}
}
