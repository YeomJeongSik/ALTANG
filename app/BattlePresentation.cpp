#include "app/BattlePresentation.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace altang {
namespace {
constexpr const char* materials[]{"none","fire","water","glass","rock","ice","electric"};
constexpr const char* rewardKinds[]{"hp","resistance","push","accuracy","material","level","clone","charge"};
constexpr const char* items[]{"heal","push","resist"};
Json growthView(const TeamGrowth& growth){
    Json levels=Json::object();for(std::size_t i=1;i<std::size(materials);++i)levels[materials[i]]=growth.materialLevels[i];
    return {{"hp",growth.hpBonus},{"resistance",growth.resistance},{"push",growth.push},{"angle",growth.angleError},{"power",growth.powerError},
        {"grades",{{"hp",growth.grades[0]},{"resistance",growth.grades[1]},{"push",growth.grades[2]},{"accuracy",growth.grades[3]}}},
        {"levels",std::move(levels)},{"inventory",{{"heal",growth.activeCharges[0]},{"push",growth.activeCharges[1]},{"resist",growth.activeCharges[2]}}}};
}
Json rewardView(const BattleState& battle,const BattleHud& hud){
    Json choices=Json::array(),views=Json::array();
    for(const auto& card:battle.rewardChoices){
        const auto kind=static_cast<unsigned>(card.kind),material=static_cast<unsigned>(card.material),item=static_cast<unsigned>(card.item);
        if(kind>=std::size(rewardKinds)||material>=std::size(materials)||item>=std::size(items))throw std::runtime_error("PRESENTATION_REWARD");
        choices.push_back({{"key",card.key},{"kind",rewardKinds[kind]},{"grade",card.grade},{"detail",card.kind==RewardKind::Imbue||card.kind==RewardKind::UpgradeMaterial?materials[material]:card.kind==RewardKind::Charge?items[item]:""}});
        Json targets=Json::array();
        for(const auto& stone:battle.stones)if(stone.team==Team::Player&&stone.hp>0&&
            (!stone.boss&&(card.kind==RewardKind::Clone||card.kind==RewardKind::Imbue&&stone.material==StoneMaterial::None)))targets.push_back({{"id",stone.id}});
        views.push_back({{"key",card.key},{"targets",std::move(targets)}});
    }
    TeamGrowth enemy;enemy.materialLevels=battle.enemyMaterialLevels;
    return {{"stage",battle.stage},{"rewardSide","P"},{"choices",std::move(choices)},{"rewardSelected",battle.rewardSelected},
        {"rewardKey",hud.rewardKey.empty()?Json(nullptr):Json(hud.rewardKey)},{"nativeView",{{"rewards",std::move(views)}}},
        {"teams",{{"P",growthView(battle.playerGrowth)},{"E",growthView(enemy)}}}};
}
}

Json BattlePresentation::update(const BattleState& battle,const BattleHud& hud,std::uint64_t generation){
    if(generation_&&generation<generation_)throw std::runtime_error("PRESENTATION_STALE_SCOPE");
    if(!generation||generation>9007199254740991ull||battle.stones.size()>20)throw std::runtime_error("PRESENTATION_SCOPE");
    if(!std::isfinite(hud.angle)||hud.angle<0||hud.angle>=360||!std::isfinite(hud.power)||hud.power<0||hud.power>1||!std::isfinite(hud.clock)||hud.clock<0)throw std::runtime_error("PRESENTATION_HUD");
    for(double v:{hud.marker,hud.center,hud.halfWidth})if(!std::isfinite(v)||v<0||v>1)throw std::runtime_error("PRESENTATION_GAUGE");
    std::set<std::size_t> live;
    for(const auto& stone:battle.stones)if(!stone.id||!live.insert(stone.id).second||!std::isfinite(stone.position.x)||!std::isfinite(stone.position.y)||!std::isfinite(stone.hp)||!std::isfinite(stone.radius)||stone.radius<=0)throw std::runtime_error("PRESENTATION_UNIT");
    const bool replacement=generation!=generation_;
    auto numbers=replacement?std::map<std::size_t,std::size_t>{}:numbers_;
    auto counts=replacement?std::array<std::size_t,2>{}:counts_;
    Json units=Json::array();std::size_t actor=hud.actor;
    for(const auto& stone:battle.stones){
        if(!numbers.contains(stone.id))numbers[stone.id]=++counts[stone.team==Team::Player?0:1];
        const double maxHP=battleMaxHP(battle,stone);
        const auto material=static_cast<unsigned>(stone.material);
        if(!std::isfinite(maxHP)||maxHP<=0||material>=std::size(materials))throw std::runtime_error("PRESENTATION_GROWTH");
        if(!hud.connected&&!actor&&stone.team==battle.currentTurn)actor=stone.id;
        units.push_back({{"id",stone.id},{"number",numbers.at(stone.id)},{"side",stone.team==Team::Player?"P":"E"},{"x",stone.position.x},{"y",stone.position.y},{"r",stone.radius},{"vx",stone.velocity.x},{"vy",stone.velocity.y},{"hp",stone.hp},{"maxHP",maxHP},{"baseHP",stone.baseHP},{"baseR",stone.baseResistance},{"baseK",stone.basePush},{"priority",stone.priority},{"mat",materials[material]},{"boss",stone.boss},{"bornRound",stone.bornRound},{"activeUsed",stone.activeUsed},{"buffs",{{"push",stone.pushBuff},{"resist",stone.resistBuff}}},{"growth",stone.rockGrowth},{"shock",stone.shock?Json{{"untilAction",stone.shock->expiresAfterAction}}:Json(nullptr)},{"corrosion",stone.corrosionTier?Json{{"tier",stone.corrosionTier},{"expires",stone.corrosionExpires}}:Json(nullptr)}});
    }
    if(actor&&!live.contains(actor))throw std::runtime_error("PRESENTATION_ACTOR");
    Json queue = Json::array();
    for (const auto& slot : battle.actionQueue) {
        queue.push_back({{"id", slot.stoneId}, {"side", slot.team == Team::Player ? "P" : "E"}});
    }
    Json data={{"generation",generation},{"first",battle.currentTurn==Team::Player?"P":"E"},{"actorId",actor},{"phase",hud.phase},{"paused",hud.paused},{"gameplayConnected",hud.connected},{"angle",hud.angle},{"power",hud.power},{"clock",hud.clock},{"tick",hud.tick},{"round",battle.round},{"queue",std::move(queue)},{"cursor",battle.actionIndex},{"gauge",{{"marker",hud.marker},{"center",hud.center},{"halfWidth",hud.halfWidth},{"power",hud.power}}},{"units",std::move(units)}};
    data["progression"]=rewardView(battle,hud);
    data.update(hud.visual);
    const bool changed=replacement||data!=previous_;
    if(changed){if(!replacement&&revision_>=9007199254740991ull)throw std::runtime_error("PRESENTATION_REVISION_LIMIT");previous_=data;numbers_=std::move(numbers);counts_=counts;generation_=generation;revision_=replacement?1:revision_+1;}
    data["revision"]=revision_;data["ok"]=true;return data;
}
}
