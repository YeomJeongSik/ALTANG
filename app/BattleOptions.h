#pragma once
#include "game/Alkkagi.h"
#include "game/BattleProgression.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace altang {
// Host-only option adapter until A exposes placement and order commands.
struct BattleOptions {
    bool randomPlacement{},customPriority{},ordering{};
    std::size_t stage{},round{};
    static bool terminal(const BattleState& battle){return battle.phase==BattlePhase::Won||battle.phase==BattlePhase::Lost;}
    void observe(BattleState& battle){
        if(customPriority&&!terminal(battle)&&(stage!=battle.stage||round!=battle.round)){
            stage=battle.stage;round=battle.round;ordering=true;
        }
        if(ordering)applyBattleCommand(battle,BattleCommand::Pause);
    }
    static void rebuild(BattleState& battle,bool commit){
        const auto checkpoint=battle.roundStartStones;const auto events=battle.events;
        // Re-enter through A's pre-action checkpoint so editing never consumes another actor's buffs.
        auto ordered=checkpoint;
        for(auto& stone:ordered){const auto found=std::find_if(battle.stones.begin(),battle.stones.end(),[&](const auto& current){return current.id==stone.id;});if(found!=battle.stones.end())stone.priority=found->priority;}
        battle.stones=std::move(ordered);
        std::stable_sort(battle.stones.begin(),battle.stones.end(),[](const auto& a,const auto& b){
            if(a.team!=b.team)return a.team==Team::Player;
            return a.priority!=b.priority?a.priority>b.priority:a.id<b.id;
        });
        battle.roundStartStones=battle.stones;
        if(!restartBattleRound(battle))throw std::runtime_error("ORDER_RESTART");
        battle.events=events;
        if(!commit)battle.roundStartStones=checkpoint;
    }
    bool swap(BattleState& battle,std::size_t from,std::size_t to){
        if(!customPriority||!ordering||terminal(battle)||from==to)return false;
        auto next=battle;
        auto find=[&](std::size_t id){return std::find_if(next.stones.begin(),next.stones.end(),[&](const auto& s){return s.id==id&&s.team==Team::Player&&s.hp>0;});};
        auto a=find(from),b=find(to);if(a==next.stones.end()||b==next.stones.end())return false;
        std::vector<StoneState*> players;for(auto& stone:next.stones)if(stone.team==Team::Player&&stone.hp>0)players.push_back(&stone);
        std::sort(players.begin(),players.end(),[](const auto* x,const auto* y){return x->priority!=y->priority?x->priority>y->priority:x->id<y->id;});
        for(std::size_t i=0;i<players.size();++i)players[i]->priority=10-static_cast<int>(i);
        std::swap(a->priority,b->priority);rebuild(next,false);applyBattleCommand(next,BattleCommand::Pause);
        battle=std::move(next);return true;
    }
    bool confirm(BattleState& battle){
        if(!customPriority||!ordering||terminal(battle))return false;
        auto next=battle;rebuild(next,true);battle=std::move(next);ordering=false;return true;
    }
    void restart(BattleState& battle){ordering=customPriority;stage=battle.stage;round=battle.round;observe(battle);}
    void place(BattleState& battle,const std::vector<PlacementEdit>& pinned={},bool keepEnemies=false)const{
        if(!randomPlacement)return;
        std::vector<std::size_t> fixed;
        for(const auto& edit:pinned){int number=0;for(const auto& stone:battle.stones)if(stone.team==edit.team&&++number==edit.number){fixed.push_back(stone.id);break;}}
        if(keepEnemies)for(const auto& stone:battle.stones)if(stone.team==Team::Enemy)fixed.push_back(stone.id);
        auto isFixed=[&](std::size_t id){return std::find(fixed.begin(),fixed.end(),id)!=fixed.end();};
        std::vector<const StoneState*> placed;for(const auto& stone:battle.stones)if(isFixed(stone.id))placed.push_back(&stone);
        std::uint32_t seed=battle.settings.seed^static_cast<std::uint32_t>(battle.stage*0x9e3779b9ull);if(!seed)seed=defaultBattleSeed;
        for(auto team:{Team::Player,Team::Enemy}){
            std::vector<Position> spots;for(double y:team==Team::Player?std::array{370.,440.,510.}:std::array{90.,160.,230.})for(double x:{180.,330.,480.,630.,780.})spots.push_back({x,y});
            for(std::size_t i=spots.size()-1;i>0;--i)std::swap(spots[i],spots[static_cast<std::size_t>(progression::nextRandom(seed)*(i+1))]);
            for(auto& stone:battle.stones)if(stone.team==team&&!isFixed(stone.id)){
                auto spot=std::find_if(spots.begin(),spots.end(),[&](auto p){
                    if(p.x-stone.radius<board::left||p.x+stone.radius>board::right||p.y-stone.radius<board::top||p.y+stone.radius>board::bottom)return false;
                    return std::all_of(placed.begin(),placed.end(),[&](const auto* other){return std::hypot(p.x-other->position.x,p.y-other->position.y)>=stone.radius+other->radius;});
                });
                if(spot==spots.end())throw std::runtime_error("RANDOM_PLACEMENT_NO_SPACE");
                stone.position=*spot;spots.erase(spot);placed.push_back(&stone);
            }
        }
        battle.roundStartStones=battle.stones;
        if(!restartBattleRound(battle))throw std::runtime_error("RANDOM_PLACEMENT_RESTART");
    }
};
}
