#pragma once

#include "Json.h"
#include "game/Alkkagi.h"

namespace altang {

struct CampaignSave {
    BattleState battle;
    Json history;
    bool randomPlacement{};
    bool customPriority{};
};

std::filesystem::path campaignSavePath();
std::optional<BattleStageSetup> loadCampaignLevel(const std::filesystem::path& resources, std::size_t stage, Difficulty difficulty);
BattleState openCampaignStage(CampaignSave saved, const std::filesystem::path& resources);
CampaignSave readCampaignSave(const std::filesystem::path& path);
void writeCampaignSave(const std::filesystem::path& path, const BattleState& battle, const Json& history,
                       bool randomPlacement, bool customPriority);
std::string_view campaignDifficultyName(Difficulty difficulty);

}
