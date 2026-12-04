#pragma once
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

namespace altang {
enum class HostAction { Aim, Fire, CancelAim, Pause, Resume };
struct HostGauge {
    std::uint64_t revision{},round{},cursor{};
    double power{};
    bool operator==(const HostGauge&)const=default;
};
struct HostCommand {
    std::uint64_t generation{},id{},actor{};
    HostAction action{};
    double angle{};
    std::optional<HostGauge> gauge;
    bool operator==(const HostCommand&)const=default;
};
enum class InputResult { Queued, Duplicate, Stale, Invalid, Conflict, Full };
class GameInput {
public:
    std::uint64_t generation()const{return generation_;}
    std::uint64_t begin(){
        if(generation_==std::numeric_limits<std::uint64_t>::max())throw std::runtime_error("INPUT_GENERATION_LIMIT");
        ++generation_;last_=0;pending_.clear();recent_.clear();return generation_;
    }
    InputResult submit(const HostCommand& command){
        if(command.generation!=generation_)return InputResult::Stale;
        if(!command.id||command.id>9007199254740991ull||static_cast<unsigned>(command.action)>static_cast<unsigned>(HostAction::Resume))return InputResult::Invalid;
        if((command.action==HostAction::Aim||command.action==HostAction::Fire)&&!command.actor)return InputResult::Invalid;
        if(!std::isfinite(command.angle)||command.angle<0||command.angle>=360)return InputResult::Invalid;
        if(command.gauge&&(command.action!=HostAction::Fire||!command.gauge->revision||!command.gauge->round||
            !std::isfinite(command.gauge->power)||command.gauge->power<0.1||command.gauge->power>1))return InputResult::Invalid;
        for(const auto& old:recent_)if(old.id==command.id)return old==command?InputResult::Duplicate:InputResult::Conflict;
        if(command.id<=last_)return InputResult::Stale;
        if(pending_.size()>=32)return InputResult::Full;
        pending_.push_back(command);recent_.push_back(command);last_=command.id;
        if(recent_.size()>64)recent_.pop_front();return InputResult::Queued;
    }
    std::size_t pending()const{return pending_.size();}
    std::vector<HostCommand> take(){std::vector<HostCommand> commands(pending_.begin(),pending_.end());pending_.clear();return commands;}
private:
    std::uint64_t generation_{1},last_{};
    std::deque<HostCommand> pending_,recent_;
};
}
