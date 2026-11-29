#pragma once
#include "ProjectStore.h"
#include "NativeFileDialog.h"
#include <mutex>
#include <thread>
namespace altang {
class DocumentFiles {
    struct Work{std::mutex mutex;bool done{},saved{};std::string id,scope,error,hash,action;Json project;std::filesystem::path path;std::shared_ptr<ProjectStore> store;std::jthread thread;};
    std::unique_ptr<Work> work_;std::optional<Json> queued_,immediate_;std::uint64_t serial_{};
    struct Completion{std::string id,hash,action;std::filesystem::path path;std::shared_ptr<ProjectStore> store;};
    std::optional<Completion> completion_;std::filesystem::path path_;std::string hash_,boundGeneration_;std::shared_ptr<const ProjectStore> store_;
public:
    static constexpr UINT message=WM_APP+17;
    ~DocumentFiles(){if(work_)work_->thread.request_stop();}
    Json begin(Json request){
        if(work_||queued_||immediate_||completion_)throw std::runtime_error("PROJECT_IO_BUSY");const auto action=request.at("action").get<std::string>();if(action!="save"&&action!="saveAs"&&action!="open")throw std::runtime_error("PROJECT_IO_ACTION");
        request["id"]=std::to_string(++serial_);const auto id=request["id"];queued_=std::move(request);return {{"ok",true},{"id",id}};
    }
    void choose(HWND owner,bool proof,const std::filesystem::path& resources){
        if(!queued_)return;auto request=std::move(*queued_);queued_.reset();const auto id=request.at("id").get<std::string>(),action=request.at("action").get<std::string>();
        try{
            const auto scope=request.at("scope");const auto generation=scope.at("generation").get<std::string>();
            std::optional<std::filesystem::path> path;const auto proofCase=request.value("proofCase",std::string());
            if(proof){
                if(proofCase=="cancel"){immediate_=Json{{"ok",true},{"pending",false},{"cancelled",true},{"id",id}};return;}
                path=resources.parent_path()/"project-io-proof.altang";
                if(proofCase=="invalid"){path=resources.parent_path()/"project-io-broken.altang";atomicSave(*path,"{broken",std::filesystem::exists(*path)?std::optional{hashFile(*path)}:std::nullopt);}
            }else if(action=="save"&&!path_.empty()&&boundGeneration_==generation)path=path_;
            else path=nativeFileDialog(owner,action!="open",action=="open"?L"ALTANG Project\0*.altang;*.json\0\0":L"ALTANG Project\0*.altang\0\0");
            if(!path){immediate_=Json{{"ok",true},{"pending",false},{"cancelled",true},{"id",id}};return;}
            auto work=std::make_unique<Work>();auto* data=work.get();data->id=id;data->action=action;data->path=*path;data->scope=canonical(scope);
            const auto base=boundGeneration_==generation?store_:nullptr;
            const auto expected=action=="save"&&*path==path_&&boundGeneration_==generation?std::optional{hash_}:std::optional<std::string>{};
            const bool inspect=action!="open"&&!expected;auto project=std::move(request["project"]);auto drafts=request.value("recoveryDrafts",Json(nullptr));
            data->thread=std::jthread([data,base,expected,inspect,project=std::move(project),drafts=std::move(drafts)](std::stop_token stop)mutable{
                try{
                    if(stop.stop_requested())throw std::runtime_error("PROJECT_IO_CANCELLED");
                    if(data->action=="open"){
                        auto store=std::make_shared<ProjectStore>(Json{{"schemaVersion",1},{"projectId","load-candidate"}});const auto bytes=readFile(data->path,packageLimit,stop);store->load(bytes);store->validateSave(stop);
                        data->project=*store->snapshot();data->hash=sha256(bytes);data->store=std::move(store);
                    }else{
                        auto store=base?std::make_shared<ProjectStore>(*base):std::make_shared<ProjectStore>(std::move(project));
                        if(base)store->commit(store->prepareReplacement(std::move(project)));
                        store->setRecoveryDrafts(std::move(drafts));
                        const auto capture=store->captureSave(false,stop);auto target=expected;if(inspect&&std::filesystem::exists(data->path))target=hashFile(data->path,packageLimit,stop);
                        atomicSave(data->path,capture.bytes,target,stop);data->saved=true;data->hash=capture.hash;store->completeSave(capture);data->store=std::move(store);
                    }
                    if(stop.stop_requested()&&!data->saved)throw std::runtime_error("PROJECT_IO_CANCELLED");
                }catch(const std::exception& error){data->error=error.what();}catch(...){data->error="PROJECT_IO_FAILED";}
                const std::lock_guard lock(data->mutex);data->done=true;
            });work_=std::move(work);
        }catch(const std::exception& error){immediate_=Json{{"ok",false},{"id",id},{"error",error.what()}};}
    }
    Json poll(const std::string& id){
        if(immediate_){if(immediate_->at("id")!=id)throw std::runtime_error("PROJECT_IO_STALE");auto reply=std::move(*immediate_);immediate_.reset();return reply;}
        if(queued_){if(queued_->at("id")!=id)throw std::runtime_error("PROJECT_IO_STALE");return {{"ok",true},{"pending",true}};}
        if(!work_||work_->id!=id)throw std::runtime_error("PROJECT_IO_CLOSED");std::unique_lock lock(work_->mutex);if(!work_->done)return {{"ok",true},{"pending",true}};
        Json reply={{"ok",work_->error.empty()||work_->saved},{"pending",false},{"id",id},{"saved",work_->saved}};
        if(!work_->error.empty()&&!work_->saved)reply["error"]=work_->error;
        else{reply["hash"]=work_->hash;reply["loaded"]=work_->action=="open";if(work_->action=="open"){reply["project"]=std::move(work_->project);reply["recoveryDrafts"]=work_->store->recoveryDrafts();}completion_=Completion{id,work_->hash,work_->action,work_->path,work_->store};}
        lock.unlock();work_.reset();return reply;
    }
    void accept(const std::string& id,bool accepted,const std::string& generation){
        if(!completion_||completion_->id!=id)throw std::runtime_error("PROJECT_IO_STALE");
        if(accepted){path_=completion_->path;hash_=completion_->hash;store_=completion_->store;boundGeneration_=generation;}completion_.reset();
    }
    void cancel(const std::string& id){if(queued_&&queued_->at("id").get<std::string>()==id){queued_.reset();immediate_=Json{{"ok",true},{"pending",false},{"id",id},{"cancelled",true}};}if(work_&&work_->id==id)work_->thread.request_stop();}
    bool finish(const std::string& id){
        if(queued_&&queued_->at("id")==id)cancel(id);
        if(work_){if(work_->id!=id)throw std::runtime_error("PROJECT_IO_STALE");std::unique_lock lock(work_->mutex);if(!work_->done){work_->thread.request_stop();return false;}lock.unlock();work_.reset();}
        if(completion_&&completion_->id==id)completion_.reset();
        if(immediate_&&immediate_->at("id")==id)immediate_.reset();
        return true;
    }
};
}
