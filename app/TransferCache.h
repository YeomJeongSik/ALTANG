#pragma once
#include "Json.h"
#include <map>
#include <memory>
namespace altang {
// References are session-local transport data. Expanded requests still pass normal service validation.
class TransferCache {
    std::map<std::string,std::shared_ptr<const Json>> images_;
    std::map<std::string,std::shared_ptr<const Json>> requestImages_;
    Json project_=nullptr;std::uint64_t token_{};std::size_t imageBytes_{};
public:
    void reset(){images_.clear();requestImages_.clear();imageBytes_=0;project_=nullptr;++token_;}
    std::shared_ptr<const Json> image(const std::string& id)const{auto found=requestImages_.find(id);if(found==requestImages_.end())throw std::runtime_error("NATIVE_REFERENCE_STALE");return found->second;}
    void expand(Json& request){
        requestImages_.clear();
        const bool scene=request.at("op")=="scene-render";
        if(request.contains("projectRefs")){
            if(project_.is_null()||request.at("projectBase")!=token_||!request.at("projectRefs").is_array())throw std::runtime_error("NATIVE_REFERENCE_STALE");
            for(const auto& key:request.at("projectRefs")){const auto name=key.get<std::string>();if(!project_.contains(name)||request.at("project").contains(name))throw std::runtime_error("NATIVE_REFERENCE_STALE");request["project"][name]=project_.at(name);}
        }
        auto expandImages=[&](Json& rows){
            if(!rows.is_array()||rows.size()>128)throw std::runtime_error("NATIVE_TRANSFER_IMAGES");
            for(auto& row:rows){const auto id=row.at("id").get<std::string>();if(id.empty()||id.size()>128)throw std::runtime_error("NATIVE_TRANSFER_IMAGE_ID");
                if(row.size()==1){auto found=images_.find(id);if(found==images_.end())throw std::runtime_error("NATIVE_REFERENCE_STALE");if(!scene)row=*found->second;}
                else{const auto bytes=row.dump().size();if(bytes>256ull*1024*1024)throw std::runtime_error("NATIVE_TRANSFER_IMAGE_BUDGET");
                    auto old=images_.find(id);if(old!=images_.end()&&*old->second!=row)throw std::runtime_error("NATIVE_TRANSFER_IMAGE_CONFLICT");
                    if(old==images_.end()){if(images_.size()>=128||imageBytes_+bytes>256ull*1024*1024){images_.clear();imageBytes_=0;}images_.emplace(id,std::make_shared<const Json>(row));imageBytes_+=bytes;}
                }
                if(scene){requestImages_[id]=images_.at(id);row={{"id",id}};}
            }
        };
        if(request.contains("images"))expandImages(request["images"]);
        for(const char* key:{"definition","sceneBindings"})if(request.contains(key)&&request[key].contains("images"))expandImages(request[key]["images"]);
    }
    std::uint64_t remember(const Json& project){project_=project;return ++token_;}
};
}
