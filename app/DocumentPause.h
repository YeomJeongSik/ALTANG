#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
namespace altang {
// Only the file operation which suspended this generation may restore it.
class DocumentPause {
    std::string id_;std::uint64_t generation_{};bool resume_{};
public:
    bool active()const{return !id_.empty();}
    void begin(std::string id,std::uint64_t generation,bool resume){
        if(active())throw std::runtime_error("PROJECT_IO_BUSY");
        id_=std::move(id);generation_=generation;resume_=resume;
    }
    void check(const std::string& id)const{if(!active()||id!=id_)throw std::runtime_error("PROJECT_IO_STALE");}
    void replaced(){resume_=false;}
    bool finish(const std::string& id,std::uint64_t generation,bool runtimeActive){
        check(id);const bool resume=resume_&&generation==generation_&&runtimeActive;
        id_.clear();resume_=false;return resume;
    }
};
}
