#include "BattleEffects.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>
namespace altang {
namespace {constexpr const char* materials[]{"none","fire","water","glass","rock","ice","electric"};}
void BattleEffects::begin(std::uint64_t generation){generation_=generation;clock_=settleUntil_=0;lastCore_=sequence_=0;previousCount_=0;events_.clear();}
void BattleEffects::advance(double seconds){if(!std::isfinite(seconds)||seconds<0)throw std::runtime_error("EFFECT_TIME");clock_+=seconds;std::erase_if(events_,[&](const Event& event){return clock_-event.born>=event.life;});}
void BattleEffects::add(Json payload,double life,double lag){
    if(events_.size()>=4096)events_.erase(events_.begin());
    settleUntil_=std::max(settleUntil_,clock_-lag+life+.25);
    payload["nativeSequence"]=++sequence_;events_.push_back({std::move(payload),clock_-lag,life});
}
void BattleEffects::before(const BattleState& battle){
    previousCount_=std::min(battle.stones.size(),previous_.size());for(std::size_t i=0;i<previousCount_;++i){const auto& s=battle.stones[i];previous_[i]={s.id,std::max(0.0,s.hp),bool(s.shock)};}
}
void BattleEffects::after(const BattleState& battle,double clock){
    for(std::size_t i=0;i<previousCount_;++i){const auto& before=previous_[i];const auto found=std::find_if(battle.stones.begin(),battle.stones.end(),[&](const StoneState& stone){return stone.id==before.id;});
        const auto removed=std::find_if(battle.events.rbegin(),battle.events.rend(),[&](const BattleEvent& e){return e.stoneId==before.id&&e.kind==BattleEventKind::Removed&&e.tick==battle.eventTick;});
        if(found==battle.stones.end()&&removed==battle.events.rend())continue;
        const bool lost=found==battle.stones.end();const auto position=lost?removed->position:found->position;const double radius=lost?removed->radius:found->radius;
        const auto team=lost?removed->team:found->team;const auto material=lost?removed->material:found->material;
        const double after=lost&&removed->removalReason==RemovalReason::FieldOut?before.hp:lost?0:std::max(0.0,found->hp),delta=after-before.hp;
        if(std::abs(delta)>1e-8){std::ostringstream label;label<<(delta>0?"+":"−")<<std::fixed<<std::setprecision(1)<<std::abs(delta);add({{"kind","number"},{"id",before.id},{"x",position.x},{"y",position.y},{"r",radius},{"side",team==Team::Player?"P":"E"},{"mat",materials[static_cast<unsigned>(material)]},{"at",clock},{"text",label.str()}});}
        if(!lost&&!before.shock&&found->shock)add({{"kind","spark"},{"id",before.id},{"x",position.x},{"y",position.y},{"r",radius},{"at",clock}});
    }
}
Json BattleEffects::snapshot(const BattleState& battle,std::uint64_t generation,double clock){
    if(generation!=generation_){begin(generation);clock_=clock;}
    for(const auto& event:battle.events){
        if(event.sequence<=lastCore_)continue;lastCore_=event.sequence;if(event.stage!=battle.stage)continue;
        const char* kind=event.kind==BattleEventKind::Contact?"contact":event.kind==BattleEventKind::Removed?(event.removalReason==RemovalReason::FieldOut?"out":"break"):event.kind==BattleEventKind::BossLaunch?"hand":event.kind==BattleEventKind::BossBurst?"boss-burst":nullptr;
        if(!kind)continue;const double life=event.kind==BattleEventKind::BossBurst?1.2:event.kind==BattleEventKind::Removed?.8:.6,lag=double(battle.eventTick-event.tick)*motionStepSeconds;
        if(lag>=life)continue;
        add({{"kind",kind},{"id",event.stoneId},{"otherId",event.otherStoneId},{"x",event.position.x},{"y",event.position.y},{"r",event.radius},{"side",event.team==Team::Player?"P":"E"},{"mat",materials[static_cast<unsigned>(event.material)]},{"at",std::max(0.0,clock-lag)},{"vx",event.velocity.x},{"vy",event.velocity.y},{"coreSequence",event.sequence},{"coreTick",event.tick}},life,lag);
    }
    Json effects=Json::array(),ages=Json::object(),presentation={{"active",false}};
    for(const auto& event:events_){const double age=std::max(0.0,clock_-event.born);if(age>=event.life)continue;effects.push_back(event.payload);ages[std::to_string(event.payload.at("nativeSequence").get<std::uint64_t>())]=age;
        if(event.payload.at("kind")=="boss-burst")presentation={{"active",true},{"id",event.payload.at("nativeSequence")},{"x",event.payload.at("x")},{"y",event.payload.at("y")},{"elapsed",age},{"duration",event.life},{"scale",1}};
    }
    for(const auto& trail:battle.materialBattle.trails){const auto owner=std::find_if(battle.stones.begin(),battle.stones.end(),[&](const StoneState& s){return s.id==trail.owner;});if(owner==battle.stones.end())continue;effects.push_back({{"kind","trail"},{"owner",trail.owner},{"mat",materials[static_cast<unsigned>(owner->material)]},{"x",trail.from.x},{"y",trail.from.y},{"x2",trail.to.x},{"y2",trail.to.y},{"at",clock}});}
    for(const auto& stone:battle.stones)if(stone.iceZone){const auto level=stone.team==Team::Player?battle.playerGrowth.materialLevels[5]:battle.enemyMaterialLevels[5];effects.push_back({{"kind","ice-zone"},{"owner",stone.id},{"x",stone.position.x},{"y",stone.position.y},{"value",level>=3?100:60},{"at",clock}});}
    return {{"effects",effects},{"effectAges",ages},{"presentation",presentation},{"eventSequence",lastCore_},{"visualClock",std::max(clock,std::min(clock_,settleUntil_))}};
}
}
