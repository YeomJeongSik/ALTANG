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
};
class BattlePresentation {
public:
    Json update(const BattleState& battle,const BattleHud& hud,std::uint64_t generation);
private:
    std::uint64_t generation_{},revision_{};
    std::map<std::size_t,double> maximumHP_;
    Json previous_;
};
}
