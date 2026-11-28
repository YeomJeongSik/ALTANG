#pragma once

#include <cstddef>
#include <cstdint>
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
enum class BattlePhase { AwaitingAction, Moving, MotionSettled, Won, Lost };
enum class BattleCommand { Aim, Fire, CancelAim, Pause, Resume };

struct PowerGauge {
    double marker;
    double center;
    double halfWidth;
    double power;
};

inline constexpr std::uint32_t defaultBattleSeed = 20261007;
inline constexpr double motionStepSeconds = 1.0 / 120.0;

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
    Position velocity{};
    double stillSeconds = 0.0;
};

struct ActionSlot {
    std::size_t stoneId;
    Team team;
};

struct BattleState {
    Team currentTurn;
    BattlePhase phase;
    std::vector<StoneState> stones;
    std::uint32_t rngState = defaultBattleSeed;
    std::size_t launchedStoneId = 0;
    std::vector<std::size_t> damagedStoneIds{};
    Team firstTeam = Team::Player;
    std::size_t round = 0;
    std::vector<ActionSlot> actionQueue{};
    std::size_t actionIndex = 0;
    StoneState attackerBeforeLaunch{};
    std::vector<StoneState> roundStartStones{};
    std::uint32_t roundStartRngState = defaultBattleSeed;
    bool paused = false;
    bool aiming = false;
    double aimAngleDegrees = 270.0;
    std::size_t actionTicks = 0;
    std::size_t enemyTargetId = 0;
    double enemyPower = 0.0;
};

bool isOutsideBattlefield(Position center);

bool startFirstBattle(Team firstTeam, const std::vector<StoneSetup>& placement, BattleState& result, std::uint32_t seed = defaultBattleSeed);
bool launchStone(BattleState& battle, std::size_t stoneId, double angleDegrees, double power, bool perfect = false);
void stepBattleMotion(BattleState& battle);
bool finishBattleAction(BattleState& battle);
bool restartBattleRound(BattleState& battle);
PowerGauge getBattlePowerGauge(const BattleState& battle);
bool applyBattleCommand(BattleState& battle, BattleCommand command, std::size_t stoneId = 0, double angleDegrees = 0.0);
void stepBattleTick(BattleState& battle);

}
