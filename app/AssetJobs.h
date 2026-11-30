#pragma once
#include "Environment.h"
#include "ModelImport.h"
#include <mutex>
#include <thread>
namespace altang {
class AssetJobs {
    // Join before destroying anything the worker writes, including cancellation errors.
    struct Work{std::mutex mutex;std::string id,scope,error;bool done{};Json result;std::shared_ptr<ModelAsset> model;std::shared_ptr<EnvironmentData> environment;std::jthread thread;};
    std::unique_ptr<Work> work_;std::uint64_t serial_{};std::string modelId_;std::shared_ptr<ModelAsset> model_;std::shared_ptr<EnvironmentData> environment_;
public:
    ~AssetJobs(){if(work_)work_->thread.request_stop();}
    void reset(const std::string& preserveEnvironment={}){if(work_)work_->thread.request_stop();model_.reset();modelId_.clear();if(!environmentReady(preserveEnvironment))environment_.reset();}
    void reap(){if(!work_)return;std::unique_lock lock(work_->mutex);if(work_->done&&work_->thread.get_stop_token().stop_requested()){lock.unlock();work_.reset();}}
    Json begin(const Json& request){
        reap();if(work_)throw std::runtime_error("ASSET_IMPORT_BUSY");const auto kind=request.at("kind").get<std::string>();if(kind!="model"&&kind!="environment")throw std::runtime_error("ASSET_IMPORT_KIND");
        Json asset=request.value("asset",Json(nullptr));std::string bytes;if(asset.is_null()){bytes=unbase64(request.at("bytes").get_ref<const std::string&>());if(bytes.empty()||bytes.size()>32ull*1024*1024)throw std::runtime_error("ASSET_IMPORT_SIZE");}else if(kind!="environment")throw std::runtime_error("ASSET_IMPORT_KIND");
        const auto name=request.at("name").get<std::string>();if(name.empty()||name.size()>1024)throw std::runtime_error("ASSET_IMPORT_NAME");
        auto work=std::make_unique<Work>();work->id=std::to_string(++serial_);work->scope=canonical(request.at("scope"));auto* data=work.get();
        const auto axis=request.value("upAxis",std::string("Y"));if(axis!="Y"&&axis!="Z")throw std::runtime_error("ASSET_IMPORT_AXIS");const ObjImportOptions options{request.value("scale",1.0),axis=="Z"};const bool referenceResult=request.value("referenceResult",false);
        data->thread=std::jthread([data,bytes=std::move(bytes),asset=std::move(asset),name,kind,options,referenceResult](std::stop_token stop){
            try{if(kind=="environment"){auto decoded=std::make_shared<EnvironmentData>(asset.is_null()?decodeEnvironment(bytes,name,stop):environmentFromAsset(asset,stop));data->result=referenceResult?Json{{"environment",decoded->asset.at("metadata")}}:Json{{"asset",decoded->asset}};data->environment=std::move(decoded);}
                else{auto model=std::make_shared<ModelAsset>(importModel(std::as_bytes(std::span(bytes.data(),bytes.size())),name,options,stop));data->result={{"model",modelJson(*model)}};data->model=std::move(model);}
                if(jsonEventCount(data->result)>jsonEventLimit-9||data->result.dump().size()>64ull*1024*1024)throw std::runtime_error("ASSET_IMPORT_RESULT_LIMIT");
                if(stop.stop_requested())throw std::runtime_error("ASSET_IMPORT_CANCELLED");
            }catch(const std::exception& error){data->error=error.what();}catch(...){data->error="ASSET_IMPORT_FAILED";}
            const std::lock_guard lock(data->mutex);data->done=true;
        });
        const auto id=data->id;work_=std::move(work);return {{"ok",true},{"id",id}};
    }
    Json poll(const Json& request){
        if(!work_||work_->id!=request.at("id").get<std::string>())throw std::runtime_error("ASSET_JOB_CLOSED");
        std::unique_lock lock(work_->mutex);if(!work_->done)return {{"ok",true},{"pending",true}};
        const bool cancelled=work_->thread.get_stop_token().stop_requested(),stale=canonical(request.at("scope"))!=work_->scope;std::string error=cancelled?"ASSET_IMPORT_CANCELLED":stale?"ASSET_IMPORT_STALE":work_->error;
        Json result;if(error.empty()){
            result=std::move(work_->result);result["ok"]=true;result["pending"]=false;result["id"]=work_->id;
            if(work_->model){model_=std::move(work_->model);modelId_=work_->id;}if(work_->environment)environment_=std::move(work_->environment);
        }else result={{"ok",false},{"error",error}};
        lock.unlock();work_.reset();return result;
    }
    void cancel(const std::string& id){if(work_&&work_->id==id)work_->thread.request_stop();}
    std::shared_ptr<const ModelAsset> model(const std::string& id)const{if(!model_||modelId_!=id)throw std::runtime_error("NATIVE_MODEL_EXPIRED");return model_;}
    static std::string hash(const Json& bindings){
        if(!bindings.contains("environment")||bindings.at("environment").is_null())return {};
        const auto& row=bindings.at("environment");return row.contains("hash")?row.at("hash").get<std::string>():row.at("asset").at("metadata").at("sourceSHA256").get<std::string>();
    }
    bool environmentReady(const std::string& hash)const{return environment_&&environment_->asset.at("metadata").at("sourceSHA256")==hash;}
    std::shared_ptr<const EnvironmentData> environment(const Json& bindings)const{
        if(environment_&&bindings.contains("environment")&&!bindings.at("environment").is_null()&&hash(bindings)==environment_->asset.at("metadata").at("sourceSHA256").get_ref<const std::string&>())return environment_;return {};
    }
};
}
