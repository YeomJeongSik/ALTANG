'use strict';
const NativeInput={
  composing:false,keys:new Map(),sequence:0,
  key(event){
    if(!event.altKey&&(event.ctrlKey||event.metaKey)){
      const key=event.key.toLowerCase();if(key==='s')return event.shiftKey?'SaveAs':'Save';if(key==='o')return 'Open';if(key==='z')return event.shiftKey?'Redo':'Undo';if(key==='y')return 'Redo';
    }
    return {Space:'Fire',Escape:'Cancel',KeyP:'Pause',Tab:'ToggleView',ArrowLeft:'Left',ArrowRight:'Right',F6:'FocusRuntime'}[event.code];
  },
  capture(event){
    const target=event.target||document.activeElement;
    return {modal:!!(focusedDialog||editorIO.busy||document.body.inert),
      text:editorTextTarget(target)||!['Save','SaveAs','Open'].includes(this.key(event))&&target!==$('fire')&&['BUTTON','A','SUMMARY'].includes(target?.tagName),
      ime:this.composing||event.isComposing||event.keyCode===229,
      gesture:!!(editorColumnDrag||editorPreview.drag||graphEditor.gesture||materialEditor.gesture),
      editor:showSetup||activeEditor!=='none'||!!window.SceneWorkspace?.enabled,
      runtimeFocused:activeTab===3&&!document.hidden};
  },
  focus(active){const wasCharging=!!this.charge;this.keys.clear();if(!active){this.charge=null;this.aimMotion=null;this.warp=null;this.rawActive=false;canvas.classList.remove('native-aiming');$('aim-reticle').hidden=true;}NativeHost.call({op:'input-focus',active});if(wasCharging&&!active)renderGame();},
  aimOwner(){return !!(game?.nativeBaseline&&canLockAim()&&!this.layoutPending&&!this.userReleased&&!NativeIO.pending&&!NativeRecovery.failed&&!editorIO.busy&&activeEditor==='none'&&!SceneWorkspace.enabled&&!editorTextTarget(document.activeElement));},
  chargeOwner(){return !!(game?.nativeBaseline&&canAim()&&activeTab===3&&!document.hidden&&document.hasFocus()&&!showSetup&&!focusedDialog&&!this.layoutPending&&!NativeIO.pending&&!NativeRecovery.failed&&!editorIO.busy&&activeEditor==='none'&&!SceneWorkspace.enabled&&!editorTextTarget(document.activeElement));},
  charging(owner=game){const c=this.charge;return !!(c&&c.game===owner&&c.generation===owner.nativeGeneration&&c.actor===owner.s.actorId&&c.round===owner.s.round&&c.cursor===owner.s.cursor);},
  blockStageClick(owner){owner.nativeMouseReadyAt=performance.now()+1000;if(this.charge?.game===owner&&this.charge.source==='Mouse')this.charge=null;},
  mouseReady(owner=game,now=performance.now()){return now>=(owner?.nativeMouseReadyAt??0);},
  beginCharge(source){
    if(source==='Mouse'&&!this.mouseReady())return false;
    if(this.charge||!this.chargeOwner()||!validControls())return false;
    this.charge={source,game,generation:game.nativeGeneration,actor:game.s.actorId,round:game.s.round,cursor:game.s.cursor};renderGame();return true;
  },
  endCharge(source){
    if(this.charge?.source!==source)return false;
    if(source==='Mouse'&&!this.mouseReady()){this.charge=null;renderGame();return false;}
    const fire=this.charging()&&this.chargeOwner();this.charge=null;
    if(fire)fireControl();renderGame();return fire;
  },
  sameGauge(owner,r){return !!(r&&r.generation===owner.nativeGeneration&&r.round===owner.s.round&&r.cursor===owner.s.cursor&&r.actor===owner.s.actorId);},
  gaugeReceipt(owner){return this.sameGauge(owner,owner.nativePresentedGauge)?owner.nativePresentedGauge:{generation:owner.nativeGeneration,revision:owner.nativeRevision,round:owner.s.round,cursor:owner.s.cursor,actor:owner.s.actorId,gauge:owner.nativeGauge};},
  gauge(owner){return this.gaugeReceipt(owner).gauge;},
  presentGauge(owner,receipt){if(owner!==game||!this.sameGauge(owner,receipt))return;const old=owner.nativePresentedGauge;if(old&&this.sameGauge(owner,old)&&old.revision>receipt.revision)return;owner.nativePresentedGauge=receipt;renderGauge();},
  aimPower(owner){return owner.humanControlled(owner.actor())&&['prepare','aim'].includes(owner.s.phase)&&!this.charging(owner)?1:owner.nativeGauge?.power??owner.s.power;},
  aimRange(owner,actor){const power=this.aimPower(owner);return aimUncertainty(owner,actor,power,owner.humanControlled(actor)&&power===1);},
  syncAim(){
    if(!game?.nativeBaseline)return;
    const actor=game.actor(),key=[game.nativeGeneration,game.s.stage,game.s.round,game.s.cursor,actor?.id].join('|');
    if(key!==this.observedTurn){this.observedTurn=key;this.userReleased=false;this.aimMotion=null;}
    const active=this.aimOwner();
    if(this.charge&&(!this.chargeOwner()||!this.charging())){this.charge=null;renderGame();}
    if(!active){this.aimMotion=null;if(!this.rawActive)return;}
    const reply=NativeHost.call({op:'aim-pointer',active,generation:game.nativeGeneration,actor:actor?.id||0});
    this.rawActive=!!reply.active;canvas.classList.toggle('native-aiming',this.rawActive);
    $('aim-reticle').hidden=true;
    if(this.rawActive)this.aimHorizontal(reply.dx);
    this.advanceAim();
  },
  aimHorizontal(dx){
    if(!this.aimOwner()||!Number.isFinite(dx)||!dx)return false;
    const m=this.aimMotion??={game,generation:game.nativeGeneration,actor:game.s.actorId,round:game.s.round,cursor:game.s.cursor,angle:game.s.angle,target:game.s.angle,time:performance.now()};
    m.target=((m.target+dx*.15)%360+360)%360;return true;
  },
  aimUpdating(owner){const m=this.aimMotion;return !!(m&&m.game===owner&&Math.abs(((m.target-m.angle+540)%360)-180)>.001&&this.aimOwner());},
  advanceAim(now=NativeFramePacer.now()){
    const m=this.aimMotion;if(!m)return;
    if(!this.aimOwner()||m.game!==game||m.generation!==game.nativeGeneration||m.actor!==game.s.actorId||m.round!==game.s.round||m.cursor!==game.s.cursor){this.aimMotion=null;return;}
    const dt=Math.max(0,Math.min(.05,(now-m.time)/1000));if(!dt)return;m.time=now;
    const delta=((m.target-m.angle+540)%360)-180;
    if(Math.abs(delta)<.001)return;
    m.angle=((m.angle+(Math.abs(delta)<.02?delta:delta*(1-Math.exp(-dt/.055))))%360+360)%360;
    this.smoothingAim=true;
    try{if(setAimAngle(m.angle)){syncInputs();drawBoard();}}finally{this.smoothingAim=false;}
  },
  centerTurn(){this.syncAim();},
  beforeLayout(){
    if(this.layoutPending)return;
    this.layoutPending=true;this.focus(false);resetPointerAim();try{NativeLayout.freeze();}catch(error){NativeLayout.release();renderNotice('전환 영상 준비 보류 · '+error.message,true);}
    this.rawActive=false;canvas.classList.remove('native-aiming');$('aim-reticle').hidden=true;
    if(document.pointerLockElement)document.exitPointerLock?.();
    const captured=this.captured;this.captured=null;
    if(captured?.target.hasPointerCapture(captured.id))captured.target.releasePointerCapture(captured.id);
    if(SceneWorkspace.enabled){SceneWorkspace.drag=null;SceneWorkspace.keys={};}
  },
  settleLayout(){
    this.beforeLayout();if(this.layoutFrame)return;
    let previous='',stable=0;const started=performance.now();
    const finish=error=>{
      this.layoutFrame=null;this.layoutPending=false;
      try{this.focus(document.hasFocus()&&!document.hidden);this.restoreFocus();renderGame();this.syncAim();}
      catch(failure){error||=failure.message||String(failure);}
      finally{NativeLayout.release();}
      if(error)renderNotice('화면 복원 보류 · '+error,true);
    };
    const settle=()=>{
      this.layoutFrame=null;
      try{
        if(document.hidden||activeTab!==3){finish();return;}
        if(renderer3D?.lost){finish('렌더 Context 복구 후 다시 시도하세요.');return;}
        if(performance.now()-started>3000){finish('활성 뷰포트 준비가 지연됐습니다. 다시 시도하세요.');return;}
        const key=NativeLayout.sizeKey();stable=key===previous?stable+1:0;previous=key;
        if(fullscreenBusy||stable<2){this.layoutFrame=requestAnimationFrame(settle);return;}
        if(!NativeLayout.draw()){this.layoutFrame=requestAnimationFrame(settle);return;}
        finish();
      }catch(error){finish(error.message||String(error));}
    };
    this.layoutFrame=requestAnimationFrame(settle);
  },
  restoreFocus(){
    if(focusedDialog||editorIO.busy||document.hidden)return;
    if(SceneWorkspace.enabled||activeEditor!=='none'){
      const saved=this.editorFocus,visible=node=>node?.isConnected&&!node.disabled&&!node.closest?.('[inert],[hidden]')&&node.getClientRects().length>0;
      const target=visible(saved)?saved:SceneWorkspace.enabled?$('scene-viewport'):editorPreview.host||document.querySelector(activeEditor==='node'?'.node-window':'.material-window');
      if(target){if(!target.hasAttribute('tabindex')&&!target.matches('input,button,textarea,select,a[href]'))target.setAttribute('tabindex','-1');target.focus({preventScroll:true});}
      return;
    }
    if(activeTab===3)canvas.focus({preventScroll:true});
  },
  consumeWarp(event){
    const warp=this.warp;if(!warp)return false;
    this.warp=null;
    return warp.key===this.observedTurn&&performance.now()<=warp.expires&&Math.abs(event.clientX-warp.x)<=2&&Math.abs(event.clientY-warp.y)<=2;
  },
  submit(game,kind,payload={}){
    if(typeof NativeIO!=='undefined'&&NativeIO.pending){if(kind==='Pause')NativeIO.pending.runtimeActive=false;return false;}
    if(!game?.nativeBaseline||game.nativeConnected===false)return false;
    if((kind==='Aim'||kind==='Fire')&&(!game.s.actorId||!canAim()))return false;
    if(kind==='Aim'&&!this.smoothingAim)this.aimMotion=null;
    if(kind==='CancelAim'){this.charge=null;this.aimMotion=null;}
    const shown=kind==='Fire'?game.nativeDisplayedGauge:null;
    if(kind==='Fire'&&(!shown||shown.generation!==game.nativeGeneration||shown.round!==game.s.round||shown.cursor!==game.s.cursor||shown.actor!==game.s.actorId))return false;
    let reply;
    try{reply=NativeHost.call({op:'input-command',generation:game.nativeGeneration,id:++this.sequence,actor:game.s.actorId||0,kind,...payload,...(shown?{snapshotRevision:shown.revision}:{})});}
    catch(error){if(kind!=='Fire')throw error;game.pullNative();renderGame();renderNotice('발사 보류 · '+error.message,true);return false;}
    game.lastNativeInput=reply;
    if(reply.queued&&!reply.duplicate&&shown)game.s.timing={...shown.gauge};
    if(reply.queued&&kind==='Fire')this.aimMotion=null;
    if(reply.queued&&!reply.duplicate&&kind==='Fire'&&game.actor()?.side==='P')holdAttackDockAfterShot(game);
    if(reply.queued&&kind==='Aim'){game.s.angle=payload.angle;game.s.phase='aim';}
    return reply.queued;
  },
  point(event,mode){
    const surface=mode==='3d'?canvas3D:canvas,rect=surface.getBoundingClientRect();
    if(!(rect.width>0&&rect.height>0))return null;
    const scale=Math.min(1,4096/surface.width,4096/surface.height,Math.sqrt(8294400/(surface.width*surface.height))),width=Math.max(64,Math.floor(surface.width*scale)),height=Math.max(64,Math.floor(surface.height*scale));
    return NativeHost.call({op:'input-point',mode,x:(event.clientX-rect.left)*width/rect.width,y:(event.clientY-rect.top)*height/rect.height,width,height}).point;
  },
  handle(event,down){
    const code=event.code||event.key,key=down?this.key(event):this.keys.get(code)||this.key(event);if(!key)return;
    if(down)this.keys.set(code,key);else this.keys.delete(code);
    const capture=this.capture(event),intent=NativeHost.call({op:'input-key',key,down,repeat:!!event.repeat,capture}).intent;
    event.nativeInputIntent=intent;
    if(game?.nativeBaseline&&key==='Fire'&&!game.s.paused&&game.s.phase!=='order'){
      if(capture.text||capture.editor||capture.ime||capture.modal||capture.gesture||event.ctrlKey||event.altKey||event.metaKey||event.shiftKey){if(!down)this.charge=null;if(!capture.text&&!capture.editor){if(!capture.ime)event.preventDefault();event.stopImmediatePropagation();}return;}
      event.preventDefault();event.stopImmediatePropagation();
      if(down){if(intent&&!event.repeat)this.beginCharge('Space');}else this.endCharge('Space');return;
    }
    if(!down||capture.text||capture.editor)return;
    const modified=event.shiftKey||event.ctrlKey||event.altKey||event.metaKey;
    const runtime=['Fire','Cancel','Pause','FocusRuntime'].includes(key)||
      event.target===canvas&&(['Left','Right'].includes(key)||key==='ToggleView'&&!modified);
    if(!runtime||capture.modal&&key==='Cancel')return;
    // Accepted keys keep the original UI state checks and Tab/pointer-lock continuation.
    // Rejected keys must not fall through into legacy handlers (notably IME Space).
    if(capture.ime||capture.modal||capture.gesture||!intent){
      if(!capture.ime)event.preventDefault();event.stopImmediatePropagation();return;
    }
    if(key==='Pause'||key==='FocusRuntime'){
      if(modified)return;event.preventDefault();event.stopImmediatePropagation();
      if(key==='FocusRuntime')canvas.focus({preventScroll:true});
      else if(game?.nativeBaseline){if(game.s.paused)requestBattleResume();else pauseGame();}
    }
  }
};
addEventListener('keydown',event=>NativeInput.handle(event,true),true);
addEventListener('keyup',event=>NativeInput.handle(event,false),true);
addEventListener('blur',()=>NativeInput.focus(false));
addEventListener('focus',()=>NativeInput.focus(!document.hidden));
document.addEventListener('visibilitychange',()=>NativeInput.focus(!document.hidden&&document.hasFocus()));
document.addEventListener('compositionstart',()=>{NativeInput.composing=true;NativeInput.focus(false);});
document.addEventListener('compositionend',()=>{NativeInput.composing=false;NativeInput.focus(document.hasFocus());});
canvas.addEventListener('pointermove',event=>{if(NativeInput.consumeWarp(event))event.stopImmediatePropagation();},true);

// Fullscreen changes HWND, layout and pointer ownership together.
document.addEventListener('focusin',event=>{
  if((SceneWorkspace.enabled||activeEditor!=='none')&&!event.target.closest?.('#fullscreen-toggle'))NativeInput.editorFocus=event.target;
});
document.addEventListener('gotpointercapture',event=>{NativeInput.captured={target:event.target,id:event.pointerId};});
document.addEventListener('lostpointercapture',event=>{if(NativeInput.captured?.id===event.pointerId)NativeInput.captured=null;});
document.addEventListener('pointerdown',event=>{
  if(!event.target.closest?.('#fullscreen-toggle'))return;
  if(SceneWorkspace.enabled||activeEditor!=='none')NativeInput.editorFocus=document.activeElement;
},true);
document.addEventListener('fullscreenchange',()=>{NativeInput.beforeLayout();NativeInput.settleLayout();},true);
addEventListener('resize',()=>{NativeInput.beforeLayout();NativeInput.settleLayout();});
const originalNativeLockAim=canLockAim;
canLockAim=function(){return !NativeInput.layoutPending&&document.hasFocus()&&originalNativeLockAim();};
const originalNativeReleaseAim=releaseAimPointer;
releaseAimPointer=function(){
  if(NativeInput.rawActive){NativeHost.call({op:'aim-pointer',active:false});NativeInput.rawActive=false;canvas.classList.remove('native-aiming');}
  return originalNativeReleaseAim();
};
const originalNativeSyncAim=syncAimPointer;
syncAimPointer=function(){if(game?.nativeBaseline)return NativeInput.syncAim();return originalNativeSyncAim();};
const originalNativeRequestAim=requestAimPointer;
requestAimPointer=function(){if(game?.nativeBaseline)return NativeInput.syncAim();return originalNativeRequestAim();};
addEventListener('keydown',event=>{
  if(event.code!=='Escape'||event.isComposing||focusedDialog||activeEditor!=='none'||SceneWorkspace.enabled||editorIO.busy||editorTextTarget(event.target))return;
  const held=!!NativeInput.charge;NativeInput.charge=null;NativeInput.aimMotion=null;
  if(NativeInput.rawActive){NativeInput.userReleased=true;NativeInput.syncAim();}
  if(held)renderGame();
},true);
canvas.addEventListener('pointerdown',event=>{
  if(!event.isTrusted||event.button!==0||!canLockAim())return;
  const fire=NativeInput.aimOwner();
  NativeInput.userReleased=false;NativeInput.syncAim();
  if(fire){event.preventDefault();event.stopImmediatePropagation();NativeInput.beginCharge('Mouse');}
},true);
addEventListener('pointerup',event=>{if(event.button===0&&NativeInput.charge?.source==='Mouse'){event.preventDefault();event.stopImmediatePropagation();NativeInput.endCharge('Mouse');}},true);
addEventListener('pointercancel',()=>{NativeInput.charge=null;renderGame();});
const NativeLayout={
  owner(){return SceneWorkspace.enabled?'scene':editorPreview.host||editorPreview.pending||editorPreview.active?'preview':activeEditor!=='none'?'editor':'game';},
  sizeKey(){const owner=this.owner(),r=canvas.getBoundingClientRect(),v=(owner==='scene'?$('scene-viewport'):owner==='preview'?editorPreview.host:null)?.getBoundingClientRect();return [owner,r.width,r.height,v?.width,v?.height,devicePixelRatio,!!document.querySelector('.window-fullscreen'),renderer3D?.contextGeneration].join('|');},
  draw(){
    const owner=this.owner();
    if(owner==='scene')return SceneWorkspace.redrawLayout();
    if(owner==='preview'){
      if(editorPreview.gpuFailed||editorPreview.error)throw Error(editorPreview.error||'Preview 준비 실패');
      if(editorPreview.pending)return false;
      editorPreview.dirty=true;editorPreview.last=-Infinity;return flushEditorPreview(performance.now());
    }
    if(owner==='editor'){renderGame();return !editorPreview.pending&&!editorPreview.host;}
    boardLayoutDirty=true;drawBoard();return flushBoard(0);
  },
  freeze(){
    this.release();const owner=this.owner();
    if(owner==='editor'||!renderer3D?.ready&&rendererMode==='3d')return;
    // Read the active output in the same task; WebGL may discard it after presentation.
    if(!this.draw())return;
    const source=owner==='preview'||rendererMode==='3d'?canvas3D:canvas;
    if(!source.width||!source.height)return;
    this.canvas??=Object.assign(document.createElement('canvas'),{className:'native-layout-frame'});
    this.canvas.width=source.width;this.canvas.height=source.height;const context=this.canvas.getContext('2d');context.drawImage(source,0,0);
    const overlay=typeof NativeViewTransition!=='undefined'?NativeViewTransition.overlay:null;
    if(owner==='game'&&overlay&&!overlay.hidden){context.globalAlpha=Number(overlay.style.opacity);context.drawImage(overlay,0,0,this.canvas.width,this.canvas.height);context.globalAlpha=1;}
    source.parentElement.append(this.canvas);this.canvas.hidden=false;
  },
  release(){if(this.canvas){this.canvas.hidden=true;this.canvas.width=this.canvas.height=1;}}
};

canvas.setAttribute('aria-label','알까기 전장. 아군 조준 중 중앙 고정 조준, 마우스 상대 이동으로 방향 조절. SPACE 또는 좌클릭을 누르는 동안 힘 조절, 놓으면 발사. Esc 커서 해제.');
