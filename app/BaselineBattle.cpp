#include "app/BaselineBattle.h"
#include <stdexcept>
#include <windows.h>
namespace altang {
namespace {
template<class Stone> double displayRadius(const Stone& stone){
    if constexpr(requires{stone.radius;})return stone.radius;
    else return 20; // Compatibility with the stage-13 API until A's radius field is merged.
}
}

BattleState baselineBattle(std::uint32_t seed){
    // Display fixture from the reference field. Game bounds/radii remain A's contract.
    const std::vector<StoneSetup> placement{
        {Team::Player,{360,440},100},{Team::Player,{480,440},100},{Team::Player,{600,440},100},
        {Team::Enemy,{360,160},100},{Team::Enemy,{480,160},100},{Team::Enemy,{600,160},100}};
    BattleState state{};if(!startFirstBattle(Team::Player,placement,state,seed))throw std::runtime_error("BASELINE_INITIAL_STATE");return state;
}
std::vector<DisplayStone> displayStones(const BattleState& state){
    std::vector<DisplayStone> result;result.reserve(state.stones.size());
    for(const auto& stone:state.stones)result.push_back({stone.position.x,stone.position.y,displayRadius(stone),stone.team==Team::Enemy});
    return result;
}
}

namespace altang { std::filesystem::path runtimeResources(){wchar_t path[32768];const DWORD count=GetModuleFileNameW(nullptr,path,32768);if(!count||count>=32768)throw std::runtime_error("RESOURCE_PATH");return std::filesystem::path(path).parent_path()/"resources";} }
