#include "app/WebPlayer.h"
#include "app/BaselineBattle.h"
#include "platform/Window.h"
#include "render/RenderDevice.h"
#include "render/SurfaceRenderer.h"
#include "Json.h"
#include "app/GameInput.h"
#include "app/BattlePresentation.h"
#include "app/BattleEffects.h"
#include "app/BattleOptions.h"
#include "app/Campaign.h"
#include "app/AssetJobs.h"
#include "app/DocumentFiles.h"
#include "app/DocumentPause.h"
#include "app/TransferCache.h"
#include <glm/gtc/type_ptr.hpp>
#include "platform/InputRouter.h"
#include <algorithm>
#include <windows.h>
#include <wrl.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>
#include <limits>
#include <deque>

namespace altang {
namespace {
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Callback;
void require(HRESULT result,const char* error){if(FAILED(result))throw std::runtime_error(std::string(error)+" (HRESULT "+std::to_string(static_cast<long>(result))+")");}
std::string utf8(std::wstring_view text){
    if(text.empty())return {};const int count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);
    if(!count)throw std::runtime_error("WEB_UTF8");std::string result(count,'\0');WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),result.data(),count,nullptr,nullptr);return result;
}
std::wstring wide(std::string_view text){
    if(text.empty())return {};const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0);
    if(!count)throw std::runtime_error("WEB_UTF16");std::wstring result(count,L'\0');MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),result.data(),count);return result;
}
int sceneInteger(const Json& value, int minimum, int maximum) {
    if (!value.is_number_integer()) throw std::runtime_error("SCENE_INTEGER");
    const double number = value.get<double>();
    if (number < minimum || number > maximum) throw std::runtime_error("SCENE_INTEGER_RANGE");
    return static_cast<int>(number);
}

BattleState sceneBattle(const Json& request) {
    BattleSettings settings;
    const auto seed = request.value("seed", Json(defaultBattleSeed));
    if (!seed.is_number_integer() || seed.get<double>() < 1 ||
        seed.get<double>() > std::numeric_limits<std::uint32_t>::max()) throw std::runtime_error("SCENE_SEED");
    settings.seed = seed.get<std::uint32_t>();
    const auto edited = request.value("settings", Json::object());
    if (!edited.is_object()) throw std::runtime_error("SCENE_SETTINGS");
    const auto difficulty = edited.value("difficulty", std::string("medium"));
    if (difficulty == "easy") settings.difficulty = Difficulty::Easy;
    else if (difficulty == "hard") settings.difficulty = Difficulty::Hard;
    else if (difficulty != "medium") throw std::runtime_error("SCENE_DIFFICULTY");

    const auto mode = edited.value("mode", std::string("normal"));
    if (mode == "material") {
        constexpr std::string_view names[]{"none","fire","water","glass","rock","ice","electric"};
        const auto material = edited.at("material").get<std::string>();
        const auto found = std::find(std::begin(names), std::end(names), material);
        if (found == std::end(names)) throw std::runtime_error("SCENE_MATERIAL");
        settings.material = static_cast<StoneMaterial>(found - std::begin(names));
        settings.materialLevel = sceneInteger(edited.at("level"), 0, 3);
        settings.playerCount = sceneInteger(edited.at("playerCount"), 1, 10);
        settings.enemyCount = 2;
        settings.hp = edited.at("hp").get<double>();
        settings.resistance = edited.at("resistance").get<double>();
        settings.push = edited.at("push").get<double>();
        settings.maxSpeed = edited.at("maxSpeed").get<double>();
        settings.damping = edited.at("damping").get<double>();
        settings.restitution = edited.at("restitution").get<double>();
        settings.noise = edited.at("noise").get<bool>();
    } else if (mode != "normal") {
        throw std::runtime_error("SCENE_MODE");
    }

    const auto rows = request.value("placements", Json::array());
    if (!rows.is_array() || rows.size() > 20) throw std::runtime_error("SCENE_PLACEMENTS");
    std::vector<PlacementEdit> placements;
    placements.reserve(rows.size());
    for (const auto& row : rows) {
        const auto side = row.at("side").get<std::string>();
        if (side != "P" && side != "E") throw std::runtime_error("SCENE_PLACEMENT_ROLE");
        const auto team = side == "P" ? Team::Player : Team::Enemy;
        placements.push_back({team, sceneInteger(row.at("number"), 1, 10),
            {row.at("x").get<double>(), row.at("y").get<double>()}});
    }
    BattleState battle{};
    if (!startEditedBattle(Team::Player, settings, placements, battle)) {
        throw std::runtime_error("SCENE_BATTLE_REJECTED");
    }
    BattleOptions{edited.value("randomPlacement",false),edited.value("customPriority",false)}.place(battle,placements);
    if (mode == "material") {
        battle.playerGrowth.activeCharges.fill(1);
        battle.roundStartGrowth = battle.playerGrowth;
    }
    return battle;
}

struct State;
class Dispatch final:public IDispatch {
public:
    explicit Dispatch(State* state):state_(state){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** result)override{if(!result)return E_POINTER;*result=nullptr;if(id==IID_IUnknown||id==IID_IDispatch){*result=static_cast<IDispatch*>(this);AddRef();return S_OK;}return E_NOINTERFACE;}
    ULONG STDMETHODCALLTYPE AddRef()override{return ++refs_;}
    ULONG STDMETHODCALLTYPE Release()override{const auto count=--refs_;if(!count)delete this;return count;}
    HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT* count)override{if(!count)return E_POINTER;*count=0;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT,LCID,ITypeInfo** info)override{if(info)*info=nullptr;return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID,LPOLESTR* names,UINT count,LCID,DISPID* ids)override{if(!names||!ids)return E_POINTER;if(count!=1||wcscmp(names[0],L"request"))return DISP_E_UNKNOWNNAME;ids[0]=1;return S_OK;}
    HRESULT STDMETHODCALLTYPE Invoke(DISPID id,REFIID,LCID,WORD flags,DISPPARAMS* args,VARIANT* result,EXCEPINFO*,UINT*)override;
private:
    ULONG refs_{1};State* state_;
};

struct State:std::enable_shared_from_this<State> {
    HWND window{};bool proof{},startupCheck{},closing{},ready{},passed{};std::string error;
    bool fullscreen{},aimPointer{},boundsPending{};int cursorHides{};double pointerX{};RECT webBounds{-1,-1,-1,-1};LONG_PTR windowStyle{};WINDOWPLACEMENT windowPlacement{sizeof(WINDOWPLACEMENT)};
    ComPtr<ICoreWebView2Environment> environment;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> view;
    ComPtr<IDispatch> dispatch;
    ComPtr<ICoreWebView2SharedBuffer> pixelBuffer;BYTE* pixelData{};
    static constexpr std::size_t pixelCapacity=33177600;
    std::unique_ptr<Window> glWindow;
    std::unique_ptr<RenderDevice> device;
    std::unique_ptr<BaselineScene> scene;
    BattleState battle=baselineBattle();
    InputRouter input;
    GameInput commands;
    BattlePresentation presentation;
    BattleEffects effects;
    BattleOptions options;
    AssetJobs assets;
    DocumentFiles files;
    DocumentPause ioPause;TransferCache transfer;
    bool battleStarted{};
    struct CampaignSession {
        BattleState stageStart;
        Json history = Json::array();
        std::size_t cleared{};
    };
    std::optional<CampaignSession> campaign;
    struct ParkedBattle{BattleState battle;std::uint64_t generation,ticks;double remainder;std::string reward;Json bindings;std::shared_ptr<const EnvironmentData> environment;BattlePresentation presentation;BattleOptions options;std::optional<CampaignSession> campaign;};
    std::optional<ParkedBattle> parked;std::string activeMode="normal";
    Json activeBindings={{"meshes",Json::array()},{"stones",Json::array()},{"field",nullptr}};std::shared_ptr<const EnvironmentData> activeEnvironment;std::shared_ptr<const EnvironmentData> defaultEnvironment;
    std::string confirmedRewardKey;
    std::uint64_t battleTicks{};
    double tickRemainder{};
    std::deque<Json> displaySnapshots;
    bool threeD{};unsigned initialCalls{},renderCalls{};
    const std::filesystem::path resources=runtimeResources();
    const std::filesystem::path validationSave = std::filesystem::temp_directory_path() /
        ("altang-web-test-save-" + std::to_string(GetCurrentProcessId()) + ".json");
    std::filesystem::path progressPath() const {return proof || startupCheck ? validationSave : campaignSavePath();}
    static constexpr const wchar_t* page=L"https://altang.local/native.html";
    ~State(){if(pixelBuffer)pixelBuffer->Close();if(proof||startupCheck){std::error_code ignored;std::filesystem::remove(validationSave,ignored);}}
    Json initPixels(){
        if(pixelBuffer)return {{"ok",true},{"available",true}};
        ComPtr<ICoreWebView2Environment12> sharedEnvironment;ComPtr<ICoreWebView2_17> sharedView;
        if(FAILED(environment.As(&sharedEnvironment))||FAILED(view.As(&sharedView)))return {{"ok",true},{"available",false}};
        ComPtr<ICoreWebView2SharedBuffer> candidate;BYTE* data{};
        if(FAILED(sharedEnvironment->CreateSharedBuffer(pixelCapacity,&candidate)))return {{"ok",true},{"available",false}};
        const auto metadata=wide(Json{{"kind","altang-rgba-v1"},{"id",1},{"bytes",pixelCapacity}}.dump());
        if(FAILED(candidate->get_Buffer(&data))||FAILED(sharedView->PostSharedBufferToScript(candidate.Get(),COREWEBVIEW2_SHARED_BUFFER_ACCESS_READ_ONLY,metadata.c_str()))){candidate->Close();return {{"ok",true},{"available",false}};}
        pixelBuffer=std::move(candidate);pixelData=data;return {{"ok",true},{"available",true}};
    }
    std::span<std::uint8_t> pixelDestination(const Json& request){
        if(!request.contains("pixelBuffer"))return {};
        if(!pixelBuffer||request.at("pixelBuffer")!=1)throw std::runtime_error("NATIVE_PIXEL_BUFFER");
        const auto width=sceneInteger(request.at("width"),1,4096),height=sceneInteger(request.at("height"),1,4096);const auto bytes=std::size_t(width)*height*4;
        if(bytes>pixelCapacity)throw std::runtime_error("NATIVE_PIXEL_SIZE");return {pixelData,bytes};
    }
    Json finishPixels(Json reply,std::span<std::uint8_t> output){
        if(!output.empty()&&!reply.value("pending",false)){
            if(reply.at("pixelBytes")!=output.size())throw std::runtime_error("NATIVE_PIXEL_SIZE");
            reply.erase("pixelBytes");reply["pixelBuffer"]={{"id",1},{"bytes",output.size()}};
        }return reply;
    }

    void fail(const std::exception& e){error=e.what();closing=true;}
    void aimCursor(bool active){
        if(active==aimPointer)return;
        if(active){
            RAWINPUTDEVICE mouse{0x01,0x02,RIDEV_INPUTSINK,window};
            if(!RegisterRawInputDevices(&mouse,1,sizeof(mouse)))throw std::runtime_error("RAW_MOUSE_REGISTER");
            RECT area{};GetClientRect(window,&area);POINT a{area.left,area.top},b{area.right,area.bottom};
            if(!ClientToScreen(window,&a)||!ClientToScreen(window,&b)){mouse.dwFlags=RIDEV_REMOVE;mouse.hwndTarget=nullptr;RegisterRawInputDevices(&mouse,1,sizeof(mouse));throw std::runtime_error("RAW_MOUSE_BOUNDS");}
            const int centerX=(a.x+b.x)/2,centerY=(a.y+b.y)/2;RECT clip{centerX,centerY,centerX+1,centerY+1};if(!ClipCursor(&clip)){mouse.dwFlags=RIDEV_REMOVE;mouse.hwndTarget=nullptr;RegisterRawInputDevices(&mouse,1,sizeof(mouse));throw std::runtime_error("RAW_MOUSE_CLIP");}
            SetCursorPos(centerX,centerY);while(ShowCursor(FALSE)>=0)++cursorHides;++cursorHides;
        }else{
            RAWINPUTDEVICE mouse{0x01,0x02,RIDEV_REMOVE,nullptr};RegisterRawInputDevices(&mouse,1,sizeof(mouse));ClipCursor(nullptr);
            while(cursorHides>0){ShowCursor(TRUE);--cursorHides;}
        }
        aimPointer=active;pointerX=0;
    }
    void resize(){if(controller){RECT bounds{};GetClientRect(window,&bounds);if(!EqualRect(&bounds,&webBounds)){require(controller->put_Bounds(bounds),"WEB_BOUNDS");webBounds=bounds;}require(controller->NotifyParentWindowPositionChanged(),"WEB_PARENT_POSITION");}}
    void scheduleBounds(){aimCursor(false);if(!boundsPending){boundsPending=true;PostMessageW(window,WM_APP+73,0,0);}}
    void fitFullscreen(){
        MONITORINFO monitor{sizeof(MONITORINFO)};
        if(!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor))throw std::runtime_error("WEB_FULLSCREEN_MONITOR");
        const auto& r=monitor.rcMonitor;
        if(!SetWindowPos(window,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED|SWP_NOACTIVATE))throw std::runtime_error("WEB_FULLSCREEN_SIZE");
    }
    void setFullscreen(bool enabled){
        if(fullscreen==enabled)return;
        if(enabled){
            if(!GetWindowPlacement(window,&windowPlacement))throw std::runtime_error("WEB_WINDOW_PLACEMENT");
            windowStyle=GetWindowLongPtrW(window,GWL_STYLE);
            SetLastError(0);if(!SetWindowLongPtrW(window,GWL_STYLE,windowStyle&~WS_OVERLAPPEDWINDOW)&&GetLastError())throw std::runtime_error("WEB_FULLSCREEN_STYLE");
            fullscreen=true;
            try{fitFullscreen();}catch(...){fullscreen=false;SetWindowLongPtrW(window,GWL_STYLE,windowStyle);SetWindowPlacement(window,&windowPlacement);throw;}
        }else{
            SetLastError(0);if(!SetWindowLongPtrW(window,GWL_STYLE,windowStyle)&&GetLastError())throw std::runtime_error("WEB_WINDOW_STYLE");
            fullscreen=false;
            if(!SetWindowPlacement(window,&windowPlacement)||!SetWindowPos(window,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED))throw std::runtime_error("WEB_WINDOW_RESTORE");
        }
        scheduleBounds();
    }
    void beginBattle(BattleState next) {
        aimCursor(false);
        battle = std::move(next);
        confirmedRewardKey.clear();
        battleStarted = true;
        battleTicks = 0;
        tickRemainder = 0.0;
        commands.begin();
        effects.begin(commands.generation());
        options.observe(battle);
        input.focus(false);
        input.focus(true);
    }

    bool nextStage(BattleState& next) const {
        const auto level = campaign ? loadCampaignLevel(resources, next.stage + 1, next.settings.difficulty) : std::nullopt;
        if (!advanceBattleStage(next, next.stage, level ? &*level : nullptr)) return false;
        options.place(next, {}, level.has_value());
        return true;
    }

    void advanceBattle(int ticks) {
        if (!battleStarted || ticks <= 0) {
            return;
        }
        options.observe(battle);
        if(proof&&!battle.paused)effects.advance(ticks*motionStepSeconds);
        static constexpr BattleCommand actions[]{BattleCommand::Aim, BattleCommand::Fire,
            BattleCommand::CancelAim, BattleCommand::Pause, BattleCommand::Resume};
        for (const auto& command : commands.take()) {
            if(options.ordering&&command.action!=HostAction::Pause)continue;
            if(command.gauge){
                const auto& gauge=*command.gauge;
                if(battle.currentTurn==Team::Player&&battle.round==gauge.round&&battle.actionIndex==gauge.cursor)
                    applyBattleCommand(battle,BattleCommand::Fire,static_cast<std::size_t>(command.actor),0.0,gauge.tick);
                continue;
            }
            applyBattleCommand(battle, actions[static_cast<unsigned>(command.action)],
                               static_cast<std::size_t>(command.actor), command.angle);
        }
        for (int tick = 0; tick < ticks && !battle.paused &&
             battle.phase != BattlePhase::Won && battle.phase != BattlePhase::Lost; ++tick) {
            effects.before(battle);
            stepBattleTick(battle);
            options.observe(battle);
            effects.after(battle,static_cast<double>(battleTicks+1)*motionStepSeconds);
            ++battleTicks;
        }
    }

    void advanceClock(double seconds) {
        assets.reap();
        if (!battleStarted || proof) {
            return;
        }
        if(!battle.paused)effects.advance(seconds);
        tickRemainder += std::min(seconds, 0.1);
        const int ticks = static_cast<int>(tickRemainder / motionStepSeconds);
        tickRemainder -= ticks * motionStepSeconds;
        advanceBattle(ticks);
    }

    void ensureScene(){
        if(!scene){glWindow=std::make_unique<Window>(false);device=std::make_unique<RenderDevice>();scene=std::make_unique<BaselineScene>(resources);}
    }
    Json snapshot() {
        BattleHud hud;
        hud.connected = battleStarted;
        hud.paused = !battleStarted || battle.paused;
        hud.angle = battle.aimAngleDegrees;
        hud.clock = static_cast<double>(battleTicks) * motionStepSeconds;
        hud.tick = battleTicks;
        hud.rewardKey = confirmedRewardKey;
        hud.visual=effects.snapshot(battle,commands.generation(),hud.clock);
        hud.visual["nativeOptions"]={{"randomPlacement",options.randomPlacement},{"customPriority",options.customPriority}};
        const auto gauge = getBattlePowerGauge(battle);
        hud.marker = gauge.marker;
        hud.center = gauge.center;
        hud.halfWidth = gauge.halfWidth;
        hud.gaugeTick = battle.actionTicks;
        hud.power = battle.currentTurn == Team::Enemy ? battle.enemyPower : previewBattlePlayerPower(battle,gauge.power);
        switch (battle.phase) {
        case BattlePhase::AwaitingAction:
            hud.phase = battle.currentTurn == Team::Enemy ? "ai" : battle.aiming ? "aim" : "prepare";
            break;
        case BattlePhase::Moving:
        case BattlePhase::MotionSettled:
            hud.phase = "physics";
            break;
        case BattlePhase::Won:
            hud.phase = "won";
            break;
        case BattlePhase::Lost:
            hud.phase = "lost";
            break;
        }
        if (battle.actionIndex < battle.actionQueue.size()) {
            const auto id = battle.actionQueue[battle.actionIndex].stoneId;
            if (std::any_of(battle.stones.begin(), battle.stones.end(),
                            [id](const StoneState& stone) { return stone.id == id; })) {
                hud.actor = id;
            }
        }
        if(options.ordering){hud.phase="order";hud.actor=0;hud.paused=true;}
        auto frame=presentation.update(battle,hud,commands.generation());
        if (campaign) frame["campaignDifficulty"] = campaignDifficultyName(battle.settings.difficulty);
        frame["sceneBindings"]=scene?scene->bindingInfo():Json{{"field",false},{"roles",Json::array()},{"meshes",0}};
        if(displaySnapshots.empty()||displaySnapshots.back().at("generation")!=frame.at("generation")||displaySnapshots.back().at("revision")!=frame.at("revision")){
            displaySnapshots.push_back(frame);if(displaySnapshots.size()>32)displaySnapshots.pop_front();
        }
        return frame;
    }
    Json renderSnapshot(const Json& request){
        if(!request.contains("snapshotRevision"))return snapshot();
        if(request.at("generation")!=commands.generation())throw std::runtime_error("NATIVE_DISPLAY_STALE");
        for(const auto& frame:displaySnapshots)if(frame.at("generation")==request.at("generation")&&frame.at("revision")==request.at("snapshotRevision"))return frame;
        throw std::runtime_error("NATIVE_DISPLAY_STALE");
    }
    Json call(Json request){
        if(!ready||closing)throw std::runtime_error("WEB_NOT_READY");
        const auto op=request.at("op").get<std::string>();
        transfer.expand(request);
        if(ioPause.active()&&(op=="begin-game"||op=="restart-round"||op=="progress-command"))throw std::runtime_error("INPUT_BLOCKED_IO");
        if(op=="campaign-status"){
            try {
                const auto path = progressPath();
                if (!std::filesystem::exists(path)) return {{"ok",true},{"available",false}};
                const auto saved = readCampaignSave(path);
                return {{"ok",true},{"available",true},{"difficulty",campaignDifficultyName(saved.battle.settings.difficulty)}};
            } catch (...) {
                return {{"ok",true},{"available",false},{"invalid",true}};
            }
        }
        if(op=="validate-battle"){(void)sceneBattle(request);return {{"ok",true}};}
        if(op=="file-begin"){
            aimCursor(false);
            if(ioPause.active())throw std::runtime_error("PROJECT_IO_BUSY");
            const bool runtimeActive=request.value("runtimeActive",false)&&request.value("generation",0ull)==commands.generation();
            const auto projectToken=transfer.remember(request.at("project"));auto reply=files.begin(std::move(request));reply["projectToken"]=projectToken;const auto id=reply.at("id").get<std::string>();
            // A queued editor pause must survive the IO command drain.
            for(const auto& command:commands.take())if(command.action==HostAction::Pause&&battleStarted)applyBattleCommand(battle,BattleCommand::Pause);
            ioPause.begin(id,commands.generation(),runtimeActive&&battleStarted&&!battle.paused);
            if(battleStarted)applyBattleCommand(battle,BattleCommand::Pause);
            if(!PostMessageW(window,DocumentFiles::message,0,0)){
                files.finish(id);if(ioPause.finish(id,commands.generation(),runtimeActive)&&battleStarted)applyBattleCommand(battle,BattleCommand::Resume);
                throw std::runtime_error("PROJECT_IO_DISPATCH");
            }
            return reply;
        }
        if(op=="file-ui-ready"){
            const auto id=request.at("id").get<std::string>();ioPause.check(id);if(!files.finish(id))return {{"ok",true},{"pending",true}};
            const bool active=request.value("runtimeActive",false)&&request.value("generation",0ull)==commands.generation();
            if(ioPause.finish(id,commands.generation(),active)&&battleStarted)applyBattleCommand(battle,BattleCommand::Resume);return snapshot();
        }
        if(op=="file-poll")return files.poll(request.at("id").get<std::string>());
        if(op=="file-cancel"){files.cancel(request.at("id").get<std::string>());return {{"ok",true}};}
        if(op=="file-accept"){
            const bool accepted=request.at("accepted").get<bool>();files.accept(request.at("id").get<std::string>(),accepted,request.at("generation").get<std::string>());
            if(accepted&&request.value("loaded",false)){ioPause.replaced();battleStarted=false;commands.begin();effects.begin(commands.generation());confirmedRewardKey.clear();parked.reset();campaign.reset();activeBindings={{"meshes",Json::array()},{"stones",Json::array()},{"field",nullptr}};activeEnvironment.reset();if(scene)scene->setBindings(activeBindings);}
            return {{"ok",true}};
        }
        if(op=="window-fullscreen"){
            const bool enabled=request.at("active").get<bool>();
            if(proof||startupCheck)fullscreen=enabled;else setFullscreen(enabled);
            return {{"ok",true},{"active",fullscreen}};
        }
        if(op=="window-close"){aimCursor(false);closing=true;return {{"ok",true}};}
        if(op=="proof-asset"&&proof){const auto name=request.at("name").get<std::string>();if(name!="rig-two-bone.fbx"&&name!="environment-piz.exr")throw std::runtime_error("PROOF_ASSET");return {{"ok",true},{"bytes",base64(readFile(resources/"examples"/name,32ull*1024*1024))}};}
        if(op=="environment-ready"){const auto hash=request.at("hash").get<std::string>();return {{"ok",true},{"ready",assets.environmentReady(hash)||(activeEnvironment&&activeEnvironment->asset.at("metadata").at("sourceSHA256")==hash)||(parked&&parked->environment&&parked->environment->asset.at("metadata").at("sourceSHA256")==hash)}};}
        if(op=="asset-begin")return assets.begin(request);
        if(op=="asset-poll")return assets.poll(request);
        if(op=="asset-cancel"){assets.cancel(request.at("id").get<std::string>());return {{"ok",true}};}
        if(op=="asset-reset"){transfer.reset();assets.reset(request.value("preserveEnvironment",std::string()));if(scene)scene->resetPreview();return {{"ok",true}};}
        if(op=="pixel-init")return initPixels();
        if(op=="graphics-pause"||op=="graphics-recover"){
            aimCursor(false);
            if(ioPause.active())throw std::runtime_error("NATIVE_RECOVERY_BUSY");
            commands.take();if(battleStarted)applyBattleCommand(battle,BattleCommand::Pause);
            if(op=="graphics-recover"){ensureScene();scene->recover();}return snapshot();
        }
        if(op=="scene-render"||op=="scene-close"){ensureScene();const auto output=op=="scene-render"?pixelDestination(request):std::span<std::uint8_t>{};auto reply=scene->editorScene(request,output,[&](const std::string& id){return transfer.image(id);});return op=="scene-render"?finishPixels(std::move(reply),output):reply;}
        if(op=="view-2d"){if(request.contains("generation")&&request.at("generation")!=commands.generation())throw std::runtime_error("BATTLE_VISUAL_STALE");ensureScene();const auto output=pixelDestination(request);auto frame=renderSnapshot(request);auto reply=finishPixels(scene->board2D(frame,request,output),output);if(!request.contains("snapshotRevision"))reply["battleFrame"]=std::move(frame);return reply;}
        if(op=="rig-preview"){auto model=assets.model(request.at("id").get<std::string>());if(request.contains("sourceSHA256")&&request.at("sourceSHA256")!=model->sourceSHA256)throw std::runtime_error("RIG_SOURCE_MISMATCH");ensureScene();const auto output=pixelDestination(request);return finishPixels(scene->rigPreview(std::move(model),request,output),output);}
        if(op=="battle-visual"){
            if(request.at("generation")!=commands.generation()||!battleStarted)throw std::runtime_error("BATTLE_VISUAL_STALE");
            ensureScene();scene->setBindings(request.at("definition"),{},true,request.value("key",std::string{}));return {{"ok",true}};
        }
        if(op=="battle-visual-use"){
            if(request.at("generation")!=commands.generation()||!battleStarted)throw std::runtime_error("BATTLE_VISUAL_STALE");
            const auto key=request.at("key").get<std::string>();if(key.empty()||key.size()>8192)throw std::runtime_error("BATTLE_VISUAL_KEY");
            return {{"ok",true},{"used",scene&&scene->useVisual(key)}};
        }
        if(op=="validate-material"||op=="preview-material"||op=="preview-close"){ensureScene();const auto output=op=="preview-material"?pixelDestination(request):std::span<std::uint8_t>{};return finishPixels(scene->materialCall(request,output),output);}
        if(op=="input-focus"){const bool active=request.at("active").get<bool>();input.focus(active);if(!active)aimCursor(false);return {{"ok",true}};}
        if(op=="aim-pointer"){
            const auto actor=std::find_if(battle.stones.begin(),battle.stones.end(),[&](const StoneState& stone){return stone.id==request.value("actor",0ull)&&stone.team==Team::Player;});
            const bool eligible=battleStarted&&!battle.paused&&battle.phase==BattlePhase::AwaitingAction&&battle.currentTurn==Team::Player&&
                request.value("generation",0ull)==commands.generation()&&actor!=battle.stones.end()&&battle.actionIndex<battle.actionQueue.size()&&battle.actionQueue[battle.actionIndex].stoneId==actor->id;
            const bool active=request.at("active").get<bool>()&&eligible;
            const bool foreground=window&&!IsIconic(window)&&GetAncestor(GetForegroundWindow(),GA_ROOT)==window;
            aimCursor(active&&foreground&&!proof&&!startupCheck);
            const double dx=std::exchange(pointerX,0.);return {{"ok",true},{"active",active&&(foreground||proof)},{"dx",dx}};
        }
        if(op=="center-turn-cursor"){
            const auto frame=snapshot();const auto actor=frame.at("actorId");
            const auto found=std::find_if(frame.at("units").begin(),frame.at("units").end(),[&](const Json& unit){return unit.at("id")==actor&&unit.at("side")=="P";});
            const bool eligible=request.at("generation")==frame.at("generation")&&request.at("actor")==actor&&request.at("round")==frame.at("round")&&request.at("cursor")==frame.at("cursor")&&
                !frame.at("paused").get<bool>()&&(frame.at("phase")=="prepare"||frame.at("phase")=="aim")&&found!=frame.at("units").end();
            if(!eligible||proof||startupCheck||!window||IsIconic(window)||GetAncestor(GetForegroundWindow(),GA_ROOT)!=window)return {{"ok",true},{"eligible",eligible},{"centered",false}};
            RECT rect{};POINT point{};bool centered=false;
            if(GetClientRect(window,&rect)&&rect.right>rect.left&&rect.bottom>rect.top){point={(rect.right+rect.left)/2,(rect.bottom+rect.top)/2};if(ClientToScreen(window,&point))centered=SetCursorPos(point.x,point.y)!=FALSE;}
            return {{"ok",true},{"eligible",true},{"centered",centered}};
        }
        if(op=="input-key"){
            static constexpr const char* keys[]={"Fire","Cancel","Pause","ToggleView","Left","Right","Save","SaveAs","Open","Undo","Redo","FocusRuntime"};
            const auto key=request.at("key").get<std::string>();std::size_t index=0;while(index<std::size(keys)&&key!=keys[index])++index;if(index==std::size(keys))throw std::runtime_error("INPUT_KEY");
            const auto capture=request.value("capture",Json::object());InputCapture c{capture.value("modal",false),capture.value("text",false),capture.value("ime",false),capture.value("gesture",false),capture.value("editor",false),capture.value("runtimeFocused",true)};
            const auto intent=input.key(static_cast<InputKey>(index),request.at("down").get<bool>(),request.value("repeat",false),c);
            static constexpr const char* intents[]={"Fire","Cancel","Pause","ToggleView","AimLeft","AimRight","Save","SaveAs","Open","Undo","Redo","FocusRuntime"};
            return {{"ok",true},{"intent",intent?Json(intents[static_cast<unsigned>(*intent)]):Json(nullptr)}};
        }
        if(op=="input-point"){
            const auto mode=request.at("mode").get<std::string>();const int w=request.at("width").get<int>(),h=request.at("height").get<int>();
            if(w<64||h<64||w>4096||h>4096||std::uint64_t(w)*h>8294400)throw std::runtime_error("INPUT_SIZE");
            std::optional<std::array<double,2>> point;
            if(mode=="2d")point=InputRouter::logicalPoint(request.at("x").get<double>(),request.at("y").get<double>(),w,h);
            else if(mode=="3d")point=scene&&threeD?scene->logicalPoint(request.at("x").get<double>(),request.at("y").get<double>(),w,h):baselineLogicalPoint(request.at("x").get<double>(),request.at("y").get<double>(),w,h);
            else throw std::runtime_error("INPUT_MODE");return {{"ok",true},{"point",point?Json(*point):Json(nullptr)}};
        }
        if(op=="input-command"){
            if(ioPause.active())throw std::runtime_error("INPUT_BLOCKED_IO");
            static constexpr const char* names[]={"Aim","Fire","CancelAim","Pause","Resume"};const auto kind=request.at("kind").get<std::string>();std::size_t action=0;while(action<std::size(names)&&kind!=names[action])++action;if(action==std::size(names))throw std::runtime_error("INPUT_COMMAND");
            HostCommand command{request.at("generation").get<std::uint64_t>(),request.at("id").get<std::uint64_t>(),request.value("actor",std::uint64_t{}),static_cast<HostAction>(action),request.value("angle",0.)};
            if(command.action==HostAction::Fire&&request.contains("snapshotRevision")){
                const auto shown=renderSnapshot(request);
                const auto phase=shown.at("phase").get<std::string>();
                if(shown.at("actorId")!=command.actor||shown.at("first")!="P"||shown.at("paused")==true||
                    (phase!="prepare"&&phase!="aim"))throw std::runtime_error("INPUT_GAUGE_STALE");
                // Use the Host-owned gauge tick so launch applies power error exactly once.
                command.gauge=HostGauge{request.at("snapshotRevision").get<std::uint64_t>(),shown.at("round").get<std::uint64_t>(),
                    shown.at("cursor").get<std::uint64_t>(),shown.at("gauge").at("tick").get<std::size_t>()};
            }
            const auto result=commands.submit(command);if(result!=InputResult::Queued&&result!=InputResult::Duplicate)throw std::runtime_error("INPUT_REJECTED_"+std::to_string(static_cast<unsigned>(result)));
            if(result==InputResult::Queued&&(command.action==HostAction::Pause||command.action==HostAction::Fire))aimCursor(false);
            return {{"ok",true},{"queued",true},{"duplicate",result==InputResult::Duplicate},{"accepted",false},{"id",command.id},{"pending",commands.pending()}};
        }
        if (op == "progress-command") {
            const auto kind = request.at("kind").get<std::string>();
            if (kind != "ConfirmReward" && kind != "NextStage" && kind != "UseActive" && kind != "SwapPriorities" && kind != "ConfirmPriorities") {
                throw std::runtime_error("PROGRESSION_COMMAND");
            }
            const auto& expected = request.at("expected");
            const auto generation = expected.at("generation").get<std::uint64_t>();
            const auto revision = expected.at("revision").get<std::uint64_t>();
            auto frame = snapshot();
            if (generation != frame.at("generation") || revision != frame.at("revision")) {
                frame["accepted"] = false;
                frame["reason"] = "PROGRESSION_STALE";
                return frame;
            }
            const auto& payload = request.at("payload");
            bool accepted = false;
            if(kind=="SwapPriorities"||kind=="ConfirmPriorities"){
                if(!commands.pending()&&battleStarted){
                    if(kind=="SwapPriorities"){
                        const auto id=[&](const char* key){const auto& value=payload.at(key);if(!value.is_number_integer()||value.get<double>()<1||value.get<double>()>9007199254740991.)throw std::runtime_error("ORDER_STONE_ID");return value.get<std::size_t>();};
                        accepted=options.swap(battle,id("fromId"),id("toId"));
                    }
                    else accepted=options.confirm(battle);
                }
            } else if (kind == "ConfirmReward") {
                const auto key = payload.at("key").get<std::string>();
                const auto target = payload.value("targetId", std::uint64_t{});
                if (campaign) {
                    auto next = battle;
                    accepted = confirmBattleReward(next, next.stage, key, static_cast<std::size_t>(target));
                    if (accepted) {
                        auto history = campaign->history;
                        Json record = {{"stage", next.stage}, {"key", key}};
                        if (key.starts_with("clone|") || key.starts_with("material|")) record["targetStoneId"] = target;
                        history.push_back(std::move(record));
                        try {
                            writeCampaignSave(progressPath(), next, history, options.randomPlacement, options.customPriority);
                        } catch (const std::exception& error) {
                            throw std::runtime_error(std::string("CAMPAIGN_SAVE_FAILED: ") + error.what());
                        }
                        campaign->history = std::move(history);
                        campaign->cleared = next.stage;
                        battle = std::move(next);
                    }
                } else {
                    accepted = confirmBattleReward(battle, battle.stage, key, static_cast<std::size_t>(target));
                }
                if (accepted) confirmedRewardKey = key;
            } else if (kind == "UseActive") {
                const auto type = payload.at("type").get<std::string>();
                const auto actor = payload.at("actorId").get<std::size_t>();
                static constexpr const char* names[]{"heal", "push", "resist"};
                std::size_t index = 0;
                while (index < std::size(names) && type != names[index]) ++index;
                if (index == std::size(names)) throw std::runtime_error("ACTIVE_TYPE");
                if (!commands.pending()) accepted = useBattleActive(battle, static_cast<ActiveItem>(index), actor);
                if(accepted)effects.sound(battle,actor,index==0?StoneMaterial::Water:StoneMaterial::Rock,static_cast<double>(battleTicks)*motionStepSeconds);
            } else {
                auto next=battle;
                accepted = nextStage(next);
                if (accepted) {
                    if (campaign) campaign->stageStart = next;
                    battle=std::move(next);options.observe(battle);
                    confirmedRewardKey.clear();
                    commands.begin();
                    battleTicks = 0;
                    tickRemainder = 0.0;
                    input.focus(false);
                    input.focus(true);
                }
            }
            frame = snapshot();
            frame["accepted"] = accepted;
            if (!accepted) frame["reason"] = "PROGRESSION_REJECTED";
            return frame;
        }
        if (op == "begin-game") {
            const auto settings=request.value("settings",Json::object());
            const auto mode=settings.value("mode",std::string("normal"));
            const auto campaignMode=request.value("campaign",std::string{});
            BattleOptions nextOptions{settings.value("randomPlacement",false),settings.value("customPriority",false)};
            BattleState next{};
            std::optional<CampaignSession> nextCampaign;
            if (!campaignMode.empty()) {
                if (mode != "normal" || !request.value("placements",Json::array()).empty()) {
                    throw std::runtime_error("CAMPAIGN_MODE");
                }
                nextCampaign.emplace();
                if (campaignMode == "new") {
                    CampaignSave initial{};
                    initial.battle.stage = 0;
                    const auto difficulty = settings.value("difficulty",std::string("medium"));
                    if (difficulty == "easy") initial.battle.settings.difficulty = Difficulty::Easy;
                    else if (difficulty == "hard") initial.battle.settings.difficulty = Difficulty::Hard;
                    else if (difficulty != "medium") throw std::runtime_error("CAMPAIGN_DIFFICULTY");
                    initial.battle.settings.seed = request.value("seed",defaultBattleSeed);
                    if (!initial.battle.settings.seed) initial.battle.settings.seed = defaultBattleSeed;
                    next = openCampaignStage(std::move(initial),resources);
                } else if (campaignMode == "continue") {
                    auto saved = readCampaignSave(progressPath());
                    nextOptions = {saved.randomPlacement,saved.customPriority};
                    nextCampaign->history = std::move(saved.history);
                    nextCampaign->cleared = saved.battle.stage;
                    next = openCampaignStage(std::move(saved),resources);
                } else {
                    throw std::runtime_error("CAMPAIGN_MODE");
                }
                nextOptions.place(next, {}, next.stage <= 10);
                nextCampaign->stageStart = next;
            } else {
                next = request.contains("settings") || request.contains("placements") ?
                    sceneBattle(request) : baselineBattle(request.value("seed", defaultBattleSeed));
            }
            Json bindings=request.value("sceneBindings",Json{{"meshes",Json::array()},{"stones",Json::array()},{"field",nullptr}});
            std::shared_ptr<const EnvironmentData> fallbackEnvironment;
            if(!bindings.contains("environment")||bindings.at("environment").is_null()){
                if(!defaultEnvironment)defaultEnvironment=std::make_shared<const EnvironmentData>(decodeEnvironment(readFile(resources/"ui/environments/autumn_field_puresky_2k.exr",32ull*1024*1024),"autumn_field_puresky_2k.exr"));
                fallbackEnvironment=defaultEnvironment;
                bindings["environment"]={{"hash",defaultEnvironment->asset.at("metadata").at("sourceSHA256")},{"yaw",0},{"intensity",2},{"rotationMatrix",{1,0,0,0,1,0,0,0,1}}};
            }
            std::optional<ParkedBattle> suspended;if(mode=="material"&&request.value("preserveCurrent",false)&&battleStarted&&activeMode=="normal"){suspended=ParkedBattle{battle,commands.generation(),battleTicks,tickRemainder,confirmedRewardKey,activeBindings,activeEnvironment,presentation,options,campaign};suspended->battle.paused=true;}
            if(!scene&&(!bindings.at("meshes").empty()||!bindings.at("stones").empty()||!bindings.at("field").is_null()||(bindings.contains("environment")&&!bindings.at("environment").is_null())))ensureScene();
            auto environmentData=fallbackEnvironment?fallbackEnvironment:assets.environment(bindings);const auto environmentHash=AssetJobs::hash(bindings);if(!environmentData&&activeEnvironment&&activeEnvironment->asset.at("metadata").at("sourceSHA256")==environmentHash)environmentData=activeEnvironment;if(!environmentData&&parked&&parked->environment&&parked->environment->asset.at("metadata").at("sourceSHA256")==environmentHash)environmentData=parked->environment;if(bindings.contains("environment")&&!bindings.at("environment").is_null()&&!environmentData)throw std::runtime_error("ENVIRONMENT_PREWARM_REQUIRED");if(scene)scene->setBindings(bindings,environmentData);
            activeBindings=bindings;activeEnvironment=environmentData;activeMode=mode;if(suspended)parked=std::move(suspended);else if(mode=="normal")parked.reset();
            options=nextOptions;campaign=std::move(nextCampaign);beginBattle(std::move(next));
        }
        if(op=="activate-game"){
            if(ioPause.active()||!parked||request.at("generation")!=parked->generation)throw std::runtime_error("BATTLE_CHECKPOINT_STALE");
            if(scene)scene->setBindings(parked->bindings,parked->environment);
            auto saved=std::move(*parked);parked.reset();options=saved.options;campaign=std::move(saved.campaign);beginBattle(std::move(saved.battle));battleTicks=saved.ticks;tickRemainder=saved.remainder;confirmedRewardKey=std::move(saved.reward);activeBindings=std::move(saved.bindings);activeEnvironment=std::move(saved.environment);activeMode="normal";presentation=std::move(saved.presentation);presentation.restoreScope(commands.generation());effects.restore(commands.generation(),battle,double(battleTicks)*motionStepSeconds);return snapshot();
        }
        if (op == "restart-round") {
            if (!battleStarted) throw std::runtime_error("BATTLE_RESTART");
            if (campaign) {
                // A new run owns its own stage checkpoint until its first reward is saved.
                auto next = campaign->stageStart;
                if (campaign->cleared == battle.stage) {
                    next = battle;
                    if (!nextStage(next)) throw std::runtime_error("BATTLE_RESTART");
                    campaign->stageStart = next;
                }
                beginBattle(std::move(next));
                options.restart(battle);
                return snapshot();
            }
            if (!restartBattleRound(battle)) throw std::runtime_error("BATTLE_RESTART");
            confirmedRewardKey.clear();
            options.restart(battle);
            presentation.restoreScope(commands.begin());
            effects.restore(commands.generation(),battle,double(battleTicks)*motionStepSeconds);
            return snapshot();
        }
        if (op == "proof-ticks" && proof) {
            const int ticks = request.at("ticks").get<int>();
            if (ticks < 1 || ticks > 600) {
                throw std::runtime_error("PROOF_TICKS");
            }
            advanceBattle(ticks);
            return snapshot();
        }
        if (op == "proof-boss" && proof) {
            campaign.reset();
            auto fixture = baselineBattle();
            std::erase_if(fixture.stones, [](const StoneState& stone) { return stone.team == Team::Enemy; });
            fixture.stage = 9;
            fixture.phase = BattlePhase::Won;
            fixture.rewardSelected = true;
            if (!advanceBattleStage(fixture, 9)) throw std::runtime_error("PROOF_BOSS");
            fixture.playerGrowth.activeCharges[1] = 1;
            if(request.value("launch",false)){
                fixture.actionIndex=1;fixture.currentTurn=Team::Enemy;
                const auto boss=std::find_if(fixture.stones.begin(),fixture.stones.end(),[](const StoneState& s){return s.boss;});
                if(boss==fixture.stones.end()||!launchStone(fixture,boss->id,90,.5,true))throw std::runtime_error("PROOF_BOSS_LAUNCH");
            }
            beginBattle(std::move(fixture));
            return snapshot();
        }
        if (op == "proof-battle" && proof) {
            if (!request.value("keepCampaign",false)) campaign.reset();
            const bool loss = request.value("loss", false);
            const std::vector<StoneSetup> placement{
                {Team::Player, {480, 440}, loss ? 1.0 : 100.0}, {Team::Player, {360, 440}, 100},
                {Team::Player, {600, 440}, 100}, {Team::Enemy, {480, 330}, loss ? 100.0 : 1.0},
            };
            BattleState fixture{};
            if (!startFirstBattle(Team::Enemy, placement, fixture, 123456789)) {
                throw std::runtime_error("PROOF_BATTLE");
            }
            if (loss) {
                // Exercise a last-stone loss through the same AI and collision path.
                fixture.stones.erase(fixture.stones.begin() + 1, fixture.stones.begin() + 3);
            }
            beginBattle(std::move(fixture));
            return snapshot();
        }
        if(op=="initial-state"||op=="begin-game"||op=="snapshot"){++initialCalls;return snapshot();}
        if(op=="view"){
            const auto mode=request.at("mode").get<std::string>();if(mode!="2d"&&mode!="3d")throw std::runtime_error("WEB_VIEW_MODE");
            const int width=request.at("width").get<int>(),height=request.at("height").get<int>();
            if(width<64||height<64||width>4096||height>4096||std::uint64_t(width)*height>8294400)throw std::runtime_error("WEB_VIEW_SIZE");
            ensureScene();
            const auto frame=renderSnapshot(request);const bool next=mode=="3d";std::vector<DisplayStone> stones;stones.reserve(frame.at("units").size());for(const auto& unit:frame.at("units"))stones.push_back({unit.at("x"),unit.at("y"),unit.at("r"),unit.at("side")=="E",unit.at("number"),unit.at("boss")});
            const auto renderStart=std::chrono::steady_clock::now();scene->render(stones,next,width,height,request.value("overlayOnly",false),&frame,request);const auto renderEnd=std::chrono::steady_clock::now();const auto output=pixelDestination(request);
            threeD=next;++renderCalls;
            const auto camera=scene->camera(next,width,height);const auto vp=camera.projection*camera.view,inverse=glm::inverse(vp);
            const auto matrix=[](const glm::mat4& m){return std::vector<float>(glm::value_ptr(m),glm::value_ptr(m)+16);};
            const auto vector=[](const glm::vec3& v){return std::array{v.x,v.y,v.z};};
            Json result={{"ok",true},{"mode",mode},{"width",width},{"height",height},{"generation",frame["generation"]},{"revision",frame["revision"]},{"view",matrix(camera.view)},{"projection",matrix(camera.projection)},{"vp",matrix(vp)},{"invVP",matrix(inverse)},{"eye",vector(camera.eye)},{"right",vector(camera.right)},{"up",vector(camera.up)}};
            const auto transition=request.value("transition",Json());if(!transition.is_null()&&(!transition.is_object()||transition.dump().size()>8192))throw std::runtime_error("NATIVE_TRANSITION_PACKET");result["transition"]=transition;
            const auto readStart=std::chrono::steady_clock::now();
            result["display"]={{"units",frame.at("units")},{"effects",frame.at("effects")},{"effectAges",frame.at("effectAges")},{"actorId",frame.at("actorId")},{"phase",frame.at("phase")},
                {"clock",frame.at("clock")},{"teams",frame.at("progression").at("teams")}};
            result["gaugeReceipt"]={{"generation",frame.at("generation")},{"revision",frame.at("revision")},{"round",frame.at("round")},{"cursor",frame.at("cursor")},{"actor",frame.at("actorId")},{"gauge",frame.at("gauge")}};
            const auto info=scene->displayInfo();result.update(info);const bool bottomUp=request.value("bottomUp",false);result["bottomUp"]=bottomUp;
            if(output.empty()){std::vector<std::uint8_t> rgba(std::size_t(width)*height*4);scene->pixels(rgba,!bottomUp);result["rgba"]=base64(std::string_view(reinterpret_cast<const char*>(rgba.data()),rgba.size()));}
            else if(request.contains("pixelScope"))scene->streamPixels(output,result,request);else{scene->pixels(output,!bottomUp);result["pixelBytes"]=output.size();}
            result["timings"]={{"renderMs",std::chrono::duration<double,std::milli>(renderEnd-renderStart).count()},{"readbackMs",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-readStart).count()},{"gpuMs",info.at("gpuMs")},{"gpuSampleFrame",info.at("gpuSampleFrame")},{"renderFrame",info.at("renderFrame")}};
            return finishPixels(std::move(result),output);
        }
        throw std::runtime_error("WEB_COMMAND_UNSUPPORTED");
    }
    void configure(){
        resize();ComPtr<ICoreWebView2_3> mapping;require(view.As(&mapping),"WEB_HOST_MAPPING");
        require(mapping->SetVirtualHostNameToFolderMapping(L"altang.local",(resources/"ui").c_str(),COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS),"WEB_HOST_FOLDER");
        ComPtr<ICoreWebView2Settings> settings;require(view->get_Settings(&settings),"WEB_SETTINGS");
        require(settings->put_AreDevToolsEnabled(FALSE),"WEB_DEVTOOLS");require(settings->put_AreDefaultContextMenusEnabled(FALSE),"WEB_CONTEXT_MENU");
        require(settings->put_IsStatusBarEnabled(FALSE),"WEB_STATUSBAR");require(settings->put_AreHostObjectsAllowed(TRUE),"WEB_HOST_OBJECTS");
        dispatch.Attach(new Dispatch(this));VARIANT object;VariantInit(&object);object.vt=VT_DISPATCH;object.pdispVal=dispatch.Get();
        require(view->AddHostObjectToScript(L"altang",&object),"WEB_BRIDGE");
        const std::weak_ptr<State> weak=shared_from_this();EventRegistrationToken token{};
        require(view->add_ContainsFullScreenElementChanged(Callback<ICoreWebView2ContainsFullScreenElementChangedEventHandler>([weak](ICoreWebView2* sender,IUnknown*){
            const auto self=weak.lock();if(!self||self->closing)return S_OK;
            try{BOOL enabled{};require(sender->get_ContainsFullScreenElement(&enabled),"WEB_FULLSCREEN_STATE");if(enabled)require(sender->ExecuteScript(L"document.exitFullscreen()",nullptr),"WEB_DOM_FULLSCREEN_EXIT");}catch(const std::exception& e){self->fail(e);}return S_OK;
        }).Get(),&token),"WEB_FULLSCREEN_EVENT");
        require(view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>([weak](ICoreWebView2*,ICoreWebView2NavigationStartingEventArgs* args){
            const auto self=weak.lock();if(!self)return S_OK;LPWSTR uri{};
            if(FAILED(args->get_Uri(&uri)))return E_FAIL;const bool allowed=std::wstring_view(uri)==page;CoTaskMemFree(uri);if(!allowed)args->put_Cancel(TRUE);return S_OK;
        }).Get(),&token),"WEB_NAVIGATION");
        require(view->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>([weak](ICoreWebView2*,ICoreWebView2NavigationCompletedEventArgs* args){
            const auto self=weak.lock();if(!self||self->closing||self->ready)return S_OK;
            try{BOOL success{};require(args->get_IsSuccess(&success),"WEB_NAVIGATION_STATUS");if(!success){COREWEBVIEW2_WEB_ERROR_STATUS status{};require(args->get_WebErrorStatus(&status),"WEB_NAVIGATION_ERROR");throw std::runtime_error("WEB_NAVIGATION_FAILED_"+std::to_string(static_cast<int>(status)));}}catch(const std::exception& e){self->fail(e);}return S_OK;
        }).Get(),&token),"WEB_NAVIGATION_COMPLETED");
        require(view->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>([](ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs* args){return args->put_Handled(TRUE);}).Get(),&token),"WEB_NEW_WINDOW");
        require(view->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>([weak](ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs* args){
            const auto self=weak.lock();if(!self)return S_OK;
            try{
                LPWSTR origin{};require(args->get_Source(&origin),"WEB_MESSAGE_ORIGIN");const bool allowed=std::wstring_view(origin)==page;CoTaskMemFree(origin);if(!allowed)return S_OK;
                LPWSTR raw{};require(args->get_WebMessageAsJson(&raw),"WEB_MESSAGE_JSON");const auto text=utf8(raw);CoTaskMemFree(raw);const auto message=parseJson(text,65536);
                const auto kind=message.value("kind",std::string());
                if(kind=="startup-ready"){
                    if(self->ready)return S_OK;
                    self->ready=true;
                    // Shared pixels are optional and cannot be requested before the bridge is ready.
                    self->initPixels();
                    require(self->controller->put_IsVisible(TRUE),"WEB_VISIBLE");if(!self->proof&&!self->startupCheck)ShowWindow(self->window,SW_SHOW);
                    require(self->view->ExecuteScript(L"NativeStartMenu.onHostReady()",nullptr),"WEB_CAMPAIGN_UI_READY");
                    if(self->startupCheck){
                        constexpr auto script=LR"JS((()=>{try{
                            startNormal();renderGame();
                            if(!game?.nativeBaseline||!game.nativeConnected||!game.s.units.length)throw Error('Native game startup failed');
                            const frame=nativeFrame(64,64,'3d');
                            if(frame.pixels.length!==64*64*4)throw Error('Native first frame missing');
                            if(__nativeErrors.length)throw Error(__nativeErrors.join(' | '));
                            chrome.webview.postMessage({kind:'startup-checked',ok:true});
                        }catch(error){chrome.webview.postMessage({kind:'startup-checked',ok:false,error:String(error.stack||error.message||error)});}})())JS";
                        require(self->view->ExecuteScript(script,nullptr),"WEB_STARTUP_CHECK");
                    }else if(self->proof){const auto script=readFile(self->resources/"ui/native-proof.js")+"\nglobalThis.runNativeProof().catch(e=>chrome.webview.postMessage({kind:'proof',ok:false,error:String(e.message||e)}))";require(self->view->ExecuteScript(wide(script).c_str(),nullptr),"WEB_PROOF_START");}
                }else if(kind=="proof-step"&&self->proof){std::cout<<"Proof step: "<<message.value("step",std::string())<<std::endl;}else if(kind=="startup-failed"){self->error=message.value("error",std::string("WEB_STARTUP"));self->closing=true;}
                else if(kind=="startup-checked"&&self->startupCheck){
                    self->passed=self->ready&&message.value("ok",false)&&self->renderCalls>0;
                    if(!self->passed)self->error=message.value("error",std::string("WEB_STARTUP_CHECK"));self->closing=true;
                }
                else if(kind=="proof"&&self->proof){
                    self->passed=message.value("ok",false)&&self->initialCalls>0&&self->renderCalls>=2;
                    if(!self->passed)self->error=message.value("error",std::string("WEB_PROOF"));self->closing=true;
                }
            }catch(const std::exception& e){self->fail(e);}return S_OK;
        }).Get(),&token),"WEB_MESSAGES");
        require(view->Navigate(page),"WEB_NAVIGATE");
    }
};

HRESULT Dispatch::Invoke(DISPID id,REFIID,LCID,WORD flags,DISPPARAMS* args,VARIANT* result,EXCEPINFO*,UINT*){
    if(id!=1||!(flags&DISPATCH_METHOD))return DISP_E_MEMBERNOTFOUND;
    if(!args||args->cArgs!=1||args->rgvarg[0].vt!=VT_BSTR||!result)return DISP_E_TYPEMISMATCH;
    Json reply;
    try{
        const auto text=args->rgvarg[0].bstrVal;const auto length=SysStringLen(text);if(length>packageLimit)throw std::runtime_error("WEB_REQUEST_LIMIT");
        reply=state_->call(parseJson(utf8(std::wstring_view(text,length)),packageLimit));
    }catch(const std::exception& e){reply={{"ok",false},{"error",e.what()}};}
    const auto memory=renderStats();const auto peak=renderPeaks();
    reply["renderMemory"]={{"gameBytes",memory.gameBytes},{"editorBytes",memory.editorBytes},{"gpuBytes",memory.gpuBytes},
        {"gameBudget",gameRenderReserveBytes},{"editorBudget",editorGpuBudgetBytes},{"peakBytes",peak.total}};
    const auto encoded=wide(reply.dump());VariantInit(result);result->vt=VT_BSTR;result->bstrVal=SysAllocStringLen(encoded.data(),UINT(encoded.size()));return result->bstrVal?S_OK:E_OUTOFMEMORY;
}
LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM w,LPARAM l){
    auto* state=reinterpret_cast<State*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_NCCREATE){state=static_cast<State*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(state));}
    if(state){
        if(message==WM_APP+73){state->boundsPending=false;try{state->resize();}catch(const std::exception& e){state->fail(e);}return 0;}
        if(message==WM_ACTIVATEAPP&&!w)state->aimCursor(false);
        if(message==WM_INPUT&&state->aimPointer){RAWINPUT raw{};UINT size=sizeof(raw);if(GetRawInputData(reinterpret_cast<HRAWINPUT>(l),RID_INPUT,&raw,&size,sizeof(RAWINPUTHEADER))!=UINT(-1)&&raw.header.dwType==RIM_TYPEMOUSE&&!(raw.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE))state->pointerX+=raw.data.mouse.lLastX;}
        if(message==DocumentFiles::message){state->files.choose(window,state->proof,state->resources);return 0;}
        if(message==WM_CLOSE){if(!state->proof&&state->ready){state->view->ExecuteScript(L"NativeIO.close()",nullptr);return 0;}state->closing=true;return 0;}
        if(message==WM_SIZE||message==WM_MOVE){try{state->scheduleBounds();}catch(const std::exception& e){state->fail(e);}return 0;}
        if(message==WM_DPICHANGED){try{if(state->fullscreen)state->fitFullscreen();else{const auto& r=*reinterpret_cast<const RECT*>(l);if(!SetWindowPos(window,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE))throw std::runtime_error("WEB_DPI_SIZE");}state->scheduleBounds();}catch(const std::exception& e){state->fail(e);}return 0;}
    }
    return DefWindowProcW(window,message,w,l);
}
}

int runWebPlayer(bool proof,bool startupCheck){
    require(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED),"WEB_COM");struct ComScope{~ComScope(){CoUninitialize();}}com;
    LPWSTR version{};const auto runtime=GetAvailableCoreWebView2BrowserVersionString(nullptr,&version);if(version)CoTaskMemFree(version);
    if(FAILED(runtime))throw std::runtime_error("Microsoft Edge WebView2 Runtime is required.");
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    auto state=std::make_shared<State>();state->proof=proof;state->startupCheck=startupCheck;
    WNDCLASSW type{};type.hInstance=GetModuleHandleW(nullptr);type.lpszClassName=L"ALTANGWebPlayer";type.lpfnWndProc=procedure;type.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if(!RegisterClassW(&type)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("WEB_WINDOW_CLASS");
    const auto dpi=GetDpiForSystem();RECT rect{0,0,MulDiv(1280,dpi,96),MulDiv(720,dpi,96)};
    if(!AdjustWindowRectExForDpi(&rect,WS_OVERLAPPEDWINDOW,FALSE,0,dpi))throw std::runtime_error("WEB_WINDOW_SIZE");
    state->window=CreateWindowExW(0,type.lpszClassName,L"ALTANG",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,type.hInstance,state.get());
    if(!state->window)throw std::runtime_error("WEB_WINDOW");
    struct WindowScope{std::shared_ptr<State> state;~WindowScope(){state->aimCursor(false);state->closing=true;if(state->controller)state->controller->Close();state->view.Reset();state->controller.Reset();state->dispatch.Reset();state->environment.Reset();state->scene.reset();state->device.reset();state->glWindow.reset();DestroyWindow(state->window);}}scope{state};
    wchar_t local[32768];const DWORD count=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);if(!count||count>=32768)throw std::runtime_error("WEB_CACHE_PATH");
    bool amdDisplay=false;for(DWORD i=0;;++i){DISPLAY_DEVICEW display{};display.cb=sizeof(display);if(!EnumDisplayDevicesW(nullptr,i,&display,0))break;if((display.StateFlags&DISPLAY_DEVICE_ACTIVE)&&std::wstring(display.DeviceID).find(L"VEN_1002")!=std::wstring::npos)amdDisplay=true;}
    auto options=Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>();
    // Keep GPU rendering while avoiding the stale AMD fullscreen cursor plane.
    if(amdDisplay){require(options->put_AdditionalBrowserArguments(L"--disable-direct-composition"),"WEB_CURSOR_COMPAT");std::cout<<"Web UI cursor compatibility: composed presentation (AMD).\n";}
    auto cache=startupCheck?std::filesystem::temp_directory_path()/L"ALTANG-startup-check":proof?std::filesystem::temp_directory_path()/L"ALTANG-stage16a-proof":std::filesystem::path(local)/L"ALTANG/WebPlayer";
    const std::weak_ptr<State> weak=state;
    require(CreateCoreWebView2EnvironmentWithOptions(nullptr,cache.c_str(),options.Get(),Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>([weak](HRESULT result,ICoreWebView2Environment* environment){
        const auto self=weak.lock();if(!self||self->closing)return S_OK;
        try{
            if(result==HRESULT_FROM_WIN32(ERROR_INVALID_STATE))throw std::runtime_error("다른 ALTANG 실행을 모두 종료한 뒤 다시 실행하세요. WebView2 사용자 캐시의 실행 옵션이 다릅니다.");require(result,"WEB_ENVIRONMENT");self->environment=environment;
            require(environment->CreateCoreWebView2Controller(self->window,Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>([weak](HRESULT hr,ICoreWebView2Controller* controller){
                const auto host=weak.lock();if(!host||host->closing)return S_OK;
                try{require(hr,"WEB_CONTROLLER");host->controller=controller;require(controller->get_CoreWebView2(&host->view),"WEB_VIEW");host->configure();}catch(const std::exception& e){host->fail(e);}return S_OK;
            }).Get()),"WEB_CONTROLLER_START");
        }catch(const std::exception& e){self->fail(e);}return S_OK;
    }).Get()),"WEB_ENVIRONMENT_START");
    const auto start=std::chrono::steady_clock::now();
    auto previous = start;
    while(!state->closing){
        MSG message{};while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){if(message.message==WM_QUIT){state->closing=true;break;}TranslateMessage(&message);DispatchMessageW(&message);}
        const auto now = std::chrono::steady_clock::now();
        if (!state->closing) {
            state->advanceClock(std::chrono::duration<double>(now - previous).count());
        }
        previous = now;
        if((!state->ready||proof||startupCheck)&&now-start>std::chrono::seconds(60)){state->error="WEB_STARTUP_TIMEOUT";state->closing=true;}
        if(!state->closing)MsgWaitForMultipleObjectsEx(0,nullptr,16,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    }
    if(!state->error.empty())throw std::runtime_error(state->error);
    if(startupCheck){if(!state->passed)throw std::runtime_error("WEB_STARTUP_CHECK");std::cout<<"Startup passed: Web UI, native game and OpenGL first frame.\n";}
    if(proof){if(!state->passed)throw std::runtime_error("WEB_PROOF");std::cout<<"Web UI passed: keyboard and pointer commands, native battle, AI, result and HUD.\n";}
    return 0;
}
}
