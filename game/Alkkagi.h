#pragma once
#include <algorithm>

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <set>
#include <string>
#include <string_view>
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
enum class Difficulty { Easy, Medium, Hard };
enum class BattlePhase { AwaitingAction, Moving, MotionSettled, Won, Lost };
enum class BattleCommand { Aim, Fire, CancelAim, Pause, Resume };
enum class StoneMaterial { None, Fire, Water, Glass, Rock, Ice, Electric };
enum class ActiveItem { Heal, Push, Resist };
enum class RewardKind { Health, Resistance, Push, Accuracy, Imbue, UpgradeMaterial, Clone, Charge };

struct RewardCard {
    RewardKind kind;
    int grade;
    std::string key;
    StoneMaterial material = StoneMaterial::None;
    ActiveItem item = ActiveItem::Heal;
};

struct TeamGrowth {
    double hpBonus = 0.0;
    double resistance = 0.0;
    double push = 0.0;
    double angleError = 6.0;
    double powerError = 0.08;
    std::array<int, 4> grades{};
    std::array<int, 7> materialLevels{};
    std::array<int, 3> activeCharges{};
};

struct PowerGauge {
    double marker;
    double center;
    double halfWidth;
    double power;
};

inline constexpr std::uint32_t defaultBattleSeed = 20261007;
inline constexpr double motionStepSeconds = 1.0 / 120.0;
inline constexpr double fireIgnitionSeconds = 0.45;

struct Position {
    double x;
    double y;

    bool operator==(const Position&) const = default;
};

struct BattleSettings {
    std::uint32_t seed = defaultBattleSeed;
    Difficulty difficulty = Difficulty::Medium;
    int playerCount = 3;
    int enemyCount = 3;
    double hp = 100.0;
    double resistance = 0.0;
    double push = 0.0;
    double maxSpeed = 720.0;
    double damping = 1.4;
    double restitution = 0.85;
    bool noise = true;
    StoneMaterial material = StoneMaterial::None;
    int materialLevel = 0;
};

struct PlacementEdit {
    Team team;
    int number;
    Position center;
};

struct StoneSetup {
    Team team;
    Position position;
    double hp;
};

struct ShockState {
    std::size_t sourceStoneId{};
    std::size_t relayAction{};
    bool transmitted{};
};

struct StoneState {
    std::size_t id;
    Team team;
    Position position;
    double hp;
    double radius = board::normalStoneRadius;
    Position velocity{};
    double stillSeconds = 0.0;
    double baseHP = hp;
    double baseResistance = 0.0;
    double basePush = 0.0;
    int priority = 10;
    StoneMaterial material = StoneMaterial::None;
    bool boss = false;
    std::size_t bornRound = 0;
    std::size_t completedActions = 0;
    double rockGrowth = 0.0;
    double pushBuff = 0.0;
    double resistBuff = 0.0;
    bool activeUsed = false;
    int corrosionTier = 0;
    std::size_t corrosionSourceId = 0;
    double iceContact = 0.0;
    std::size_t iceContactExpires = 0;
    bool iceZone = false;
    std::optional<ShockState> shock{};
};

struct StoneTrail {
    std::size_t owner;
    Position from;
    Position to;
};

struct PendingFireHit {
    std::size_t sourceId, targetId;
    double damage;
    Position sourcePosition;
};

struct PendingWaterHeal {
    std::size_t targetId;
    double amount;
};

struct MaterialBattleState {
    std::vector<PendingFireHit> fireHits;
    std::vector<PendingWaterHeal> waterHeals;
    std::vector<StoneTrail> trails;
    std::set<std::array<std::size_t,2>> magneticLinks;
    std::size_t iceTicks = 0;
    std::size_t action = 0;
};

struct ActionSlot {
    std::size_t stoneId;
    Team team;
};

enum class BattleEventKind { Contact, Removed, BossLaunch, BossSummon, BossBurst, FireIgnition, FirePillar, FireTrailStart, FireTrailEnd, WaterWave, WaterPush, WaterHeal, ElectricRelay, RockResist, RockReflect };
enum class RemovalReason { None, Health, FieldOut };

struct BattleEvent {
    std::uint64_t sequence;
    std::uint64_t tick;
    std::size_t stage;
    std::size_t round;
    std::size_t action;
    BattleEventKind kind;
    std::size_t stoneId;
    std::size_t otherStoneId;
    Position position;
    Position velocity;
    double radius;
    Team team;
    StoneMaterial material;
    bool boss;
    RemovalReason removalReason;
    double amount = 0.0;
    std::optional<Position> otherPosition{};

    bool operator==(const BattleEvent&) const = default;
};

inline constexpr std::size_t battleEventCapacity = 256;

struct BattleDamageStatistics {
    double player{},enemy{},stagePlayer{},stageEnemy{};
    std::size_t outPlayer{},outEnemy{};
    void applied(double hp,double total,const std::array<double,2>& sources){
        if(total<=0||hp<=0)return;
        const double actual=std::min(hp,total),p=actual*(sources[0]/total),q=actual*(sources[1]/total);
        player+=p;enemy+=q;stagePlayer+=p;stageEnemy+=q;
    }
};
struct BattleState {
    Team currentTurn;
    BattlePhase phase;
    std::vector<StoneState> stones;
    std::uint32_t rngState = defaultBattleSeed;
    std::size_t launchedStoneId = 0;
    std::vector<std::size_t> contactedStoneIds{};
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
    std::size_t stage = 1;
    std::size_t nextStoneId = 1;
    TeamGrowth playerGrowth{};
    std::array<int, 7> enemyMaterialLevels{};
    TeamGrowth roundStartGrowth{};
    std::size_t roundStartNextStoneId = 1;
    std::array<int, 7> materialLevelsBeforeLaunch{};
    std::vector<RewardCard> rewardChoices{};
    bool rewardSelected = false;
    std::size_t bossActions = 0;
    std::size_t roundStartBossActions = 0;
    std::array<int, 7> roundStartEnemyLevels{};
    MaterialBattleState materialBattle{};
    MaterialBattleState roundStartMaterialBattle{};
    std::vector<std::array<std::size_t, 3>> materialContacts{};
    bool endAbilityApplied = false;
    std::size_t ignitionTicks = 0;
    BattleSettings settings{};
    std::deque<BattleEvent> events{};
    std::uint64_t eventSequence = 0;
    std::uint64_t eventTick = 0;
    std::uint64_t roundStartEventTick = 0;
    BattleDamageStatistics damage{},roundStartDamage{};

    void recordEvent(BattleEventKind kind, const StoneState& stone, std::size_t otherStoneId = 0,
                     std::optional<Position> position = std::nullopt, RemovalReason reason = RemovalReason::None,
                     std::optional<Position> approach = std::nullopt, double amount = 0.0,
                     std::optional<Position> otherPosition = std::nullopt);
    void recordRemoval(const StoneState& stone, RemovalReason reason);
};

struct BattleStageSetup {
    Team firstTeam = Team::Player;
    std::array<int, 7> enemyMaterialLevels{};
    std::vector<StoneState> enemies;
};

bool isOutsideBattlefield(Position center);
bool startCampaignBattle(const BattleSettings& settings, const BattleStageSetup& stage, BattleState& result);

bool startFirstBattle(Team firstTeam, const std::vector<StoneSetup>& placement, BattleState& result, std::uint32_t seed = defaultBattleSeed);
bool startEditedBattle(Team firstTeam, const BattleSettings& settings,
                       const std::vector<PlacementEdit>& edits, BattleState& result);
bool launchStone(BattleState& battle, std::size_t stoneId, double angleDegrees, double power, bool perfect = false);
void stepBattleMotion(BattleState& battle);
bool finishBattleAction(BattleState& battle);
bool restartBattleRound(BattleState& battle);
PowerGauge getBattlePowerGauge(const BattleState& battle);
double previewBattlePlayerPower(const BattleState& battle,double nominalPower);
bool applyBattleCommand(BattleState& battle, BattleCommand command, std::size_t stoneId = 0, double angleDegrees = 0.0,
                        std::optional<std::size_t> displayedGaugeTick = std::nullopt);
void stepBattleTick(BattleState& battle);
double battleMaxHP(const BattleState& battle, const StoneState& stone);
bool confirmBattleReward(BattleState& battle, std::size_t expectedStage, std::string_view key, std::size_t targetId = 0);
bool advanceBattleStage(BattleState& battle, std::size_t expectedStage, const BattleStageSetup* stage = nullptr);
bool useBattleActive(BattleState& battle, ActiveItem item, std::size_t actorId);

}
