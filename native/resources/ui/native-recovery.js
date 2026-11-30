'use strict';
const NativeRecovery=globalThis.NativeRecovery={
  failed:false,busy:false,pendingRestore:null,recoveredControls:{},
  stores:()=>['forms','objectForms','settingsForms','configurationForms'],
  normalize(drafts,project){
    if(drafts==null||drafts.bindings!==undefined)return drafts;
    const scene=drafts.scene||{selected:[],visualRole:'defaultStone',stores:this.stores().map(()=>[])};
    if(!Array.isArray(scene.stores)||scene.stores.length!==this.stores().length||scene.stores.some(rows=>!Array.isArray(rows)||rows.length>10000))throw Error('UI_RECOVERY_SCENE');
    return {...drafts,scene:{...scene,stores:scene.stores.map((rows,index)=>rows.map(row=>({...row,base:row.base||EditorContractCore.contentHash('scene-'+SceneWorkspace[this.stores()[index]].kind,'1',SceneWorkspace[this.stores()[index]].read(project,row.id))})))},bindings:{pending:[],batch:false,stale:false}};
  },
  hasDrafts(){return !!(codeEditor.dirty||GameCodeEditor.pending||SceneWorkspace.pendingInputs||NativeSceneGameBindings.pending.length||$('node-comments').dataset.dirty==='true'||Object.keys(this.recoveredControls).length);},
  capture(){
    const controls={...this.recoveredControls};
    for(const field of document.querySelectorAll('input[id],select[id],textarea[id]')){
      if(field.readOnly||['file','button','submit','reset','hidden'].includes(field.type))continue;
      controls[field.id]={value:field.value};if(['checkbox','radio'].includes(field.type))controls[field.id].checked=field.checked;
    }
    const scene={selected:SceneWorkspace.selected.slice(),visualRole:SceneWorkspace.recoveryVisualRole?.()||'defaultStone',stores:this.stores().map(name=>[...SceneWorkspace[name].records].filter(([,row])=>row.dirty).map(([id,row])=>({id,text:row.text,base:row.base})))};
    const drafts={version:1,controls,scene,gameCode:GameCodeEditor.captureRecovery?.()||null,editor:{masterId:editorMasterId,sourceTarget:codeEditor.target,sourceDirty:!!codeEditor.dirty,commentMaster:$('node-comments').dataset.masterId||'',commentDirty:$('node-comments').dataset.dirty==='true'},
      bindings:{pending:EditorContractCore.clone(NativeSceneGameBindings.pending),batch:!!NativeSceneGameBindings.batch,stale:!!NativeSceneGameBindings.pending.length&&NativeSceneGameBindings.pendingSource!==editorDB.snapshot}};
    this.validate(drafts,editorDB.snapshot);return drafts;
  },
  validate(drafts,project){
    if(drafts==null)return;
    const object=value=>value&&typeof value==='object'&&!Array.isArray(value),fail=()=>{throw Error('UI_RECOVERY_DRAFTS');};
    if(!object(drafts)||drafts.version!==1||!object(drafts.controls)||!object(drafts.editor)||!object(drafts.scene)||!Array.isArray(drafts.scene.stores)||drafts.scene.stores.length!==this.stores().length||!object(drafts.bindings)||![...VisualDescriptor.ROLES,'field'].includes(drafts.scene.visualRole))fail();
    GameCodeEditor.validateRecovery?.(drafts.gameCode,project);
    const editor=drafts.editor;
    if(!project.masterMaterials.some(m=>m.id===editor.masterId)||![null,'webgl2-es300','opengl33-glsl330'].includes(editor.sourceTarget)||typeof editor.sourceDirty!=='boolean'||typeof editor.commentDirty!=='boolean'||typeof editor.commentMaster!=='string'||editor.commentDirty&&!project.masterMaterials.some(m=>m.id===editor.commentMaster))fail();
    let bytes=0,sceneBytes=0;const text=value=>{if(typeof value!=='string')fail();const length=new TextEncoder().encode(value).length;if(length>1048576)fail();bytes+=length;};
    const controls=Object.entries(drafts.controls);if(controls.length>8192)fail();
    for(const [id,value]of controls){if(!id||id.length>256||['__proto__','constructor','prototype'].includes(id)||!object(value)||'checked'in value&&typeof value.checked!=='boolean')fail();text(value.value);}
    const ids=new Set(project.sceneObjects.map(o=>o.id));if(!Array.isArray(drafts.scene.selected)||drafts.scene.selected.length>10000||drafts.scene.selected.some(id=>!ids.has(id)))fail();
    for(const [index,name]of this.stores().entries()){
      const rows=drafts.scene.stores[index];if(!Array.isArray(rows)||rows.length>10000||new Set(rows.map(row=>row?.id)).size!==rows.length)fail();
      let formBytes=0;for(const row of rows){if(!object(row)||typeof row.id!=='string'||row.id.length>256||typeof row.base!=='string'||!/^[a-f0-9]{64}$/.test(row.base))fail();const before=bytes;text(row.text);formBytes+=bytes-before;SceneWorkspace[name].read(project,row.id);}
      sceneBytes+=formBytes;if(sceneBytes>8388608)fail();
    }
    if(bytes>16777216||typeof drafts.bindings.stale!=='boolean'||typeof drafts.bindings.batch!=='boolean'||!Array.isArray(drafts.bindings.pending)||drafts.bindings.pending.length>128)fail();
    for(const row of drafts.bindings.pending){
      if(!object(row)||!['field-bind','field-unbind','stone-bind','stone-position-bind','stone-unbind','clear'].includes(row.operation)||row.objectId!==undefined&&(typeof row.objectId!=='string'||row.objectId.length>128)||row.side!==undefined&&!['P','E'].includes(row.side)||row.number!==undefined&&(!Number.isInteger(row.number)||row.number<1||row.number>10))fail();
      if(row.operation.startsWith('stone-')&&(!['P','E'].includes(row.side)||!Number.isInteger(row.number)||row.number<1||row.number>10))fail();
      if(row.operation.endsWith('-bind')&&(typeof row.objectId!=='string'||!row.objectId||!drafts.bindings.stale&&!ids.has(row.objectId)))fail();
    }
  },
  restore(drafts){
    this.validate(drafts,editorDB.snapshot);this.pendingRestore=EditorContractCore.clone(drafts);
    editorMasterId=drafts.editor.masterId;codeEditor.dirty=false;codeEditor.signature='';syncEditorDatabaseUI();
    const project=editorDB.snapshot;
    for(const name of this.stores())SceneWorkspace[name].session(editorDB.generation);
    for(const [index,name]of this.stores().entries()){
      const store=SceneWorkspace[name];store.session(editorDB.generation);const rows=drafts.scene.stores[index];store.writeMany(project,rows.map(({id,text})=>({id,text})));
      for(const row of rows){const restored=store.records.get(row.id);restored.base=row.base;if(restored.base!==EditorContractCore.contentHash('scene-'+store.kind,'1',store.read(project,row.id)))restored.source=-1;}
    }
    SceneWorkspace.selected=drafts.scene.selected.slice();SceneWorkspace.recoveryVisualRole?.(drafts.scene.visualRole);NativeSceneGameBindings.uiProject=project.projectId;NativeSceneGameBindings.uiLevel=project.extensions?.alkkagiEditor?.finder?.activeLevelId;
    NativeSceneGameBindings.pending=EditorContractCore.clone(drafts.bindings.pending);NativeSceneGameBindings.batch=drafts.bindings.batch;NativeSceneGameBindings.pendingSource=drafts.bindings.stale?null:project;
    GameCodeEditor.restoreRecovery?.(drafts.gameCode);
    this.recoveredControls=EditorContractCore.clone(drafts.controls);this.applyControls();
    codeEditor.id=editorMasterId;codeEditor.target=drafts.editor.sourceTarget;codeEditor.dirty=drafts.editor.sourceDirty;codeEditor.due=0;
    $('node-comments').dataset.masterId=drafts.editor.commentMaster;if(drafts.editor.commentDirty)$('node-comments').dataset.dirty='true';else delete $('node-comments').dataset.dirty;
    graphEditor.commentDue=0;settingsBackup=null;SceneWorkspace.revision=-1;this.pendingRestore=null;syncApplyNotice();
  },
  applyControls(){
    for(const [id,value]of Object.entries(this.recoveredControls)){
      const field=document.getElementById(id);if(!field||!['INPUT','SELECT','TEXTAREA'].includes(field.tagName)||field.readOnly||['file','button','submit','reset','hidden'].includes(field.type))continue;
      field.value=value.value;if('checked'in value)field.checked=value.checked;delete this.recoveredControls[id];
    }
    if(typeof NativeModes!=='undefined')NativeModes.sync();
  },
  rebuild(){
    if(this.busy||NativeIO.pending||editorIO.busy||SceneWorkspace.importBusy)throw Error('NATIVE_RECOVERY_BUSY');this.busy=true;
    try{
      const frame=NativeHost.call({op:'graphics-recover'});if(game?.nativeBaseline&&frame.generation===game.nativeGeneration)game.applyNativeFrame(frame,{force:true});
      NativeBattleVisual.key='';NativeBattleVisual.current=null;NativeSceneStart.key='';NativeSceneStart.frame=NativeSceneStart.visual=null;NativeUI.game=null;if(typeof NativeBoard!=='undefined')NativeBoard.rejected='';NativeSceneStart.overlaySuppressed=false;
      if(renderer3D){NativeScene.release(renderer3D);NativeScene.failures.delete(renderer3D);renderer3D.nativeKey='';renderer3D.nativeFrame=renderer3D.nativeUploadedFrame=null;renderer3D.nativeSize='';}
      this.failed=false;boardDirty=true;renderSnap=true;lastFrame=null;projectStatus('그래픽 자원 복구 완료 · 전투 일시정지 유지');return frame;
    }catch(error){this.failed=true;projectStatus('그래픽 복구 실패 · 프로젝트 저장으로 미적용 입력 보존 가능 · '+error.message);throw error;}
    finally{this.busy=false;}
  }
};
addEventListener('DOMContentLoaded',()=>{
  new MutationObserver(()=>{if(Object.keys(NativeRecovery.recoveredControls).length)NativeRecovery.applyControls();}).observe($('play-screen'),{subtree:true,childList:true});
  canvas3D.addEventListener('webglcontextlost',()=>{NativeRecovery.failed=true;try{const frame=NativeHost.call({op:'graphics-pause'});if(game?.nativeBaseline&&frame.generation===game.nativeGeneration)game.applyNativeFrame(frame,{force:true});}catch{}});
  canvas3D.addEventListener('webglcontextrestored',()=>{const retry=()=>{if(NativeIO.pending||editorIO.busy||SceneWorkspace.importBusy){setTimeout(retry,100);return;}try{NativeRecovery.rebuild();}catch{}};queueMicrotask(retry);});
});
