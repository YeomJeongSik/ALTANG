#include "BattleEffects.h"
#include "game/BattleMaterials.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>
namespace altang {
namespace {constexpr const char* materialNames[]{"none","fire","water","glass","rock","ice","electric"};}
void BattleEffects::begin(std::uint64_t generation){generation_=generation;clock_=settleUntil_=0;lastCore_=sequence_=0;previousCount_=0;events_.clear();sounds_.clear();soundScope_={};}
void BattleEffects::restore(std::uint64_t generation,const BattleState& battle,double clock){begin(generation);clock_=clock;lastCore_=battle.eventSequence;}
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
void BattleEffects::before(const BattleState& battle){
    previousCount_=std::min(battle.stones.size(),previous_.size());for(std::size_t i=0;i<previousCount_;++i)previous_[i]=battle.stones[i];
    contactCount_=battle.materialContacts.size();materialAction_=battle.materialBattle.action;endAbility_=battle.endAbilityApplied;
}
void BattleEffects::after(const BattleState& battle,double clock){
    for(std::size_t i=0;i<previousCount_;++i){const auto& before=previous_[i];const auto found=std::find_if(battle.stones.begin(),battle.stones.end(),[&](const StoneState& stone){return stone.id==before.id;});
        const auto removed=std::find_if(battle.events.rbegin(),battle.events.rend(),[&](const BattleEvent& e){return e.stoneId==before.id&&e.kind==BattleEventKind::Removed&&e.tick==battle.eventTick;});
        if(found==battle.stones.end()&&removed==battle.events.rend())continue;
        const bool lost=found==battle.stones.end();const auto position=lost?removed->position:found->position;const double radius=lost?removed->radius:found->radius;
        const auto team=lost?removed->team:found->team;const auto material=lost?removed->material:found->material;
        const double after=lost&&removed->removalReason==RemovalReason::FieldOut?before.hp:lost?0:std::max(0.0,found->hp),delta=after-before.hp;
        if(std::abs(delta)>1e-8){std::ostringstream label;label<<(delta>0?"+":"−")<<std::fixed<<std::setprecision(1)<<std::abs(delta);add({{"kind","number"},{"id",before.id},{"x",position.x},{"y",position.y},{"r",radius},{"side",team==Team::Player?"P":"E"},{"mat",materialNames[static_cast<unsigned>(material)]},{"at",clock},{"text",label.str()},{"value",std::abs(delta)},{"damage",delta<0}});}
        if(delta>0)sound(battle,before.id,StoneMaterial::Water,clock);
        if(!lost){if(found->corrosionTier>before.corrosionTier)sound(battle,before.id,StoneMaterial::Glass,clock);if(found->iceContact>before.iceContact)sound(battle,before.id,StoneMaterial::Ice,clock);if(found->rockGrowth>before.rockGrowth)sound(battle,before.id,StoneMaterial::Rock,clock);if(!before.shock&&found->shock)sound(battle,before.id,StoneMaterial::Electric,clock);}
        if(!lost&&!before.shock&&found->shock)add({{"kind","spark"},{"id",before.id},{"x",position.x},{"y",position.y},{"r",radius},{"at",clock}});
    }
    const auto start=materialAction_==battle.materialBattle.action?std::min(contactCount_,battle.materialContacts.size()):0;
    for(std::size_t i=start;i<battle.materialContacts.size();i++){const auto& contact=battle.materialContacts[i];if(contact[0]%8==static_cast<std::size_t>(StoneMaterial::Fire))sound(battle,contact[2],StoneMaterial::Fire,clock);}
    if(!endAbility_&&battle.endAbilityApplied)for(const auto& stone:battle.stones)if(stone.id==battle.launchedStoneId&&(stone.material==StoneMaterial::Fire||stone.material==StoneMaterial::Ice||stone.material==StoneMaterial::Electric)&&materials::level(battle,stone)>=2)sound(battle,stone.id,stone.material,clock);
}
Json BattleEffects::snapshot(const BattleState& battle,std::uint64_t generation,double clock){
    if(generation!=generation_){begin(generation);clock_=clock;}
    for(const auto& event:battle.events){
        if(event.sequence<=lastCore_)continue;lastCore_=event.sequence;if(event.stage!=battle.stage)continue;
        const char* kind=event.kind==BattleEventKind::Contact?"contact":event.kind==BattleEventKind::Removed?(event.removalReason==RemovalReason::FieldOut?"out":"break"):event.kind==BattleEventKind::BossLaunch?"hand":event.kind==BattleEventKind::BossBurst?"boss-burst":nullptr;
        if(!kind)continue;const double life=event.kind==BattleEventKind::BossBurst?1.2:event.kind==BattleEventKind::Removed?.8:.6,lag=double(battle.eventTick-event.tick)*motionStepSeconds;
        if(lag>=life)continue;
        const double at=std::max(0.0,clock-lag);double damage=0;
        if(event.kind==BattleEventKind::Contact)for(const auto& previous:events_)if(previous.payload.value("kind","")=="number"&&previous.payload.value("damage",false)&&std::abs(previous.payload.value("at",0.)-at)<1e-6&&(previous.payload.at("id")==event.stoneId||previous.payload.at("id")==event.otherStoneId))damage+=previous.payload.value("value",0.);
        add({{"kind",kind},{"id",event.stoneId},{"otherId",event.otherStoneId},{"value",damage},{"x",event.position.x},{"y",event.position.y},{"r",event.radius},{"side",event.team==Team::Player?"P":"E"},{"mat",materialNames[static_cast<unsigned>(event.material)]},{"at",at},{"vx",event.velocity.x},{"vy",event.velocity.y},{"coreSequence",event.sequence},{"coreTick",event.tick}},life,lag);
    }
    Json effects=Json::array(),ages=Json::object(),presentation={{"active",false}};
    for(const auto& event:events_){const double age=std::max(0.0,clock_-event.born);if(age>=event.life)continue;effects.push_back(event.payload);ages[std::to_string(event.payload.at("nativeSequence").get<std::uint64_t>())]=age;
        if(event.payload.at("kind")=="boss-burst")presentation={{"active",true},{"id",event.payload.at("nativeSequence")},{"x",event.payload.at("x")},{"y",event.payload.at("y")},{"elapsed",age},{"duration",event.life},{"scale",1}};
    }
    for(const auto& trail:battle.materialBattle.trails){const auto owner=std::find_if(battle.stones.begin(),battle.stones.end(),[&](const StoneState& s){return s.id==trail.owner;});if(owner==battle.stones.end())continue;effects.push_back({{"kind","trail"},{"owner",trail.owner},{"mat",materialNames[static_cast<unsigned>(owner->material)]},{"x",trail.from.x},{"y",trail.from.y},{"x2",trail.to.x},{"y2",trail.to.y},{"at",clock}});}
    for(const auto& stone:battle.stones)if(stone.iceZone){const auto level=stone.team==Team::Player?battle.playerGrowth.materialLevels[5]:battle.enemyMaterialLevels[5];effects.push_back({{"kind","ice-zone"},{"owner",stone.id},{"x",stone.position.x},{"y",stone.position.y},{"value",level>=3?100:60},{"at",clock}});}
    return {{"effects",effects},{"effectAges",ages},{"presentation",presentation},{"eventSequence",lastCore_},{"visualClock",std::max(clock,std::min(clock_,settleUntil_))}};
}
}
