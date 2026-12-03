#pragma once
#include "Json.h"
#include <functional>
#include <memory>
#include <map>
#include <vector>
#include <mutex>

namespace altang {
class ProjectStore {
    struct HistoryState;
    using History = std::shared_ptr<const HistoryState>;
public:
    using Snapshot = std::shared_ptr<const Json>;
    class View {
        friend class ProjectStore;
        History state_;const Json* borrowed_{};
        explicit View(History state):state_(std::move(state)){}
    public:
        View()=default;View(const Json& value):borrowed_(&value){};View(const Json* value):borrowed_(value){}
        class Rows {
            friend class View;const HistoryState* state_{};const Json* array_{};bool images_{};
            Rows(const HistoryState* state,const Json* array,bool images=false):state_(state),array_(array),images_(images){}
        public:
            struct Iterator {const Rows* rows;std::size_t index;const Json& operator*()const{return rows->at(index);}Iterator& operator++(){++index;return *this;}bool operator!=(const Iterator& other)const{return index!=other.index;}};
            std::size_t size()const;const Json& at(std::size_t index)const;
            Iterator begin()const{return {this,0};}Iterator end()const{return {this,size()};}
        };
        std::size_t materializations()const;
        bool contains(std::string_view key)const;
        bool is_object()const;explicit operator bool()const{return state_||borrowed_;}
        const Json& at(std::string_view key)const;const Json& operator[](std::string_view key)const{return at(key);}
        template<class T>T value(const char* key,T fallback)const{return contains(key)?at(key).get<T>():std::move(fallback);}
        Rows rows(std::string_view key)const;Rows assets()const{return rows("assets");}
        const Json& nativeConfig()const;Rows nativeImages()const;
        void sections(const std::function<void(const std::string&,const Json&)>& visit)const;
        const View* operator->()const{return this;}const View& operator*()const{return *this;}View get()const{return *this;}
        bool operator==(const View& other)const{return state_==other.state_&&borrowed_==other.borrowed_;}
    };
    struct Candidate { std::uint64_t generation{}, revision{}; Snapshot project; View view()const{return history?View(history):View(project.get());} private: friend class ProjectStore; std::shared_ptr<const HistoryState> history; };
    struct SaveCapture {std::uint64_t generation{};Snapshot project;std::string bytes,hash; private:friend class ProjectStore;History state;};
    explicit ProjectStore(Json project);
    static void validate(const Json& project);
    Candidate prepare(const std::function<void(Json&)>& edit) const;
    Candidate prepareReplacement(Json project) const;
    Candidate prepareSections(std::initializer_list<const char*> keys,const std::function<void(Json&)>& edit,std::vector<Json> upserts={},bool shareNativeImages=false,std::vector<Json> images={})const;
    View view()const{return View(state_);}
    // GPU preparation occurs before commit; stale candidates never change history or data.
    bool commit(Candidate candidate);
    bool undo();
    bool redo();
    bool hasUndo()const noexcept{return !undo_.empty();}
    bool hasRedo()const noexcept{return !redo_.empty();}
    Snapshot undoSnapshot()const;
    View undoView()const{return View(undo_.empty()?History{}:undo_.back());}
    View redoView()const{return View(redo_.empty()?History{}:redo_.back());}
    Snapshot redoSnapshot()const;
    void load(std::string_view bytes);
    void validateSave(std::stop_token cancellation={})const;
    SaveCapture captureSave(bool retainSnapshot=true,std::stop_token cancellation={})const;
    bool completeSave(const SaveCapture& capture);
    std::string save(const std::filesystem::path& path, const std::optional<std::string>& expectedHash);
    Snapshot snapshot() const { if(!project_)project_=restore(state_);return project_; }
    Snapshot savedSnapshot() const { return restore(savedState_); }
    const Json& sourceEnvelope()const noexcept{return sourceEnvelope_;}
    void setRecoveryDrafts(Json drafts);
    Json recoveryDrafts()const;
    std::uint64_t revision() const noexcept { return revision_; }
    std::uint64_t generation() const noexcept { return generation_; }
    bool dirty() const noexcept { return savedState_ != state_; }
private:
    friend class PrototypeDocument;
    mutable Snapshot project_;Json sourceEnvelope_;std::size_t envelopeBytes_{},envelopeEvents_{};
    struct HistoryAsset {std::shared_ptr<const Json> value;std::size_t bytes,canonicalBytes,events;};
    struct HistoryState {std::map<std::string,HistoryAsset> sections;std::vector<HistoryAsset> assets,nativeImages;bool hasAssets{},hasNativeImages{};mutable std::shared_ptr<const Json> nativeFull;std::size_t bytes{};mutable std::weak_ptr<const Json> snapshot;mutable std::mutex mutex;mutable std::size_t fullJsonBuilds{};HistoryState()=default;HistoryState(const HistoryState& before):sections(before.sections),assets(before.assets),nativeImages(before.nativeImages),hasAssets(before.hasAssets),hasNativeImages(before.hasNativeImages),bytes(before.bytes){};};
    History state_,savedState_;
    std::vector<History> undo_, redo_;
    static void setNativeImages(HistoryState& state,const Json& images,const History& previous);
    static History remember(Snapshot project,const History& previous={});
    static Snapshot restore(const History& state);
    void setSourceEnvelope(Json envelope);
    static void validateSave(const History& state,std::size_t envelopeBytes,std::size_t envelopeEvents,std::stop_token cancellation={});
    static std::size_t historyBytes(const std::vector<History>& states);
    static void validate(const View& project,const ProjectStore* previous);
    std::uint64_t revision_{}, generation_{1};
    struct Decoded{Json project,envelope;};
    static Decoded decode(std::string_view bytes);
};
}
