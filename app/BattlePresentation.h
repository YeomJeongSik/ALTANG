#pragma once
#include "game/Alkkagi.h"
#include "Json.h"
#include <map>

namespace altang {
struct BattleHud {
    std::size_t actor{};
    std::string phase{"prepare"};
    bool paused{true},connected{};
    double angle{270},power{.5},clock{},marker{.5},center{.5},halfWidth{.07};
    std::uint64_t tick{};
    std::size_t gaugeTick{};
    std::string rewardKey;
    Json visual=Json::object();
};
class BattlePresentation {
public:
    Json update(const BattleState& battle,const BattleHud& hud,std::uint64_t generation);
    void restoreScope(std::uint64_t generation){generation_=generation;revision_=0;previous_=nullptr;}
private:
    std::uint64_t generation_{},revision_{};
    Json previous_;
    std::map<std::size_t,std::size_t> numbers_;
    std::array<std::size_t,2> counts_{};
};
}
