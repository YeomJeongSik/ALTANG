#include "app/Campaign.h"
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>
#include <windows.h>

namespace altang {
namespace {
constexpr std::size_t saveLimit = 16 * 1024 * 1024;
constexpr double maxSafeInteger = 9007199254740991.;
constexpr std::array<std::string_view, 3> difficulties{"easy", "medium", "hard"};
constexpr std::array<std::string_view, 7> materials{"none", "fire", "water", "glass", "rock", "ice", "electric"};
constexpr std::array<std::string_view, 4> grades{"hp", "resistance", "push", "accuracy"};
constexpr std::array<std::string_view, 3> items{"heal", "push", "resist"};

void check(bool valid) {
    if (!valid) throw std::runtime_error("CAMPAIGN_DATA_INVALID");
}

double number(const Json& value, double minimum, double maximum) {
    check(value.is_number());
    const auto result = value.get<double>();
    check(std::isfinite(result) && result >= minimum && result <= maximum);
    return result;
}

int integer(const Json& value, int minimum, int maximum) {
    check(value.is_number_integer());
    return static_cast<int>(number(value, minimum, maximum));
}

std::size_t identifier(const Json& value, std::size_t minimum) {
    check(value.is_number_integer());
    return static_cast<std::size_t>(number(value, static_cast<double>(minimum), maxSafeInteger));
}

std::uint32_t seed(const Json& value) {
    check(value.is_number_integer());
    return static_cast<std::uint32_t>(number(value, 1, std::numeric_limits<std::uint32_t>::max()));
}

template <std::size_t N>
std::size_t indexOf(const std::array<std::string_view, N>& keys, const Json& value) {
    const auto key = value.get<std::string>();
    const auto found = std::find(keys.begin(), keys.end(), key);
    check(found != keys.end());
    return static_cast<std::size_t>(found - keys.begin());
}

template <std::size_t N>
Json encodeMap(const std::array<std::string_view, N>& keys, const std::array<int, N>& values, std::size_t skip = 0) {
    Json output = Json::object();
    for (std::size_t i = skip; i < N; ++i) output[keys[i]] = values[i];
    return output;
}

template <std::size_t N>
void readMap(const Json& object, const std::array<std::string_view, N>& keys, std::array<int, N>& values, int maximum, std::size_t skip = 0) {
    check(object.is_object() && object.size() == N - skip);
    for (std::size_t i = skip; i < N; ++i) values[i] = integer(object.at(keys[i]), 0, maximum);
}

void checkHistory(const Json& history, std::size_t cleared) {
    check(history.is_array() && history.size() <= cleared);
    std::size_t previous = 0;
    for (const auto& row : history) {
        const auto stage = identifier(row.at("stage"), 1);
        const auto key = row.at("key").get<std::string>();
        check(stage > previous && stage <= cleared && !key.empty());
        const bool targets = key.starts_with("clone|") || key.starts_with("material|");
        check(row.contains("targetStoneId") == targets);
        if (targets) identifier(row.at("targetStoneId"), 1);
        previous = stage;
    }
}
}

std::filesystem::path campaignSavePath() {
    wchar_t local[32768];
    const auto length = GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768);
    if (!length || length >= 32768) throw std::runtime_error("CAMPAIGN_SAVE_PATH");
    return std::filesystem::path(local) / L"ALTANG" / L"Save" / L"campaign-save.json";
}

std::string_view campaignDifficultyName(Difficulty difficulty) {
    return difficulties.at(static_cast<std::size_t>(difficulty));
}

std::optional<BattleStageSetup> loadCampaignLevel(const std::filesystem::path& resources, std::size_t stage, Difficulty difficulty) {
    check(stage > 0);
    if (stage > 10) return std::nullopt;

    const auto name = std::string("stage_") + (stage < 10 ? "0" : "") + std::to_string(stage) + ".json";
    const auto root = parseJson(readFile(resources / "levels" / name, saveLimit), saveLimit);
    check(root.at("format") == "altang-campaign-stage" && integer(root.at("schemaVersion"), 1, 1) == 1 &&
          identifier(root.at("stage"), 1) == stage);
    const auto& base = root.at("base");
    const auto& variant = root.at("variants").at(campaignDifficultyName(difficulty));
    check(base.is_object() && variant.is_object());
    const auto& first = variant.contains("firstTurn") ? variant.at("firstTurn") : base.at("firstTurn");
    check(first == "player" || first == "enemy");
    BattleStageSetup setup;
    setup.firstTeam = first == "player" ? Team::Player : Team::Enemy;
    Json stats = base.at("enemyDefaults");
    if (variant.contains("enemyDefaults")) {
        check(variant.at("enemyDefaults").is_object());
        stats.update(variant.at("enemyDefaults"));
    }
    const auto hp = number(stats.at("baseHP"), 1, 1000);
    const auto resistance = number(stats.at("baseResistance"), 0, 100);
    const auto push = number(stats.at("basePush"), 0, 40);
    const auto& levels = variant.contains("enemyMaterialLevels") ? variant.at("enemyMaterialLevels") : base.at("enemyMaterialLevels");
    check(levels.is_object());
    for (const auto& [key, value] : levels.items()) {
        const auto material = indexOf(materials, Json(key));
        check(material != 0);
        setup.enemyMaterialLevels[material] = integer(value, 0, 3);
    }
    const auto& rows = variant.contains("enemies") ? variant.at("enemies") : base.at("enemies");
    constexpr std::array<std::size_t, 10> counts{3,3,4,4,5,5,6,6,7,1};
    check(rows.is_array() && rows.size() == counts[stage - 1]);
    std::set<std::string> ids;
    std::set<int> priorities;
    std::set<std::string> usedMaterials;
    for (const auto& row : rows) {
        const auto id = row.at("id").get<std::string>();
        const auto material = indexOf(materials, row.at("material"));
        const bool boss = row.value("boss", false);
        check(!id.empty() && ids.insert(id).second && boss == (stage == 10) && (!boss || material == 0));
        const auto priority = boss ? integer(row.at("priority"), 11, 11) : integer(row.at("priority"), 1, 10);
        check(priorities.insert(priority).second);
        const auto radius = boss ? number(row.at("radius"), 38, 38) : board::normalStoneRadius;
        if (!boss) check(!row.contains("radius"));
        if (material) usedMaterials.insert(std::string(materials[material]));
        StoneState stone{0, Team::Enemy,
            {number(row.at("x"), board::left + radius, board::right - radius),
             number(row.at("y"), board::top + radius, board::bottom - radius)}, hp, radius};
        stone.priority = priority;
        stone.material = static_cast<StoneMaterial>(material);
        stone.boss = boss;
        stone.baseResistance = resistance;
        stone.basePush = push;
        setup.enemies.push_back(stone);
    }
    check(levels.size() == usedMaterials.size());
    for (const auto& material : usedMaterials) check(levels.contains(material));
    return setup;
}

static CampaignSave decodeCampaignSave(const Json& root) {
    check(root.at("format") == "altang-campaign-save" && integer(root.at("schemaVersion"), 1, 1) == 1);
    CampaignSave saved{};
    const auto options = root.value("options", Json::object());
    check(options.is_object());
    saved.randomPlacement = options.value("randomPlacement", false);
    saved.customPriority = options.value("customPriority", false);
    auto& battle = saved.battle;
    battle.settings.difficulty = static_cast<Difficulty>(indexOf(difficulties, root.at("difficulty")));
    const auto& progress = root.at("progress");
    const auto cleared = identifier(progress.at("lastClearedStage"), 0);
    battle.stage = cleared;
    const auto& stages = progress.at("stages");
    check(stages.is_array() && stages.size() == cleared + 1);
    for (std::size_t i = 0; i < stages.size(); ++i) {
        check(identifier(stages[i].at("stage"), 1) == i + 1 && stages[i].at("cleared").get<bool>() == (i < cleared));
    }
    battle.settings.seed = seed(root.at("random").at("seed"));
    battle.rngState = seed(root.at("random").at("state"));
    const auto& player = root.at("player");
    const auto& growth = player.at("growth");
    auto& team = battle.playerGrowth;
    team.hpBonus = number(growth.at("hpBonus"), 0, maxSafeInteger);
    team.resistance = number(growth.at("resistance"), 0, maxSafeInteger);
    team.push = number(growth.at("push"), 0, maxSafeInteger);
    team.angleError = number(growth.at("angleError"), .5, 6);
    team.powerError = number(growth.at("powerError"), .01, .08);
    readMap(growth.at("grades"), grades, team.grades, 4);
    readMap(growth.at("materialLevels"), materials, team.materialLevels, 3, 1);
    readMap(player.at("items"), items, team.activeCharges, 3);

    const auto& stones = player.at("stones");
    check(stones.is_array() && !stones.empty() && stones.size() <= 10);
    std::set<std::size_t> ids;
    for (const auto& row : stones) {
        const auto id = identifier(row.at("id"), 1);
        check(ids.insert(id).second);
        const auto baseHP = number(row.at("baseHP"), std::numeric_limits<double>::min(), maxSafeInteger);
        const auto& p = row.at("position");
        StoneState stone{id, Team::Player, {number(p.at("x"), 0, board::width), number(p.at("y"), 0, board::height)},
            number(row.at("hp"), std::numeric_limits<double>::min(), baseHP + team.hpBonus)};
        stone.baseHP = baseHP;
        stone.priority = integer(row.at("priority"), std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
        stone.baseResistance = number(row.at("baseResistance"), 0, maxSafeInteger);
        stone.basePush = number(row.at("basePush"), 0, maxSafeInteger);
        stone.material = static_cast<StoneMaterial>(indexOf(materials, row.at("material")));
        battle.stones.push_back(stone);
    }
    saved.history = player.at("rewardHistory");
    checkHistory(saved.history, cleared);
    battle.phase = BattlePhase::Won;
    battle.rewardSelected = true;
    return saved;
}

CampaignSave readCampaignSave(const std::filesystem::path& path) {
    return decodeCampaignSave(parseJson(readFile(path, saveLimit), saveLimit));
}

BattleState openCampaignStage(CampaignSave saved, const std::filesystem::path& resources) {
    auto& battle = saved.battle;
    const auto level = loadCampaignLevel(resources, battle.stage + 1, battle.settings.difficulty);
    if (!battle.stage) {
        BattleState first{};
        check(startCampaignBattle(battle.settings, *level, first));
        return first;
    }
    check(advanceBattleStage(battle, battle.stage, level ? &*level : nullptr));
    return std::move(battle);
}

void writeCampaignSave(const std::filesystem::path& path, const BattleState& battle, const Json& history,
                       bool randomPlacement, bool customPriority) {
    check(battle.stage > 0 && battle.phase == BattlePhase::Won && battle.rewardSelected);
    checkHistory(history, battle.stage);
    Json stones = Json::array();
    for (const auto& stone : battle.stones) {
        if (stone.team != Team::Player || stone.hp <= 0) continue;
        stones.push_back({{"id", stone.id}, {"material", materials.at(static_cast<std::size_t>(stone.material))},
            {"baseHP", stone.baseHP}, {"hp", stone.hp}, {"baseResistance", stone.baseResistance},
            {"basePush", stone.basePush}, {"priority", stone.priority}, {"position", {{"x", stone.position.x}, {"y", stone.position.y}}}});
    }
    check(!stones.empty());
    Json stages = Json::array();
    for (std::size_t stage = 1; stage <= battle.stage + 1; ++stage) {
        stages.push_back({{"stage", stage}, {"cleared", stage <= battle.stage}});
    }
    const auto& team = battle.playerGrowth;
    Json growth = {{"hpBonus", team.hpBonus}, {"resistance", team.resistance}, {"push", team.push},
        {"angleError", team.angleError}, {"powerError", team.powerError}, {"grades", encodeMap(grades, team.grades)},
        {"materialLevels", encodeMap(materials, team.materialLevels, 1)}};
    const Json root = {{"format", "altang-campaign-save"}, {"schemaVersion", 1},
        {"difficulty", campaignDifficultyName(battle.settings.difficulty)},
        {"options", {{"randomPlacement", randomPlacement}, {"customPriority", customPriority}}},
        {"progress", {{"lastClearedStage", battle.stage}, {"stages", stages}}},
        {"random", {{"seed", battle.settings.seed}, {"state", battle.rngState}}},
        {"player", {{"stones", stones}, {"growth", growth}, {"rewardHistory", history}, {"items", encodeMap(items, team.activeCharges)}}}};
    (void)decodeCampaignSave(root);
    const auto bytes = root.dump(2) + "\n";
    check(bytes.size() <= saveLimit);
    std::filesystem::create_directories(path.parent_path());
    const auto expected = std::filesystem::exists(path) ? std::optional{hashFile(path)} : std::nullopt;
    atomicSave(path, bytes, expected);
}

}
