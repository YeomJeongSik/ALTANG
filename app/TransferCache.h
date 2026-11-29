#pragma once
#include "Json.h"
#include <map>
namespace altang {
// References are session-local transport data. Expanded requests still pass normal service validation.
class TransferCache {
    std::map<std::string,Json> images_;
    Json project_=nullptr;std::uint64_t token_{};std::size_t imageBytes_{};
public:
    void reset(){images_.clear();imageBytes_=0;project_=nullptr;++token_;}
    void expand(Json& request){
        if(request.contains("projectRefs")){
            if(project_.is_null()||request.at("projectBase")!=token_||!request.at("projectRefs").is_array())throw std::runtime_error("NATIVE_REFERENCE_STALE");
            for(const auto& key:request.at("projectRefs")){const auto name=key.get<std::string>();if(!project_.contains(name)||request.at("project").contains(name))throw std::runtime_error("NATIVE_REFERENCE_STALE");request["project"][name]=project_.at(name);}
        }
        auto expandImages=[&](Json& rows){
            if(!rows.is_array()||rows.size()>128)throw std::runtime_error("NATIVE_TRANSFER_IMAGES");
            for(auto& row:rows){const auto id=row.at("id").get<std::string>();if(id.empty()||id.size()>128)throw std::runtime_error("NATIVE_TRANSFER_IMAGE_ID");
                if(row.size()==1){auto found=images_.find(id);if(found==images_.end())throw std::runtime_error("NATIVE_REFERENCE_STALE");row=found->second;}
                else{const auto bytes=row.dump().size();if(bytes>256ull*1024*1024)throw std::runtime_error("NATIVE_TRANSFER_IMAGE_BUDGET");
                    auto old=images_.find(id);if(old!=images_.end()&&old->second!=row)throw std::runtime_error("NATIVE_TRANSFER_IMAGE_CONFLICT");
                    if(old==images_.end()){if(images_.size()>=128||imageBytes_+bytes>256ull*1024*1024){images_.clear();imageBytes_=0;}images_.emplace(id,row);imageBytes_+=bytes;}
                }
            }
        };
        if(request.contains("images"))expandImages(request["images"]);
        for(const char* key:{"definition","sceneBindings"})if(request.contains(key)&&request[key].contains("images"))expandImages(request[key]["images"]);
    }
    std::uint64_t remember(const Json& project){project_=project;return ++token_;}
};
}
