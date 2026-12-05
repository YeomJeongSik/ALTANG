#include "app/Campaign.h"
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <windows.h>

using altang::BattlePhase;
using altang::BattleState;
using altang::CampaignSave;
using altang::Difficulty;
using altang::Json;
using altang::Team;

namespace {
void check(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(message);
}

BattleState newGame(const std::filesystem::path& resources, Difficulty difficulty) {
    CampaignSave initial{};
    initial.battle.stage = 0;
    initial.battle.settings.difficulty = difficulty;
    return altang::openCampaignStage(std::move(initial), resources);
}

void win(BattleState& battle) {
    std::erase_if(battle.stones, [](const auto& stone) {return stone.team == Team::Enemy;});
    battle.phase = BattlePhase::Won;
    battle.rewardChoices = {{altang::RewardKind::Health, 0, "hp|0|"}};
}
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path resources = argv[1];
    const auto path = std::filesystem::temp_directory_path() /
        ("altang-campaign-replay-" + std::to_string(GetCurrentProcessId()) + ".json");
    try {
        for (auto difficulty : {Difficulty::Easy, Difficulty::Medium, Difficulty::Hard}) {
            auto battle = newGame(resources, difficulty);
            check(battle.stage == 1 && battle.stones.size() == 6, "First stage lineup");
            for (std::size_t stage = 2; stage <= 10; ++stage) {
                win(battle);
                battle.rewardSelected = true;
                const auto setup = altang::loadCampaignLevel(resources, stage, difficulty);
                check(setup && altang::advanceBattleStage(battle, stage - 1, &*setup), "Stage placement");
                check(battle.stage == stage && battle.stones.size() == setup->enemies.size() + 3, "Stage count");
            }
            check(battle.stones.back().boss, "Stage ten boss");
        }

        auto old = newGame(resources, Difficulty::Easy);
        win(old);
        check(altang::confirmBattleReward(old, 1, "hp|0|"), "First reward");
        const Json reward = Json::array({{{"stage", 1}, {"key", "hp|0|"}}});
        altang::writeCampaignSave(path, old, reward, true, false);
        const auto previous = altang::readFile(path);
        auto next = newGame(resources, Difficulty::Hard);
        check(next.stones.back().baseHP == 85, "New run difficulty");
        win(next);
        try {
            altang::writeCampaignSave(path, next, Json::array(), false, true);
            throw std::logic_error("Unclaimed reward wrote the checkpoint");
        } catch (const std::runtime_error&) {}
        check(altang::readFile(path) == previous, "New run or unclaimed reward replaced the old save");
        check(altang::confirmBattleReward(next, 1, "hp|0|"), "New run reward");
        check(!altang::confirmBattleReward(next, 1, "hp|0|"), "Duplicate reward");
        altang::writeCampaignSave(path, next, reward, false, true);
        auto saved = altang::readCampaignSave(path);
        check(saved.history == reward && saved.battle.stage == 1 && saved.battle.playerGrowth.hpBonus == 20,
            "Checkpoint payload");
        check(saved.customPriority && !saved.randomPlacement, "Checkpoint options");
        auto resumed = altang::openCampaignStage(std::move(saved), resources);
        check(resumed.stage == 2 && resumed.settings.difficulty == Difficulty::Hard && resumed.stones.back().baseHP == 85,
            "Continue stage and difficulty");
        check(resumed.stones.front().hp == 120, "Continue reward once");
        std::filesystem::remove(path);
        std::cout << "All 30 level variants and campaign save replacement verified\n";
        return 0;
    } catch (const std::exception& error) {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
        std::cerr << error.what() << '\n';
        return 1;
    }
}
