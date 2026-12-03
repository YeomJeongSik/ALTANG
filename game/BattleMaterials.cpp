#include "game/BattleMaterials.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace altang::materials {
namespace {

constexpr std::size_t tickInterval = 60;

double distance(Position a, Position b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

double cross(Position a, Position b, Position c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

bool once(BattleState& battle, StoneMaterial material, std::size_t source, std::size_t target,
          std::size_t variant = 0) {
    const std::array key{static_cast<std::size_t>(material) + 8 * variant, source, target};
    auto& seen = battle.materialContacts;
    if (std::find(seen.begin(), seen.end(), key) != seen.end()) {
        return false;
    }
    seen.push_back(key);
    return true;
}

double abilityRadius(const BattleState& battle, const StoneState& stone) {
    if (level(battle, stone) < 2) {
        return 0.0;
    }
    switch (stone.material) {
    case StoneMaterial::Fire: return 90.0;
    case StoneMaterial::Ice:
    case StoneMaterial::Water: return 100.0;
    default: return 0.0;
    }
}

void applyDamage(BattleState& battle, const std::vector<Damage>& hits) {
    auto& stones = battle.stones;
    std::vector<double> totals(stones.size());
    std::vector<std::array<double,2>> attributed(stones.size());
    std::vector<std::pair<std::size_t, std::size_t>> growth;
    for (const auto& hit : hits) {
        const auto& target = stones[hit.target];
        double amount = hit.amount;
        if (target.corrosionTier > 0) {
            amount *= target.corrosionTier == 2 ? 1.35 : 1.2;
            if (hit.kind == DamageKind::Basic && stones[hit.source].material == StoneMaterial::Glass) {
                const int tier = level(battle, stones[hit.source]);
                amount *= tier >= 3 ? 1.25 : tier >= 1 ? 1.15 : 1.0;
            }
        }
        totals[hit.target] += amount;
        // Other covers hostile fields/status/trails; their source index may be a sentinel.
        const Team sourceTeam=hit.kind==DamageKind::Other?(target.team==Team::Player?Team::Enemy:Team::Player):stones[hit.source].team;
        attributed[hit.target][sourceTeam==Team::Player?0:1]+=amount;
        if (target.material == StoneMaterial::Rock && hit.kind != DamageKind::Other) {
            const int tier = level(battle, target);
            if (tier >= 1) {
                totals[hit.source] += amount * 0.2;
                attributed[hit.source][target.team==Team::Player?0:1]+=amount * 0.2;
            }
            const auto pair = std::pair{hit.target, hit.source};
            if (tier >= 2 && std::find(growth.begin(), growth.end(), pair) == growth.end()) {
                growth.push_back(pair);
            }
        }
    }
    for (std::size_t i = 0; i < stones.size(); ++i) {
        battle.damage.applied(stones[i].hp,totals[i],attributed[i]);
        stones[i].hp -= totals[i];
    }
    for (const auto& hit : growth) {
        auto& stone = stones[hit.first];
        if (stone.hp > 0.0) {
            stone.rockGrowth = std::min(30.0, stone.rockGrowth + 5.0);
        }
    }
}

void removeFallen(BattleState& battle) {
    std::erase_if(battle.stones, [&](const StoneState& stone) {
        if (stone.hp <= 0.0) {
            battle.recordRemoval(stone, RemovalReason::Health);
            return true;
        }
        return false;
    });
}

void removeOrphanTrails(BattleState& battle) {
    std::erase_if(battle.materialBattle.trails, [&](const StoneTrail& trail) {
        return std::none_of(battle.stones.begin(), battle.stones.end(),
            [&](const StoneState& stone) { return stone.id == trail.owner; });
    });
}

std::vector<Position> hull(std::vector<Position> points) {
    std::sort(points.begin(), points.end(), [](Position a, Position b) {
        return std::tie(a.x, a.y) < std::tie(b.x, b.y);
    });
    points.erase(std::unique(points.begin(), points.end(), [](Position a, Position b) {
        return a.x == b.x && a.y == b.y;
    }), points.end());
    if (points.size() < 3) {
        return points;
    }
    const auto half = [](auto first, auto last) {
        std::vector<Position> edge;
        for (; first != last; ++first) {
            while (edge.size() >= 2 && cross(edge[edge.size() - 2], edge.back(), *first) <= 0.0) {
                edge.pop_back();
            }
            edge.push_back(*first);
        }
        edge.pop_back();
        return edge;
    };
    auto lower = half(points.begin(), points.end());
    const auto upper = half(points.rbegin(), points.rend());
    lower.insert(lower.end(), upper.begin(), upper.end());
    return lower;
}

bool insideField(const StoneState& target, const std::vector<Position>& points) {
    if (points.size() == 2) {
        return segmentDistance(target.position, points.front(), points.back()) <= target.radius + 8.0;
    }
    bool inside = true;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Position a = points[i], b = points[(i + 1) % points.size()];
        if (segmentDistance(target.position, a, b) <= target.radius) {
            return true;
        }
        inside = inside && cross(a, b, target.position) >= 0.0;
    }
    return inside;
}

bool timedTick(std::size_t& ticks, bool present) {
    if (!present) {
        ticks = 0;
        return false;
    }
    if (++ticks < tickInterval) {
        return false;
    }
    ticks = 0;
    return true;
}

}

int level(const BattleState& battle, const StoneState& stone) {
    const auto index = static_cast<std::size_t>(stone.material);
    return stone.team == Team::Player ? battle.playerGrowth.materialLevels[index] : battle.enemyMaterialLevels[index];
}

double segmentDistance(Position point, Position from, Position to) {
    const Position offset{to.x - from.x, to.y - from.y};
    const Position relative{point.x - from.x, point.y - from.y};
    const double lengthSquared = offset.x * offset.x + offset.y * offset.y;
    const double progress = lengthSquared == 0.0 ? 0.0 :
        std::clamp((relative.x * offset.x + relative.y * offset.y) / lengthSquared, 0.0, 1.0);
    return std::hypot(relative.x - progress * offset.x, relative.y - progress * offset.y);
}

double mass(const BattleState& battle, const StoneState& stone) {
    const double teamBonus = stone.team == Team::Player ? battle.playerGrowth.resistance : 0.0;
    const double rock = stone.material == StoneMaterial::Rock ? (level(battle, stone) >= 3 ? 30.0 : 20.0) : 0.0;
    double iceTrail = 0.0;
    double iceZone = 0.0;
    for (const auto& owner : battle.stones) {
        if (owner.material != StoneMaterial::Ice || owner.team != stone.team) {
            continue;
        }
        const double factor = level(battle, owner) >= 3 ? 1.5 : 1.0;
        if (owner.iceZone && distance(stone.position, owner.position) <= abilityRadius(battle, owner) + stone.radius) {
            iceZone = std::max(iceZone, 7.0 * factor);
        }
        for (const auto& trail : battle.materialBattle.trails) {
            if (trail.owner == owner.id && segmentDistance(stone.position, trail.from, trail.to) <= stone.radius + 8.0) {
                iceTrail = std::max(iceTrail, 5.0 * factor);
                break;
            }
        }
    }
    const double resistance = std::clamp(stone.baseResistance + teamBonus + rock + stone.rockGrowth + stone.resistBuff +
        iceTrail + iceZone + stone.iceContact, 0.0, 100.0);
    return (stone.boss ? 3.0 : 1.0) * (1.0 + resistance / 50.0);
}

void resetStone(StoneState& stone) {
    stone.rockGrowth = 0.0;
    stone.pushBuff = 0.0;
    stone.resistBuff = 0.0;
    stone.corrosionTier = 0;
    stone.corrosionExpires = 0;
    stone.iceContact = 0.0;
    stone.iceContactExpires = 0;
    stone.iceZone = false;
    stone.shock.reset();
}

void appendTrail(BattleState& battle, const StoneState& stone, Position previous) {
    if ((stone.material != StoneMaterial::Fire && stone.material != StoneMaterial::Ice) ||
        level(battle, stone) < 1 || distance(stone.position, previous) < 0.00001) {
        return;
    }
    auto& trails = battle.materialBattle.trails;
    const auto last = std::find_if(trails.rbegin(), trails.rend(),
        [&stone](const StoneTrail& trail) { return trail.owner == stone.id; });
    if (last != trails.rend() && last->to.x == previous.x && last->to.y == previous.y &&
        std::abs(cross(last->from, previous, stone.position)) < 1e-8 &&
        (previous.x - last->from.x) * (stone.position.x - previous.x) +
            (previous.y - last->from.y) * (stone.position.y - previous.y) >= 0.0) {
        last->to = stone.position;
    } else {
        trails.push_back({stone.id, previous, stone.position});
    }
}

void resolveContacts(BattleState& battle, const std::vector<std::pair<std::size_t, std::size_t>>& contacts,
                     std::vector<Damage>& damage) {
    auto& stones = battle.stones;
    std::vector<double> heals(stones.size());
    std::vector<int> corrosion(stones.size());
    const auto contact = [&](std::size_t source, std::size_t target) {
        const auto& a = stones[source];
        auto& b = stones[target];
        const int tier = level(battle, a);
        const bool friendly = a.team == b.team;
        switch (a.material) {
        case StoneMaterial::Fire:
            if (!friendly && once(battle, a.material, a.id, b.id)) {
                damage.push_back({source, target, tier >= 3 ? 9.6 : 8.0, DamageKind::Fire});
            }
            break;
        case StoneMaterial::Water:
            if (friendly && once(battle, a.material, a.id, b.id)) {
                heals[target] += tier >= 3 ? 18.0 : 10.0;
            }
            break;
        case StoneMaterial::Glass:
            if (!friendly && once(battle, a.material, a.id, b.id)) {
                const int inflicted = a.id == battle.launchedStoneId && tier >= 2 ? 2 : 1;
                corrosion[target] = std::max(corrosion[target], inflicted);
            }
            break;
        case StoneMaterial::Ice:
            if (friendly && once(battle, a.material, a.id, b.id)) {
                b.iceContact = std::max(b.iceContact, tier >= 3 ? 12.0 : 8.0);
                b.iceContactExpires = std::max(b.iceContactExpires,
                    b.completedActions + (b.id == battle.launchedStoneId ? 2 : 1));
            }
            break;
        case StoneMaterial::Electric:
            if (!friendly && once(battle, a.material, a.id, b.id) && !b.shock) {
                b.shock = ShockState{a.team, tier >= 1, battle.materialBattle.action};
            }
            break;
        default: break;
        }
    };
    for (const auto& [a, b] : contacts) {
        contact(a, b);
        contact(b, a);
    }

    // Direct shocks must be available before relays are evaluated.
    const auto relay = [&](StoneState& a, StoneState& b) {
        if (a.team == b.team && a.shock && a.shock->canRelay &&
            a.shock->expiresAfterAction == battle.materialBattle.action &&
            once(battle, StoneMaterial::Electric, a.id, b.id, 1) && !b.shock) {
            b.shock = ShockState{a.shock->sourceTeam, false, battle.materialBattle.action + 1};
        }
    };
    for (const auto& [a, b] : contacts) {
        relay(stones[a], stones[b]);
        relay(stones[b], stones[a]);
    }

    removeOrphanTrails(battle);
    const auto& trails = battle.materialBattle.trails;
    for (std::size_t i = 0; i < stones.size(); ++i) {
        const auto& a = stones[i];
        if (a.material != StoneMaterial::Fire) {
            continue;
        }
        for (std::size_t j = 0; j < stones.size(); ++j) {
            const auto& b = stones[j];
            if (a.team != b.team && std::any_of(trails.begin(), trails.end(), [&](const StoneTrail& trail) {
                return trail.owner == a.id && segmentDistance(b.position, trail.from, trail.to) <= b.radius + 8.0;
            }) && once(battle, StoneMaterial::Fire, a.id, b.id, 1)) {
                damage.push_back({i, j, level(battle, a) >= 3 ? 7.2 : 6.0});
            }
        }
    }

    applyDamage(battle, damage);
    for (std::size_t i = 0; i < stones.size(); ++i) {
        auto& stone = stones[i];
        if (stone.hp <= 0.0) {
            continue;
        }
        if (heals[i] > 0.0) {
            stone.hp = std::min(battleMaxHP(battle, stone), stone.hp + heals[i]);
        }
        if (corrosion[i] > 0 && corrosion[i] >= stone.corrosionTier) {
            stone.corrosionTier = corrosion[i];
            stone.corrosionExpires = stone.completedActions + (stone.id == battle.launchedStoneId ? 2 : 1);
        }
    }
    removeFallen(battle);
}

void stepTimedEffects(BattleState& battle) {
    const auto& stones = battle.stones;
    std::vector<Damage> damage;
    const bool ice = std::any_of(stones.begin(), stones.end(), [](const StoneState& stone) { return stone.iceZone; });
    if (timedTick(battle.materialBattle.iceTicks, ice)) {
        for (std::size_t i = 0; i < stones.size(); ++i) {
            const auto& target = stones[i];
            if (std::any_of(stones.begin(), stones.end(), [&](const StoneState& owner) {
                return owner.iceZone && owner.team != target.team &&
                    distance(owner.position, target.position) <= abilityRadius(battle, owner) + target.radius;
            })) {
                damage.push_back({0, i, 1.0});
            }
        }
        applyDamage(battle, damage);
        removeFallen(battle);
        damage.clear();
    }

    struct Field { Team team; std::vector<Position> points; };
    std::vector<Field> fields;
    bool shock = false;
    for (const auto& owner : stones) {
        shock = shock || owner.shock.has_value();
        if (owner.material != StoneMaterial::Electric || level(battle, owner) < 2) {
            continue;
        }
        const double reach = level(battle, owner) >= 3 ? 160.0 : 100.0;
        std::vector<Position> points;
        for (const auto& member : stones) {
            if (member.team == owner.team && member.material == StoneMaterial::Electric &&
                distance(member.position, owner.position) <= reach + member.radius) {
                points.push_back(member.position);
            }
        }
        if (points.size() >= 2) {
            auto boundary = hull(std::move(points));
            if (boundary.size() >= 2) {
                fields.push_back({owner.team, std::move(boundary)});
            }
        }
    }
    if (timedTick(battle.materialBattle.electricTicks, shock || !fields.empty())) {
        for (std::size_t i = 0; i < stones.size(); ++i) {
            const auto& target = stones[i];
            if (target.shock) {
                damage.push_back({0, i, 1.0});
            }
            if (std::any_of(fields.begin(), fields.end(), [&](const Field& field) {
                return field.team != target.team && insideField(target, field.points);
            })) {
                damage.push_back({0, i, 2.0});
            }
        }
        applyDamage(battle, damage);
        removeFallen(battle);
    }
}

void applyEndAbility(BattleState& battle) {
    const auto actor = std::find_if(battle.stones.begin(), battle.stones.end(), [&](const StoneState& stone) {
        return stone.id == battle.launchedStoneId;
    });
    if (actor == battle.stones.end()) {
        return;
    }
    const double reach = abilityRadius(battle, *actor);
    if (reach == 0.0) {
        return;
    }
    if (actor->material == StoneMaterial::Ice) {
        actor->iceZone = true;
        return;
    }
    std::vector<Damage> damage;
    for (std::size_t i = 0; i < battle.stones.size(); ++i) {
        auto& target = battle.stones[i];
        const double gap = distance(actor->position, target.position);
        if (target.team == actor->team || gap > reach + target.radius) {
            continue;
        }
        if (actor->material == StoneMaterial::Fire) {
            damage.push_back({0, i, level(battle, *actor) >= 3 ? 21.6 : 18.0});
        } else {
            const double force = 180.0 / mass(battle, target);
            const Position direction = gap == 0.0 ? Position{target.id > actor->id ? 1.0 : -1.0, 0.0} :
                Position{(target.position.x - actor->position.x) / gap, (target.position.y - actor->position.y) / gap};
            target.velocity.x += direction.x * force;
            target.velocity.y += direction.y * force;
            target.stillSeconds = 0.0;
        }
    }
    applyDamage(battle, damage);
    removeFallen(battle);
}

void finishAction(BattleState& battle, StoneState* actor) {
    if (actor) {
        ++actor->completedActions;
        actor->pushBuff = 0.0;
        if (actor->completedActions >= actor->corrosionExpires) {
            actor->corrosionTier = 0;
        }
        if (actor->completedActions >= actor->iceContactExpires) {
            actor->iceContact = 0.0;
        }
    }
    for (auto& stone : battle.stones) {
        if (stone.shock && battle.materialBattle.action >= stone.shock->expiresAfterAction) {
            stone.shock.reset();
        }
    }
    removeOrphanTrails(battle);
}

void clearStage(BattleState& battle) {
    battle.materialBattle = {};
    battle.materialContacts.clear();
    for (auto& stone : battle.stones) {
        resetStone(stone);
    }
}

}

namespace altang {

bool useBattleActive(BattleState& battle, ActiveItem item, std::size_t actorId) {
    auto& charges = battle.playerGrowth.activeCharges;
    const auto index = static_cast<std::size_t>(item);
    if (battle.paused || battle.phase != BattlePhase::AwaitingAction || battle.currentTurn != Team::Player ||
        index >= charges.size() || charges[index] <= 0 || battle.actionIndex >= battle.actionQueue.size() ||
        battle.actionQueue[battle.actionIndex].stoneId != actorId) {
        return false;
    }
    const auto actor = std::find_if(battle.stones.begin(), battle.stones.end(), [actorId](const StoneState& stone) {
        return stone.id == actorId && stone.team == Team::Player && stone.hp > 0.0;
    });
    if (actor == battle.stones.end() || actor->activeUsed) {
        return false;
    }
    switch (item) {
    case ActiveItem::Heal:
        if (actor->hp >= battleMaxHP(battle, *actor)) {
            return false;
        }
        actor->hp = std::min(battleMaxHP(battle, *actor), actor->hp + 20.0);
        break;
    case ActiveItem::Push: actor->pushBuff = 10.0; break;
    case ActiveItem::Resist: actor->resistBuff = 15.0; break;
    }
    --charges[index];
    actor->activeUsed = true;
    return true;
}

}
