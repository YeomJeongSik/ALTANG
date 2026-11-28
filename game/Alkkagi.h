#pragma once

#include <cstddef>
#include <vector>

namespace altang {

namespace board {
inline constexpr double width = 960.0;
inline constexpr double height = 600.0;
inline constexpr double left = 48.0;
inline constexpr double top = 48.0;
inline constexpr double right = width - left;
inline constexpr double bottom = height - top;
inline constexpr double normalStoneRadius = 20.0;
}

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
    double radius = board::normalStoneRadius;
};

struct BattleState {
    Team currentTurn;
    BattlePhase phase;
    std::vector<StoneState> stones;
};

bool isOutsideBattlefield(Position center);

bool startFirstBattle(
    Team firstTeam, const std::vector<StoneSetup>& placement, BattleState& result);

}
