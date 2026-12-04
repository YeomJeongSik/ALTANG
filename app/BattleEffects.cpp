#include "BattleEffects.h"
#include "../vfx/effect_particle.h"
#include "game/BattleMaterials.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>
namespace altang {
namespace {
constexpr const char* materialNames[]{"none","fire","water","glass","rock","ice","electric"};
constexpr double firePillarSeconds = .85;
constexpr double fireStrikeSeconds = .5;
constexpr double fireStrikePlaneScale = 2.0;
constexpr double waterWaveSeconds = .72;
constexpr double waterPushSeconds = .46;
constexpr double waterHealSeconds = 1.0;
constexpr double waterHealNumberSeconds = .70;
constexpr double electricRelayTravelSeconds = .16;
constexpr double electricRelaySeconds = .26;
constexpr double fireTrailSpreadSeconds = .45;
constexpr double fireTrailLowerSeconds = .55;

bool hasTrail(const BattleState& battle, std::size_t owner) {
    const auto& trails = battle.materialBattle.trails;
    return std::any_of(trails.begin(),trails.end(),[owner](const StoneTrail& trail) {return trail.owner == owner;});
}

std::string numberLabel(double delta) {
    std::ostringstream label;
    label << (delta > 0 ? "+" : "−") << std::fixed << std::setprecision(1) << std::abs(delta);
    return label.str();
}
}
void BattleEffects::begin(std::uint64_t generation){generation_=generation;clock_=settleUntil_=0;lastCore_=sequence_=0;previousCount_=0;events_.clear();fireTrails_.clear();sounds_.clear();soundScope_={};}
void BattleEffects::restore(std::uint64_t generation,const BattleState& battle,double clock){
    begin(generation);clock_=clock;lastCore_=battle.eventSequence;
    std::set<std::size_t> restored;
    for (auto event = battle.events.rbegin(); event != battle.events.rend(); ++event) {
        if (event->stage == battle.stage && event->kind == BattleEventKind::FireTrailEnd &&
            hasTrail(battle,event->stoneId) && restored.insert(event->stoneId).second) {
            addFireTrail(battle,*event,clock);
        }
    }
}
void BattleEffects::sound(const BattleState& battle,std::size_t id,StoneMaterial material,double clock){
    const std::array scope{battle.round,battle.actionIndex,battle.materialBattle.action};if(scope!=soundScope_){soundScope_=scope;sounds_.clear();}
    if(material==StoneMaterial::None||!sounds_.emplace(id,material).second)return;
    const StoneState* unit=nullptr;for(const auto& stone:battle.stones)if(stone.id==id)unit=&stone;
    if(!unit)for(std::size_t i=0;i<previousCount_;i++)if(previous_[i].id==id)unit=&previous_[i];if(!unit)return;
    add({{"kind","ability"},{"id",id},{"x",unit->position.x},{"y",unit->position.y},{"r",unit->radius},{"at",clock},{"text",materialNames[static_cast<unsigned>(material)]}});
}
void BattleEffects::advance(double seconds){if(!std::isfinite(seconds)||seconds<0)throw std::runtime_error("EFFECT_TIME");clock_+=seconds;std::erase_if(events_,[&](const Event& event){return clock_-event.born>=event.life;});}
void BattleEffects::add(Json payload,double life,double lag){
    if(events_.size()>=4096)events_.erase(events_.begin());
    settleUntil_=std::max(settleUntil_,clock_-lag+life+.25);
    payload["nativeSequence"]=++sequence_;events_.push_back({std::move(payload),clock_-lag,life});
}
void BattleEffects::addFireTrail(const BattleState& battle,const BattleEvent& event,double clock){
    const auto start = std::find_if(battle.events.rbegin(), battle.events.rend(), [&](const BattleEvent& entry) {
        return entry.sequence < event.sequence && entry.stage == event.stage &&
            entry.kind == BattleEventKind::FireTrailStart && entry.stoneId == event.stoneId;
    });
    if (start == battle.events.rend()) return;

    Json points = Json::array();
    const auto append = [&](Position point) {
        const Json value = {point.x,point.y};
        if (points.empty() || points.back() != value) points.push_back(value);
    };
    append(start->position);
    for (auto entry = start.base(); entry->sequence < event.sequence; ++entry) {
        if (entry->kind == BattleEventKind::Contact && (entry->stoneId == event.stoneId || entry->otherStoneId == event.stoneId)) {
            append(entry->position);
        }
    }
    append(event.position);
    if (points.size() < 2) return;

    const double lag = double(battle.eventTick - event.tick) * motionStepSeconds;
    fireTrails_.push_back({{{"kind","fire-trail"},{"id",event.stoneId},{"r",event.radius},{"points",std::move(points)},
                            {"at",std::max(0.0,clock-lag)},{"spread",fireTrailSpreadSeconds},{"nativeSequence",++sequence_}},
                           clock_ - lag,event.stoneId,event.stage,{}});
}
void BattleEffects::before(const BattleState& battle){
    previousCount_=std::min(battle.stones.size(),previous_.size());for(std::size_t i=0;i<previousCount_;++i)previous_[i]=battle.stones[i];
    endAbility_=battle.endAbilityApplied;
}
void BattleEffects::after(const BattleState& battle,double clock){
    for(std::size_t i=0;i<previousCount_;++i){const auto& before=previous_[i];const auto found=std::find_if(battle.stones.begin(),battle.stones.end(),[&](const StoneState& stone){return stone.id==before.id;});
        const auto removed=std::find_if(battle.events.rbegin(),battle.events.rend(),[&](const BattleEvent& e){return e.stoneId==before.id&&e.kind==BattleEventKind::Removed&&e.tick==battle.eventTick;});
        if(found==battle.stones.end()&&removed==battle.events.rend())continue;
        const bool lost=found==battle.stones.end();const auto position=lost?removed->position:found->position;const double radius=lost?removed->radius:found->radius;
        const auto team=lost?removed->team:found->team;const auto material=lost?removed->material:found->material;
        const double after=lost&&removed->removalReason==RemovalReason::FieldOut?before.hp:lost?0:std::max(0.0,found->hp);
        double delta=after-before.hp;
        if (delta > 0.0) {
            const auto heal = std::find_if(battle.events.rbegin(),battle.events.rend(),[&](const BattleEvent& event){
                return event.tick == battle.eventTick && event.stoneId == before.id && event.kind == BattleEventKind::WaterHeal;
            });
            if (heal != battle.events.rend()) delta = std::max(0.0,delta - heal->amount);
        }
        if(std::abs(delta)>1e-8){add({{"kind","number"},{"id",before.id},{"x",position.x},{"y",position.y},{"r",radius},{"side",team==Team::Player?"P":"E"},{"mat",materialNames[static_cast<unsigned>(material)]},{"at",clock},{"text",numberLabel(delta)},{"value",std::abs(delta)},{"damage",delta<0}});}
        if(delta>0)sound(battle,before.id,StoneMaterial::Water,clock);
        if(!lost){if(found->corrosionTier>before.corrosionTier)sound(battle,before.id,StoneMaterial::Glass,clock);if(found->iceContact>before.iceContact)sound(battle,before.id,StoneMaterial::Ice,clock);if(found->rockGrowth>before.rockGrowth)sound(battle,before.id,StoneMaterial::Rock,clock);if(!before.shock&&found->shock)sound(battle,before.id,StoneMaterial::Electric,clock);}
    }
    if(!endAbility_&&battle.endAbilityApplied)for(const auto& stone:battle.stones)if(stone.id==battle.launchedStoneId&&(stone.material==StoneMaterial::Fire||stone.material==StoneMaterial::Ice||stone.material==StoneMaterial::Electric)&&materials::level(battle,stone)>=2)sound(battle,stone.id,stone.material,clock);
}
Json BattleEffects::snapshot(const BattleState& battle,std::uint64_t generation,double clock){
    if(generation!=generation_){begin(generation);clock_=clock;}
    std::set<std::pair<std::uint64_t,std::size_t>> fireStrikeStones;
    std::set<std::pair<std::uint64_t,std::size_t>> fireStrikeSounds;
    for(const auto& event:battle.events){
        if(event.sequence<=lastCore_)continue;lastCore_=event.sequence;if(event.stage!=battle.stage)continue;
        if (event.kind == BattleEventKind::FireTrailStart) {
            for (auto& trail : fireTrails_) {
                if (trail.owner == event.stoneId && !trail.lowerAt) {
                    const double lag = double(battle.eventTick - event.tick) * motionStepSeconds;
                    trail.lowerAt = std::max(clock_ - lag,trail.born + fireTrailSpreadSeconds);
                }
            }
            continue;
        }
        if (event.kind == BattleEventKind::FireTrailEnd) {
            addFireTrail(battle,event,clock);
            continue;
        }
        if (event.kind == BattleEventKind::WaterHeal) {
            const double lag = double(battle.eventTick - event.tick) * motionStepSeconds;
            if (lag < waterHealSeconds) {
                const double at = std::max(0.0,clock-lag);
                add({{"kind","water-heal"},{"id",event.stoneId},{"x",event.position.x},{"y",event.position.y},
                     {"r",event.radius},{"at",at},{"duration",waterHealSeconds}},waterHealSeconds,lag);
                add({{"kind","number"},{"id",event.stoneId},{"x",event.position.x},{"y",event.position.y},
                     {"r",event.radius},{"side",event.team==Team::Player?"P":"E"},{"mat","water"},{"at",at},
                     {"text",numberLabel(event.amount)},{"value",event.amount},{"damage",false}},waterHealNumberSeconds,lag);
                sound(battle,event.stoneId,StoneMaterial::Water,at);
            }
            continue;
        }
        if (event.kind == BattleEventKind::RockResist || event.kind == BattleEventKind::RockReflect) {
            const double lag = double(battle.eventTick - event.tick) * motionStepSeconds;
            if (lag < vfx::stoneShieldSeconds) {
                add({{"kind","stone-shield"},{"id",event.stoneId},{"x",event.position.x},{"y",event.position.y},
                     {"r",event.radius},{"dx",event.velocity.x},{"dy",event.velocity.y},
                     {"spikes",event.kind == BattleEventKind::RockReflect},{"at",std::max(0.0,clock-lag)},
                     {"duration",vfx::stoneShieldSeconds}},vfx::stoneShieldSeconds,lag);
            }
            continue;
        }
        if (event.kind == BattleEventKind::ElectricRelay) {
            const double lag = double(battle.eventTick - event.tick) * motionStepSeconds;
            if (lag < electricRelaySeconds) {
                add({{"kind","electric-relay"},{"id",event.stoneId},{"otherId",event.otherStoneId},
                     {"x",event.position.x},{"y",event.position.y},{"at",std::max(0.0,clock-lag)},
                     {"travel",electricRelayTravelSeconds},{"duration",electricRelaySeconds}},electricRelaySeconds,lag);
            }
            continue;
        }
        if (event.kind == BattleEventKind::WaterWave) {
            const double lag = double(battle.eventTick - event.tick) * motionStepSeconds;
            if (lag < waterWaveSeconds) {
                add({{"kind","water-wave"},{"id",event.stoneId},{"x",event.position.x},{"y",event.position.y},
                     {"r",materials::waterWaveRadius},{"stoneRadius",event.radius},{"at",std::max(0.0,clock-lag)},
                     {"duration",waterWaveSeconds}},waterWaveSeconds,lag);
            }
            continue;
        }
        if (event.kind == BattleEventKind::WaterPush) {
            const double lag = double(battle.eventTick - event.tick) * motionStepSeconds;
            if (lag < waterPushSeconds) {
                add({{"kind","water-push"},{"id",event.stoneId},{"x",event.position.x},{"y",event.position.y},
                     {"stoneRadius",event.radius},{"vx",event.velocity.x},{"vy",event.velocity.y},
                     {"at",std::max(0.0,clock-lag)},{"duration",waterPushSeconds}},waterPushSeconds,lag);
            }
            continue;
        }
        if (event.kind == BattleEventKind::FirePillar) {
            const double lag = double(battle.eventTick - event.tick) * motionStepSeconds;
            if (lag < firePillarSeconds) {
                add({{"kind","fire-pillar"},{"id",event.stoneId},{"x",event.position.x},{"y",event.position.y},
                     {"r",materials::firePillarRadius},{"at",std::max(0.0,clock-lag)},
                     {"duration",firePillarSeconds}},firePillarSeconds,lag);
            }
            continue;
        }
        if (event.kind == BattleEventKind::FireIgnition) {
            const double lag = double(battle.eventTick - event.tick) * motionStepSeconds;
            if (lag < fireStrikeSeconds) {
                const double length = std::hypot(event.velocity.x,event.velocity.y);
                const double radius = board::normalStoneRadius;
                const double halfLength = radius * fireStrikePlaneScale;
                const Position offset = length > 1e-6
                    ? Position{event.velocity.x * halfLength / length,event.velocity.y * halfLength / length}
                    : Position{halfLength,0.0};
                const double at = std::max(0.0,clock-lag);
                const auto addStrike = [&](std::size_t id, Position center) {
                    if (!fireStrikeStones.emplace(event.tick,id).second) return;
                    add({{"kind","fire-strike"},{"id",id},{"x",center.x},{"y",center.y},{"r",radius},
                         {"at",at},{"duration",fireStrikeSeconds},{"spread",.065},{"planeScale",fireStrikePlaneScale},
                         {"points",{{center.x-offset.x,center.y-offset.y},{center.x+offset.x,center.y+offset.y}}}},
                        fireStrikeSeconds,lag);
                };
                addStrike(event.stoneId,event.position);
                if (event.otherPosition) addStrike(event.otherStoneId,*event.otherPosition);
                if (fireStrikeSounds.emplace(event.tick,event.stoneId).second && lag < fireIgnitionSeconds) {
                    add({{"kind","ability"},{"id",event.stoneId},{"x",event.position.x},{"y",event.position.y},
                         {"at",at},{"text","fire-ignition"}},fireIgnitionSeconds,lag);
                }
            }
            continue;
        }
        const char* kind=event.kind==BattleEventKind::Contact?"contact":event.kind==BattleEventKind::Removed?(event.removalReason==RemovalReason::FieldOut?"out":"break"):event.kind==BattleEventKind::BossLaunch?"hand":event.kind==BattleEventKind::BossBurst?"boss-burst":nullptr;
        if(!kind)continue;const double life=event.kind==BattleEventKind::BossBurst?1.2:event.kind==BattleEventKind::Removed?.8:.6,lag=double(battle.eventTick-event.tick)*motionStepSeconds;
        if(lag>=life)continue;
        const double at=std::max(0.0,clock-lag);double damage=0;
        if(event.kind==BattleEventKind::Contact)for(const auto& previous:events_)if(previous.payload.value("kind","")=="number"&&previous.payload.value("damage",false)&&std::abs(previous.payload.value("at",0.)-at)<1e-6&&(previous.payload.at("id")==event.stoneId||previous.payload.at("id")==event.otherStoneId))damage+=previous.payload.value("value",0.);
        add({{"kind",kind},{"id",event.stoneId},{"otherId",event.otherStoneId},{"value",damage},{"x",event.position.x},{"y",event.position.y},{"r",event.radius},{"side",event.team==Team::Player?"P":"E"},{"mat",materialNames[static_cast<unsigned>(event.material)]},{"at",at},{"vx",event.velocity.x},{"vy",event.velocity.y},{"coreSequence",event.sequence},{"coreTick",event.tick}},life,lag);
    }
    Json effects=Json::array(),ages=Json::object(),presentation={{"active",false}};
    std::erase_if(fireTrails_,[&](const FireTrail& trail){
        return trail.stage != battle.stage || (trail.lowerAt && clock_ >= *trail.lowerAt + fireTrailLowerSeconds);
    });
    for (auto& trail : fireTrails_) {
        if (!trail.lowerAt && !hasTrail(battle,trail.owner)) {
            trail.lowerAt = std::max(clock_,trail.born + fireTrailSpreadSeconds);
        }
        const double remainingHeight = trail.lowerAt
            ? 1.0 - std::clamp((clock_ - *trail.lowerAt) / fireTrailLowerSeconds,0.0,1.0)
            : 1.0;
        trail.payload["remainingHeight"] = remainingHeight;
        effects.push_back(trail.payload);
        ages[std::to_string(trail.payload.at("nativeSequence").get<std::uint64_t>())] = std::max(0.0,clock_ - trail.born);
        settleUntil_ = std::max(settleUntil_,trail.lowerAt ? *trail.lowerAt + fireTrailLowerSeconds : clock_);
    }
    if (battle.phase == BattlePhase::Moving && !battle.endAbilityApplied &&
        std::all_of(battle.stones.begin(),battle.stones.end(),[](const StoneState& stone){return stone.stillSeconds > 0;})) {
        const auto actor = std::find_if(battle.stones.begin(),battle.stones.end(),[&](const StoneState& stone){
            return stone.id == battle.launchedStoneId;
        });
        if (actor != battle.stones.end() && actor->material == StoneMaterial::Fire && materials::level(battle,*actor) >= 2) {
            effects.push_back({{"kind","fire-pillar-rim"},{"x",actor->position.x},{"y",actor->position.y},
                               {"r",materials::firePillarRadius},{"at",clock}});
        }
    }
    for(const auto& event:events_){const double age=std::max(0.0,clock_-event.born);if(age>=event.life)continue;effects.push_back(event.payload);ages[std::to_string(event.payload.at("nativeSequence").get<std::uint64_t>())]=age;
        if(event.payload.at("kind")=="boss-burst")presentation={{"active",true},{"id",event.payload.at("nativeSequence")},{"x",event.payload.at("x")},{"y",event.payload.at("y")},{"elapsed",age},{"duration",event.life},{"scale",1}};
    }
    for(const auto& trail:battle.materialBattle.trails){const auto owner=std::find_if(battle.stones.begin(),battle.stones.end(),[&](const StoneState& s){return s.id==trail.owner;});if(owner==battle.stones.end())continue;effects.push_back({{"kind","trail"},{"owner",trail.owner},{"mat",materialNames[static_cast<unsigned>(owner->material)]},{"x",trail.from.x},{"y",trail.from.y},{"x2",trail.to.x},{"y2",trail.to.y},{"at",clock}});}
    for(const auto& stone:battle.stones)if(stone.iceZone){const auto level=stone.team==Team::Player?battle.playerGrowth.materialLevels[5]:battle.enemyMaterialLevels[5];effects.push_back({{"kind","ice-zone"},{"owner",stone.id},{"x",stone.position.x},{"y",stone.position.y},{"value",level>=3?100:60},{"at",clock}});}
    Json magneticFields=Json::array();
    for (const auto& field : materials::magneticFields(battle)) {
        Json points=Json::array();
        for (const auto& point : field.points) points.push_back({{"x",point.x},{"y",point.y}});
        magneticFields.push_back({{"side",field.team==Team::Player?"P":"E"},{"points",std::move(points)},
                                  {"seed",double(field.stoneIds[0])*6.7+double(field.stoneIds[1])*11.9}});
    }
    return {{"effects",effects},{"effectAges",ages},{"presentation",presentation},{"eventSequence",lastCore_},
            {"magneticFields",std::move(magneticFields)},{"visualClock",std::max(clock,std::min(clock_,settleUntil_))}};
}
}
