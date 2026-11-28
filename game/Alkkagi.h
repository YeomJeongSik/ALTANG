#pragma once

#include <cstddef>
#include <vector>

namespace altang {

enum class Team { Player, Enemy };
enum class BattlePhase { AwaitingAction };

struct Position {
    double x;
    double y;
};

struct StoneSetup {
    Team team;
    Position position;
    double hp;
};

struct StoneState {
    std::size_t id;
    Team team;
    Position position;
    double hp;
};

struct BattleState {
    Team currentTurn;
    BattlePhase phase;
    std::vector<StoneState> stones;
};

bool startFirstBattle(
    Team firstTeam, const std::vector<StoneSetup>& placement, BattleState& result);

}
