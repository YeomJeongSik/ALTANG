#pragma once
#include "game/Alkkagi.h"
#include "Json.h"
#include <array>
#include <vector>
namespace altang {
class BattleEffects {
public:
    void begin(std::uint64_t generation);
    void advance(double seconds);
    void before(const BattleState& battle);
    void after(const BattleState& battle,double clock);
    Json snapshot(const BattleState& battle,std::uint64_t generation,double clock);
private:
    struct Previous {std::size_t id{};double hp{};bool shock{};};
    struct Event {Json payload;double born{},life{.6};};
    std::array<Previous,20> previous_{};std::size_t previousCount_{};
    std::vector<Event> events_;
    double clock_{},settleUntil_{};std::uint64_t generation_{},lastCore_{},sequence_{};
    void add(Json payload,double life=.6,double lag=0);
};
}
