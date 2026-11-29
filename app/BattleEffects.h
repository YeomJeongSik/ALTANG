#pragma once
#include "game/Alkkagi.h"
#include "Json.h"
#include <array>
#include <vector>
#include <set>
namespace altang {
class BattleEffects {
public:
    void begin(std::uint64_t generation);
    void restore(std::uint64_t generation,const BattleState& battle,double clock);
    void advance(double seconds);
    void before(const BattleState& battle);
    void after(const BattleState& battle,double clock);
    Json snapshot(const BattleState& battle,std::uint64_t generation,double clock);
    void sound(const BattleState& battle,std::size_t id,StoneMaterial material,double clock);
private:
    struct Event {Json payload;double born{},life{.6};};
    std::array<StoneState,20> previous_{};std::size_t previousCount_{},contactCount_{},materialAction_{};bool endAbility_{};
    std::array<std::size_t,3> soundScope_{};std::set<std::pair<std::size_t,StoneMaterial>> sounds_;
    std::vector<Event> events_;
    double clock_{},settleUntil_{};std::uint64_t generation_{},lastCore_{},sequence_{};
    void add(Json payload,double life=.6,double lag=0);
};
}
