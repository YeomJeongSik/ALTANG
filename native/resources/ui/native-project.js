'use strict';
const NativeIO={
  pending:null,savedSnapshot:editorDB.snapshot,savedRecovery:null,
  capture(){
    if(globalThis.NativeRecovery&&(NativeRecovery.failed||renderer3D?.lost||NativeRecovery.hasDrafts())){
      editorDB.validate(editorDB.snapshot);const recoveryDrafts=NativeRecovery.capture();return {snapshot:editorDB.snapshot,baseSnapshot:editorDB.snapshot,recoveryDrafts,recoverySignature:EditorContractCore.canonical(recoveryDrafts)};
    }
    prepareProjectExport();const values=acceptedSettings();let settings=null;
    if(EditorContractCore.canonical(values)!==EditorContractCore.canonical(editorDB.initialSettings)){
      settings=prepareAcceptedSettings($('start-mode').value);
      if(!settings)throw Error($('setup-error').textContent||'설정 입력을 확인하세요.');
    }
    return {snapshot:settings?.cpu.after||editorDB.snapshot,baseSnapshot:editorDB.snapshot,settings,
      settingsKey:EditorContractCore.canonical(values)};
  },
  dirty(){
    try{if(editorDB.snapshot===this.savedSnapshot&&this.savedRecovery&&globalThis.NativeRecovery&&EditorContractCore.canonical(NativeRecovery.capture())===this.savedRecovery)return false;return editorDB.snapshot!==this.savedSnapshot||EditorContractCore.canonical(acceptedSettings())!==EditorContractCore.canonical(editorDB.initialSettings)||!!globalThis.NativeRecovery?.hasDrafts();}
    catch{return true;}
  },
  runtimeActive(effects=effectsSuspended){return activeTab===3&&!document.hidden&&!showSetup&&activeEditor==='none'&&!SceneWorkspace.enabled&&!effects&&!editorPauseHeld&&!globalThis.NativeRecovery?.failed&&!renderer3D?.lost;},
  async begin(action,options={}){
    if(this.pending||editorIO.busy)return {busy:true};let pending;
    try{
      if(SceneWorkspace.importBusy)throw Error('가져오기 완료 또는 취소 후 진행하세요.');
      const captured=action==='open'?{snapshot:editorDB.snapshot}:this.capture();
      if(action==='open'&&!options.proofCase&&this.dirty()&&!window.confirm('현재 편집을 바꾸고 다른 프로젝트를 열까요?'))return {cancelled:true};
      pending={...captured,scope:NativeAssets.scope(),oldGame:game,nativeGeneration:game?.nativeGeneration,effects:effectsSuspended,runtimeActive:this.runtimeActive()};this.pending=pending;
      effectsSuspended=true;editorIO.busy=true;projectStatus(action==='open'?'Native 프로젝트 읽는 중':'Native 프로젝트 저장 중');
      NativeBattleAudio.sync(game);
      const started=NativeHost.call({...options,op:'file-begin',action,project:pending.snapshot,recoveryDrafts:pending.recoveryDrafts||null,scope:pending.scope,generation:pending.nativeGeneration||0,runtimeActive:pending.runtimeActive});pending.id=started.id;
      const result=await new Promise((resolve,reject)=>{
        const poll=()=>{if(this.pending!==pending)return reject(Error('PROJECT_IO_STALE'));try{const result=NativeHost.call({op:'file-poll',id:pending.id});if(result.pending){pending.timer=setTimeout(poll,20);return;}resolve(result);}catch(error){reject(error);}};pending.timer=setTimeout(poll,0);
      });
      if(result.cancelled){projectStatus('작업 취소 · 기존 문서와 경기 유지');return result;}
      if(result.loaded){
        result.recoveryDrafts=NativeRecovery.normalize(result.recoveryDrafts,result.project);
        NativeRecovery.validate(result.recoveryDrafts,result.project);
        const now=NativeAssets.scope();if(now.generation!==pending.scope.generation||now.revision!==pending.scope.revision)throw Error('PROJECT_IO_STALE');
        editorIO.busy=false;pending.loading=true;const accepted=await loadProjectCandidate(result.project,{preserveBackground:false});
        NativeHost.call({op:'file-accept',id:pending.id,accepted,loaded:true,generation:String(editorDB.generation)});
        if(!accepted)throw Error('프로젝트 준비 실패 · 기존 문서 유지');
        NativeAssets.reset(editorDB.snapshot);NativeSceneGameBindings.reset();NativeRecovery.recoveredControls={};this.savedRecovery=null;
        if(result.recoveryDrafts){NativeRecovery.restore(result.recoveryDrafts);this.savedRecovery=EditorContractCore.canonical(NativeRecovery.capture());}
        let environmentWarning='';const restored=editorDB.snapshot;editorIO.busy=true;
        try{await NativeAssets.warmEnvironment(restored,()=>{if(this.pending!==pending||editorDB.snapshot!==restored)throw Error('PROJECT_IO_STALE');});}catch(error){environmentWarning=' · 환경 준비 보류: '+error.message;}
        this.savedSnapshot=restored;projectStatus('Native 프로젝트 복원 완료'+(result.recoveryDrafts?' · 미적용 입력 복원 · 적용/취소 후 Play':'')+' · 전투와 Undo 제외'+environmentWarning);return {loaded:true};
      }
      const current=NativeAssets.scope(),sameDocument=current.generation===pending.scope.generation;
      NativeHost.call({op:'file-accept',id:pending.id,accepted:sameDocument,loaded:false,generation:current.generation});
      let warning='';
      if(result.saved&&sameDocument){
        this.savedSnapshot=pending.snapshot;
        this.savedRecovery=pending.recoverySignature||null;if(pending.recoveryDrafts)warning=' · 검증된 문서와 미적용 입력 보존';
        let sameSettings=false;try{sameSettings=pending.settingsKey===EditorContractCore.canonical(acceptedSettings());}catch{}
        if(pending.settings&&editorDB.snapshot===pending.baseSnapshot&&
           sameSettings&&
           pending.settings.cpu.modeRevision===editorDB.modeRevision){
          try{commitAcceptedSettings(pending.settings);pending.settings=null;settingsBackup=null;this.savedSnapshot=editorDB.snapshot;}
          catch{warning=' · 저장 후 현재 설정 적용은 보류됨';}
        }else if(pending.settings)warning=' · 이후 편집은 미저장 상태로 유지';
      }
      projectStatus('Native 프로젝트 저장 완료 · 요청 시점 문서 · 진행 전투/Undo 제외'+warning);return result;
    }catch(error){projectStatus('프로젝트 작업 실패 · '+error.message);return {error:error.message};}
    finally{
      if(pending?.timer)clearTimeout(pending.timer);
      try{
        if(pending?.settings)cancelAcceptedSettings(pending.settings);
        const same=pending&&pending.oldGame===game&&game?.nativeBaseline&&pending.nativeGeneration===game.nativeGeneration;
        const sameDocument=pending?.scope.generation===NativeAssets.scope().generation;
        if(pending?.id){let frame;
          do{frame=NativeHost.call({op:'file-ui-ready',id:pending.id,generation:same?game.nativeGeneration:0,runtimeActive:!!same&&sameDocument&&pending.runtimeActive&&this.runtimeActive(pending.effects)});
            if(frame.pending)await new Promise(resolve=>setTimeout(resolve,20));
          }while(frame.pending);
          if(same)game.applyNativeFrame(frame,{force:true});
        }
        if(sameDocument)effectsSuspended=pending.effects;
      }catch(error){projectStatus('프로젝트 정리 실패 · '+error.message);}
      finally{if(this.pending===pending)this.pending=null;editorIO.busy=false;NativeBattleAudio.sync(game);lastFrame=null;projectStatus(editorIO.status);}
    }
  },
  cancel(){const pending=this.pending;if(!pending)return false;if(pending.loading)cancelProjectLoad();NativeHost.call({op:'file-cancel',id:pending.id});return true;},
  close(){
    if(this.pending){this.cancel();projectStatus('작업 취소가 끝난 뒤 창을 닫으세요.');return false;}
    if(this.dirty()&&!window.confirm('저장하지 않은 편집을 버리고 종료할까요?'))return false;
    NativeHost.call({op:'window-close'});return true;
  }
};
document.addEventListener('click',event=>{
  const button=event.target.closest?.('[data-project-action]');if(!button)return;const action=button.dataset.projectAction;
  if(action==='portability')return;event.preventDefault();event.stopImmediatePropagation();
  if(action==='cancel'){if(!NativeIO.cancel())cancelProjectLoad();return;}NativeIO.begin(action==='load'?'open':'save');
},true);
addEventListener('keydown',event=>{
  if(event.altKey||!event.ctrlKey&&!event.metaKey||editorTextTarget(event.target))return;const key=event.key.toLowerCase();if(!['s','o'].includes(key))return;
  event.preventDefault();event.stopImmediatePropagation();
  if(!['Save','SaveAs','Open'].includes(event.nativeInputIntent))return;
  NativeIO.begin(event.nativeInputIntent==='Open'?'open':event.nativeInputIntent==='SaveAs'?'saveAs':'save');
},true);
addEventListener('DOMContentLoaded',()=>{
  for(const button of document.querySelectorAll('[data-project-action]')){
    const action=button.dataset.projectAction;if(!['load','save'].includes(action))continue;
    const label=action==='save'?'Native 프로젝트 저장 (.altang)':'Native 프로젝트 불러오기 (.altang · .json)';
    button.title=label;button.setAttribute('aria-label',label);button.dataset.actionHelp=label;
  }
});
