#include "game/BattleMaterials.h"

#include <algorithm>
#include <cmath>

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
    case StoneMaterial::Fire: return firePillarRadius;
    case StoneMaterial::Ice:
    case StoneMaterial::Water: return waterWaveRadius;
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
        // A delayed fire strike can settle after its attacker has left the board.
        const Team opponent = target.team == Team::Player ? Team::Enemy : Team::Player;
        const Team sourceTeam = hit.kind == DamageKind::Other || hit.source >= stones.size()
            ? opponent : stones[hit.source].team;
        attributed[hit.target][sourceTeam==Team::Player?0:1]+=amount;
        if (target.material == StoneMaterial::Rock && hit.kind != DamageKind::Other) {
            const int tier = level(battle, target);
            if (tier >= 1 && hit.source < stones.size()) {
                totals[hit.source] += amount * 0.2;
                attributed[hit.source][target.team==Team::Player?0:1]+=amount * 0.2;
                const auto& source = stones[hit.source];
                const Position direction{source.position.x - target.position.x, source.position.y - target.position.y};
                battle.recordEvent(BattleEventKind::RockReflect, target, source.id, std::nullopt,
                                   RemovalReason::None, direction);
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
    stone.corrosionSourceId = 0;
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

void resolveContacts(BattleState& battle, const std::vector<StoneContact>& contacts,
                     std::vector<Damage>& damage) {
    auto& stones = battle.stones;
    std::vector<double> heals(stones.size());
    struct CorrosionImpact {int tier{};std::size_t sourceId{};};
    std::vector<CorrosionImpact> corrosion(stones.size());
    const auto contact = [&](std::size_t source, std::size_t target, bool directDamage) {
        const auto& a = stones[source];
        auto& b = stones[target];
        const int tier = level(battle, a);
        const bool friendly = a.team == b.team;
        switch (a.material) {
        case StoneMaterial::Fire:
            if (!friendly && once(battle, a.material, a.id, b.id)) {
                battle.materialBattle.fireHits.push_back({a.id, b.id, tier >= 3 ? 9.6 : 8.0, a.position});
            }
            break;
        case StoneMaterial::Water:
            if (friendly && once(battle, a.material, a.id, b.id)) {
                const double amount = tier >= 3 ? 18.0 : 10.0;
                if (a.id == battle.launchedStoneId) {
                    battle.materialBattle.waterHeals.push_back({b.id,amount});
                } else {
                    heals[target] += amount;
                }
            }
            break;
        case StoneMaterial::Glass:
            if (!friendly && once(battle, a.material, a.id, b.id)) {
                const int inflicted = a.id == battle.launchedStoneId && tier >= 2 ? 2 : 1;
                if (inflicted >= corrosion[target].tier) {
                    corrosion[target] = {inflicted,a.id};
                }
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
            if (!friendly && directDamage && a.id == battle.launchedStoneId) {
                b.shock = ShockState{a.id, tier >= 1 ? battle.materialBattle.action : 0, false};
            }
            break;
        default: break;
        }
    };
    for (const auto& collision : contacts) {
        contact(collision.first,collision.second,collision.directDamage);
        contact(collision.second,collision.first,collision.directDamage);
    }
    const auto showRockResistance = [&](const StoneState& source, const StoneState& target, bool directDamage) {
        if (target.material != StoneMaterial::Rock ||
            (directDamage && source.id == battle.launchedStoneId && level(battle, target) >= 1) ||
            !once(battle, StoneMaterial::Rock, source.id, target.id)) return;
        const Position direction{source.position.x - target.position.x, source.position.y - target.position.y};
        battle.recordEvent(BattleEventKind::RockResist, target, source.id, std::nullopt,
                           RemovalReason::None, direction);
    };
    for (const auto& collision : contacts) {
        const auto& first = stones[collision.first];
        const auto& second = stones[collision.second];
        if (collision.firstApproaching) showRockResistance(first, second, collision.directDamage);
        if (collision.secondApproaching) showRockResistance(second, first, collision.directDamage);
    }

    // Direct shocks must be available before relays are evaluated.
    const auto relay = [&](StoneState& a, StoneState& b) {
        if (a.team == b.team && a.shock && a.shock->relayAction != 0 &&
            a.shock->relayAction == battle.materialBattle.action &&
            once(battle, StoneMaterial::Electric, a.id, b.id, 1) && !b.shock) {
            b.shock = ShockState{a.shock->sourceStoneId, 0, true};
            battle.recordEvent(BattleEventKind::ElectricRelay,a,b.id);
        }
    };
    for (const auto& collision : contacts) {
        if (collision.firstApproaching) relay(stones[collision.first],stones[collision.second]);
        if (collision.secondApproaching) relay(stones[collision.second],stones[collision.first]);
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
        if (corrosion[i].tier > 0 && corrosion[i].tier >= stone.corrosionTier) {
            stone.corrosionTier = corrosion[i].tier;
            stone.corrosionSourceId = corrosion[i].sourceId;
        }
    }
    removeFallen(battle);
}

void settleWaterHeals(BattleState& battle) {
    for (const auto& heal : battle.materialBattle.waterHeals) {
        const auto target = std::find_if(battle.stones.begin(),battle.stones.end(),[&](const StoneState& stone){
            return stone.id == heal.targetId;
        });
        if (target != battle.stones.end() && target->hp > 0.0) {
            const double beforeHeal = target->hp;
            target->hp = std::min(battleMaxHP(battle,*target),beforeHeal + heal.amount);
            const double amount = target->hp - beforeHeal;
            if (amount <= 0.0) continue;
            battle.recordEvent(BattleEventKind::WaterHeal,*target,battle.launchedStoneId,
                               std::nullopt,RemovalReason::None,std::nullopt,amount);
        }
    }
    battle.materialBattle.waterHeals.clear();
}

bool settleFireHits(BattleState& battle) {
    const auto& stones = battle.stones;
    std::vector<Damage> damage;
    for (const auto& hit : battle.materialBattle.fireHits) {
        const auto target = std::find_if(stones.begin(), stones.end(), [&](const StoneState& stone) { return stone.id == hit.targetId; });
        if (target == stones.end()) {
            continue;
        }
        const auto source = std::find_if(stones.begin(), stones.end(), [&](const StoneState& stone) { return stone.id == hit.sourceId; });
        damage.push_back({static_cast<std::size_t>(source - stones.begin()), static_cast<std::size_t>(target - stones.begin()), hit.damage, DamageKind::Fire});
        const auto origin = source == stones.end() ? hit.sourcePosition : source->position;
        const Position direction{target->position.x - origin.x, target->position.y - origin.y};
        const std::optional<Position> sourceCenter = source == stones.end() ? std::nullopt : std::optional{origin};
        battle.recordEvent(BattleEventKind::FireIgnition, *target, hit.sourceId, std::nullopt,
                           RemovalReason::None, direction, 0.0, sourceCenter);
    }
    battle.materialBattle.fireHits.clear();
    if (damage.empty()) {
        return false;
    }
    applyDamage(battle, damage);
    removeFallen(battle);
    return true;
}

void settleShock(BattleState& battle) {
    std::vector<Damage> damage;
    for (std::size_t i = 0; i < battle.stones.size(); ++i) {
        const auto& stone = battle.stones[i];
        if (stone.shock) damage.push_back({0,i,1.0});
    }
    if (!damage.empty()) {
        applyDamage(battle,damage);
        removeFallen(battle);
    }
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

    const auto fields = magneticFields(battle);
    for (const auto& field : fields) battle.materialBattle.magneticLinks.insert(field.stoneIds);
    if (fields.empty()) return;
    for (std::size_t i = 0; i < stones.size(); ++i) {
        const auto& target = stones[i];
        const bool touching = std::any_of(fields.begin(),fields.end(),[&](const MagneticField& field) {
            return field.team != target.team &&
                segmentDistance(target.position,field.points[0],field.points[1]) <= target.radius + 8.0;
        });
        constexpr std::size_t magneticDamage = 2;
        if (touching && once(battle,StoneMaterial::Electric,0,target.id,magneticDamage)) {
            damage.push_back({0,i,2.0});
        }
    }
    if (!damage.empty()) {
        applyDamage(battle, damage);
        removeFallen(battle);
    }
}

std::vector<MagneticField> magneticFields(const BattleState& battle) {
    std::vector<MagneticField> fields;
    for (std::size_t i = 0; i < battle.stones.size(); ++i) {
        const auto& first = battle.stones[i];
        const int firstTier = level(battle,first);
        if (first.material != StoneMaterial::Electric || firstTier < 2) continue;
        const double firstReach = firstTier >= 3 ? 160.0 : 100.0;
        for (std::size_t j = i+1; j < battle.stones.size(); ++j) {
            const auto& second = battle.stones[j];
            if (second.team != first.team || second.material != StoneMaterial::Electric) continue;
            const int secondTier = level(battle,second);
            if (secondTier < 2) continue;
            const double secondReach = secondTier >= 3 ? 160.0 : 100.0;
            const std::array stoneIds{std::min(first.id,second.id),std::max(first.id,second.id)};
            if (battle.materialBattle.magneticLinks.contains(stoneIds) ||
                distance(first.position,second.position) <= std::max(firstReach+second.radius,secondReach+first.radius)) {
                const auto positions = first.id == stoneIds[0]
                    ? std::array{first.position,second.position} : std::array{second.position,first.position};
                fields.push_back({first.team,stoneIds,positions});
            }
        }
    }
    return fields;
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
    if (actor->material == StoneMaterial::Fire) {
        battle.recordEvent(BattleEventKind::FirePillar, *actor);
    } else if (actor->material == StoneMaterial::Water) {
        battle.recordEvent(BattleEventKind::WaterWave, *actor);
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
        if (actor->completedActions >= actor->iceContactExpires) {
            actor->iceContact = 0.0;
        }
    }
    for (auto& stone : battle.stones) {
        if (!stone.shock) continue;
        const auto source = stone.shock->sourceStoneId;
        if (std::none_of(battle.stones.begin(),battle.stones.end(),[&](const StoneState& candidate) {
            return candidate.id == source && candidate.hp > 0.0;
        })) stone.shock.reset();
    }
    const auto hasMagneticStone = [&](std::size_t id) {
        return std::any_of(battle.stones.begin(),battle.stones.end(),[&](const StoneState& stone) {
            return stone.id == id && stone.material == StoneMaterial::Electric && level(battle,stone) >= 2;
        });
    };
    std::erase_if(battle.materialBattle.magneticLinks,[&](const auto& ids) {
        return !hasMagneticStone(ids[0]) || !hasMagneticStone(ids[1]);
    });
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
