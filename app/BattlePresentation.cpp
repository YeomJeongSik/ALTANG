#include "app/BattlePresentation.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace altang {
Json BattlePresentation::update(const BattleState& battle,const BattleHud& hud,std::uint64_t generation){
    if(generation_&&generation<generation_)throw std::runtime_error("PRESENTATION_STALE_SCOPE");
    if(!generation||generation>9007199254740991ull||battle.stones.size()>20)throw std::runtime_error("PRESENTATION_SCOPE");
    if(!std::isfinite(hud.angle)||hud.angle<0||hud.angle>=360||!std::isfinite(hud.power)||hud.power<0||hud.power>1||!std::isfinite(hud.clock)||hud.clock<0)throw std::runtime_error("PRESENTATION_HUD");
    for(double v:{hud.marker,hud.center,hud.halfWidth})if(!std::isfinite(v)||v<0||v>1)throw std::runtime_error("PRESENTATION_GAUGE");
    std::set<std::size_t> live;
    for(const auto& stone:battle.stones)if(!stone.id||!live.insert(stone.id).second||!std::isfinite(stone.position.x)||!std::isfinite(stone.position.y)||!std::isfinite(stone.hp)||!std::isfinite(stone.radius)||stone.radius<=0)throw std::runtime_error("PRESENTATION_UNIT");
    const bool replacement=generation!=generation_;auto maximum=replacement?std::map<std::size_t,double>{}:maximumHP_;
    Json units=Json::array();std::size_t actor=hud.actor;
    for(const auto& stone:battle.stones){
        const double maxHP=std::max({1.,stone.hp,maximum[stone.id]});maximum[stone.id]=maxHP;
        if(!hud.connected&&!actor&&stone.team==battle.currentTurn)actor=stone.id;
        units.push_back({{"id",stone.id},{"side",stone.team==Team::Player?"P":"E"},{"x",stone.position.x},{"y",stone.position.y},{"r",stone.radius},{"vx",stone.velocity.x},{"vy",stone.velocity.y},{"hp",stone.hp},{"maxHP",maxHP}});
    }
    if(actor&&!live.contains(actor))throw std::runtime_error("PRESENTATION_ACTOR");
    Json queue = Json::array();
    for (const auto& slot : battle.actionQueue) {
        queue.push_back({{"id", slot.stoneId}, {"side", slot.team == Team::Player ? "P" : "E"}});
    }
    Json data={{"generation",generation},{"first",battle.currentTurn==Team::Player?"P":"E"},{"actorId",actor},{"phase",hud.phase},{"paused",hud.paused},{"gameplayConnected",hud.connected},{"angle",hud.angle},{"power",hud.power},{"clock",hud.clock},{"tick",hud.tick},{"round",battle.round},{"queue",std::move(queue)},{"cursor",battle.actionIndex},{"gauge",{{"marker",hud.marker},{"center",hud.center},{"halfWidth",hud.halfWidth},{"power",hud.power}}},{"units",std::move(units)}};
    const bool changed=replacement||data!=previous_;
    if(changed){if(!replacement&&revision_>=9007199254740991ull)throw std::runtime_error("PRESENTATION_REVISION_LIMIT");previous_=data;maximumHP_=std::move(maximum);generation_=generation;revision_=replacement?1:revision_+1;}
    data["revision"]=revision_;data["ok"]=true;return data;
}
}
