'use strict';
addEventListener('DOMContentLoaded',async()=>{
  try{
    await document.fonts.ready;
    if(__nativeErrors.length)throw Error(__nativeErrors.join(' | '));
    if(!document.body.classList.contains('native-play-only')||activeTab!==3)throw Error('Play UI not ready');
    document.documentElement.classList.remove('native-starting');
    chrome.webview.postMessage({kind:'startup-ready'});
  }catch(error){chrome.webview.postMessage({kind:'startup-failed',error:String(error.message||error)});}
});

globalThis.runNativeProof=async()=>{
  Object.defineProperty(document,'hasFocus',{value:()=>true,configurable:true});
  const report=step=>chrome.webview.postMessage({kind:'proof-step',step});
  const advance=(ticks=1,draw=false)=>{
    const frame=NativeHost.call({op:'proof-ticks',ticks});
    game.applyNativeFrame(frame);
    if(draw)renderGame();
    return frame;
  };
  const key=(code,value)=>{
    canvas.dispatchEvent(new KeyboardEvent('keydown',{bubbles:true,code,key:value}));
    canvas.dispatchEvent(new KeyboardEvent('keyup',{bubbles:true,code,key:value}));
  };
  const pointAt=(x,y)=>{
    const angle=aimAngle(game.actor(),{x,y});if(angle!==null)game.queueNative('Aim',{angle});
  };

  verifyNativeDisplayContracts();
  report('initial-state-and-projection');
  const initial=NativeHost.call({op:'initial-state'});
  if(initial.first!=='P'||initial.units.length!==6||initial.units.some(u=>u.hp!==100))throw Error('Initial state differs');
  const a=nativeFrame(320,200,'2d'),b=nativeFrame(320,200,'3d');
  if(a.pixels.every((value,i)=>value===b.pixels[i]))throw Error('Projection did not change');

  report('keyboard-pointer-and-pause');
  startNormal();
  if(!game?.nativeBaseline||!game.nativeConnected||game.s.units.length!==6)throw Error('Native game adapter not connected');
  await verifyNativePresentation();
  await finishNativeProofView('2d');
  canvas.focus({preventScroll:true});
  NativeInput.focus(true);
  const actor=game.actor();
  pointAt(actor.x,actor.y-100);
  const aimed=advance(1,true);
  if(aimed.phase!=='aim'||Math.abs(aimed.angle-270)>.1)throw Error('Pointer aim was not applied');
  key('Escape','Escape');
  if(advance().phase!=='prepare')throw Error('Cancel aim was not applied');
  key('KeyP','p');
  const paused=advance(20,true);
  if(!paused.paused||advance(120).tick!==paused.tick)throw Error('Pause did not stop the battle');
  $('pause').click();
  const resumed=advance(1,true);
  if(resumed.paused||resumed.tick!==paused.tick+1)throw Error('Resume did not advance one tick');
  const capture={runtimeFocused:true},pressed=NativeHost.call({op:'input-key',key:'Fire',down:true,capture});
  const repeat=NativeHost.call({op:'input-key',key:'Fire',down:true,repeat:true,capture});
  NativeHost.call({op:'input-key',key:'Fire',down:false,capture});
  if(pressed.intent!=='Fire'||repeat.intent!==null)throw Error('Input edge/repeat differs');
  canvas.dispatchEvent(new KeyboardEvent('keydown',{bubbles:true,code:'Space',key:' '}));
  if(!NativeInput.charging()||game.s.phase==='physics')throw Error('Press fired before release');
  const releasePower=game.nativeDisplayedGauge.gauge.power;
  canvas.dispatchEvent(new KeyboardEvent('keyup',{bubbles:true,code:'Space',key:' '}));
  const fired=advance(1,true);
  if(fired.phase!=='physics'||fired.units[0].y===aimed.units[0].y)throw Error('Keyboard fire did not move the native stone');
  const releaseSpeed=Math.hypot(fired.units[0].vx,fired.units[0].vy)*Math.exp(1.4/120);
  if(Math.abs(releaseSpeed-720*releasePower)>1e-6)throw Error('Release shot power differed from the displayed gauge');

  const sequence=NativeInput.sequence;
  key('Space',' ');
  if(NativeInput.sequence!==sequence)throw Error('Fire was queued while a stone was already moving');
  const staleActor={op:'input-command',generation:game.nativeGeneration,id:++NativeInput.sequence,actor:999,kind:'Fire'};
  if(!NativeHost.call(staleActor).queued||!NativeHost.call(staleActor).duplicate||
     advance().phase!=='physics')throw Error('Stale actor or duplicate command was not ignored');

  report('native-ai-hp-and-victory');
  const fixture=NativeHost.call({op:'proof-battle',keepCampaign:true});
  NativeInput.sequence=0;
  game.applyNativeFrame(fixture);
  renderGame();
  NativeInput.focus(true);
  if(fixture.first!=='E'||fixture.phase!=='ai'||advance(59).phase!=='ai')throw Error('AI turn or delay differs');
  const enemyShot=advance(1);
  if(enemyShot.phase!=='physics'||!enemyShot.units.some(u=>u.side==='E'&&Math.hypot(u.vx,u.vy)>0))throw Error('AI did not launch');
  let turn=enemyShot;
  for(let i=0;i<36&&turn.phase==='physics';i++)turn=advance(16);
  if(turn.phase!=='prepare'||turn.first!=='P'||!turn.units.some(u=>u.side==='P'&&u.hp<100))throw Error('AI hit or turn transition differs');
  if(game.applyNativeFrame(fixture))throw Error('Stale snapshot accepted');
  renderGame();

  const target=game.s.units.find(u=>u.side==='E');
  pointAt(target.x,target.y);
  if(advance(1,true).phase!=='aim')throw Error('Aim at the remaining enemy was not applied');
  for(let i=0;i<360&&game.nativeGauge.power!==1;i++)advance();
  if(game.nativeGauge.power!==1)throw Error('Full power window was not reached');
  renderGauge();
  if(game.nativeDisplayedGauge.revision!==game.nativeRevision||game.nativeDisplayedGauge.gauge.power!==1)throw Error('Displayed power differs from the core');
  key('Space',' ');
  let result=advance(),sawRemoval=result.effects.some(e=>e.kind==='break'||e.kind==='out');
  for(let i=0;i<50&&result.phase==='physics';i++){result=advance(16);sawRemoval||=result.effects.some(e=>e.kind==='break'||e.kind==='out');}
  renderGame();
  if(result.phase!=='won'||result.units.some(u=>u.side==='E')||
     $('rewards').hidden||$('rewards').querySelectorAll('[data-reward]').length!==3)throw Error('Victory result did not reach the HUD');

  if(!sawRemoval)throw Error('Native removal effect missing');
  advance(240,true);if(game.s.effects.some(e=>['break','out','number'].includes(e.kind)))throw Error('Native result effects did not expire');
  report('native-reward-selection-and-stage-transition');
  const won=NativeHost.call({op:'snapshot'}),scope={generation:won.generation,revision:won.revision};
  const premature=NativeHost.call({op:'progress-command',kind:'NextStage',payload:{},expected:scope});
  if(premature.accepted||premature.revision!==won.revision||premature.progression.stage!==1)throw Error('Premature transition changed battle');
  const card=game.s.choices.find(c=>c.kind==='hp')||game.s.choices[0];
  NativeReward.finish();
  let button=$('rewards').querySelector('[data-reward="'+card.key+'"]');button.click();
  if(game.s.rewardSelected||pendingCardKey!==card.key)throw Error('Reward card click did not only select');
  let targetId;
  if(['clone','material'].includes(card.kind)){
    if(game.confirmReward(card.key,999))throw Error('Invalid target accepted');
    const targets=game.targets(card),buttons=$('rewards').querySelectorAll('[data-target]');
    if(!targets.length||buttons.length!==targets.length)throw Error('Native reward targets differ');
    buttons[0].click();if(game.s.rewardSelected||pendingTarget!==targets[0].id)throw Error('Target click did not only select');
    targetId=targets[0].id;
  }
  if($('next-stage').disabled||!game.confirmReward(card.key,targetId))throw Error('Native reward apply unavailable');
  renderGame();
  if(!game.s.rewardSelected||game.s.rewardKey!==card.key||$('next-stage').disabled||game.confirmReward(card.key))throw Error('Native reward confirmation differs');
  const selected=NativeHost.call({op:'snapshot'}),survivors=selected.units.filter(u=>u.side==='P').sort((a,b)=>b.priority-a.priority||a.id-b.id);
  const duplicate=NativeHost.call({op:'progress-command',kind:'ConfirmReward',payload:{key:card.key,targetId:0},expected:scope});
  if(duplicate.accepted||duplicate.reason!=='PROGRESSION_STALE'||duplicate.revision!==selected.revision)throw Error('Duplicate reward changed battle');
  $('next-stage').click();
  const players=game.s.units.filter(u=>u.side==='P');
  if(game.s.stage!==2||game.nativeGeneration<=won.generation||game.s.phase!=='prepare'||!$('rewards').hidden||NativeInput.sequence!==0||players.length!==survivors.length)throw Error('Native stage transition not displayed');
  if(players.some((u,i)=>u.mat!==survivors[i].mat||u.baseHP!==survivors[i].baseHP||u.hp!==u.nativeMaxHP))throw Error('Survivor growth differs after transition');
  if(game.s.units.filter(u=>u.side==='E').length!==3||pendingCardKey!==null||pendingTarget!==null)throw Error('New stage roster or selection differs');
  report('campaign-save-and-retry');
  const checkpoint=NativeHost.call({op:'campaign-status'});
  if(!checkpoint.available||!game.restart()||game.s.stage!==2)throw Error('Campaign checkpoint or retry unavailable');
  game=nativeBaselineGame({campaign:'new',difficulty:'hard',seed:123456789});
  if(game.s.stage!==1||game.s.units.filter(u=>u.side==='E').some(u=>u.hp!==85))throw Error('New campaign layout differs');
  if(!game.restart()||game.s.stage!==1)throw Error('Unsaved campaign retry loaded another run');
  if(NativeHost.call({op:'campaign-status'}).difficulty!==checkpoint.difficulty)throw Error('New run replaced previous save');
  game=nativeBaselineGame({campaign:'continue',difficulty:checkpoint.difficulty});
  if(game.s.stage!==2||game.s.difficulty!==checkpoint.difficulty)throw Error('Campaign continue differs');
  game.applyNativeFrame(NativeHost.call({op:'proof-battle'}));
  renderGame();

  report('restart-and-3d-hud');
  const beforeRestart=game.nativeGeneration;
  if(!game.restart())throw Error('Round restart failed');resetUI();
  if(game.nativeGeneration<=beforeRestart||game.s.phase!=='ai'||game.s.units.length!==4)throw Error('Round restart differs');
  await Promise.race([setRendererMode('3d'),new Promise((_,reject)=>setTimeout(()=>reject(Error('3D mode initialization timed out')),8000))]);
  renderer3D.draw(game,{});
  if(!renderer3D.nativeFrameCount||!renderer3D.nativeHudVertices)throw Error('Native 3D HUD missing');

  report('native-loss-hud');
  lossDismissed=true;
  await finishNativeProofView('2d');
  game.applyNativeFrame(NativeHost.call({op:'proof-battle',loss:true}));
  NativeInput.sequence=0;
  let loss=advance(60);
  for(let i=0;i<50&&loss.phase==='physics';i++)loss=advance(16);
  renderGame();
  if(loss.phase!=='lost'||loss.units.some(u=>u.side==='P')||$('loss-actions').hidden||$('board-cover').hidden)throw Error('Loss result did not reach the HUD');
  report('native-boss-and-active-state');
  game.applyNativeFrame(NativeHost.call({op:'proof-boss'}));renderGame();
  const boss=game.s.units.find(u=>u.boss);
  if(game.s.stage!==10||!boss||boss.r!==38||boss.hp!==300||game.s.queue.filter(q=>q.id===boss.id).length!==3)throw Error('Boss state did not reach Web UI');
  if(!game.useActive('push')||game.s.teams.P.inventory.push!==0||game.actor().buffs.push!==10||game.useActive('push'))throw Error('Native active receipt differs');
  if(!game.restart()||game.s.stage!==10||game.s.units.filter(u=>u.boss).length!==1)throw Error('Boss restart differs');
  game.applyNativeFrame(NativeHost.call({op:'proof-boss',launch:true}));renderGame();
  if(!game.s.effects.some(e=>e.kind==='hand'&&Number.isSafeInteger(e.coreTick)))throw Error('Boss hand event missing');
  const handFrame=nativeFrame(320,200,'3d');if(!handFrame.pixels.some((v,i)=>i%4<3&&v>0))throw Error('Boss effect render empty');
  report('scene-links-model-material-and-play');
  await runNativeSceneProof();
  report('native-graph-and-independent-preview');
  const material=EditorMaterials.material(editorDB.snapshot,{kind:'Master',id:'MM_Unlit'}),scopeBefore=NativeHost.call({op:'snapshot'});
  const finder=FinderPreview.createGPU(renderer3D,{kind:'material',material,shape:'sphere'});
  if(!finder.native||!finder.draw(96,96,{camera:{yaw:.6,pitch:.35,distance:3.4}}))throw Error('Native Finder Preview unavailable');
  const image=finder.poll();if(image.pixels.length!==96*96*4||!finder.view.nativePreviewBackend.includes('OpenGL'))throw Error('Native Finder Preview pixels missing');finder.dispose();
  renderer3D.beginPreview();renderer3D.resize(128,128,1);try{if(!renderer3D.drawPreview({material,shape:'sphere',proof:true})||!renderer3D.nativePreviewBackend.includes('OpenGL'))throw Error('Native independent Preview unavailable');}finally{renderer3D.endPreview();}
  const pbr=EditorMaterials.material(editorDB.snapshot,{kind:'Master',id:'MM_StandardPBR'});
  if(NativePreview.request(pbr,{width:64,height:64,shape:'sphere'}).pixels.length!==16384)throw Error('Native PBR graph Preview failed');
  let invalidGraph=false;try{NativeHost.call({op:'validate-material',masterId:'MM_Unlit',graph:{nodes:[],edges:[]}});}catch{invalidGraph=true;}
  const scopeAfter=NativeHost.call({op:'snapshot'});if(!invalidGraph||scopeBefore.generation!==scopeAfter.generation||scopeBefore.units.length!==scopeAfter.units.length)throw Error('Preview failure changed game');
  report('native-rig-and-exr-input');
  const assetBytes=name=>Uint8Array.from(atob(NativeHost.call({op:'proof-asset',name}).bytes),c=>c.charCodeAt(0));
  const rigBytes=assetBytes('rig-two-bone.fbx');
  const imported=await NativeAssets.start('model',rigBytes,'rig-two-bone.fbx').promise;
  if(!imported.model.rig||imported.model.rig.bones.length<2)throw Error('Native Rig import missing');
  const rest=NativeAssets.pixels(NativeHost.call({op:'rig-preview',id:imported.id,width:96,height:96,deltas:{}})),bone=imported.model.rig.bones.at(-1).id;
  const posed=NativeHost.call({op:'rig-preview',id:imported.id,width:96,height:96,deltas:{[bone]:{translation:[0,0,0],rotation:[0,0,45],scale:[1,1,1]}}});
  const posedPixels=NativeAssets.pixels(posed);if(rest.every((value,i)=>value===posedPixels[i])||!posed.backend.includes('GPU Rig'))throw Error('Native Rig pose did not change pixels');
  const exrBytes=assetBytes('environment-piz.exr');
  const environment=await EditorHDRI.importAsync(exrBytes,'environment-piz.exr');
  if(environment.kind!=='Environment'||environment.metadata.width!==64||environment.metadata.height!==32)throw Error('Native EXR import differs');
  if(!await SceneWorkspace.enable(true))throw Error('Skybox editor open');
  editorDB.commit(editorDB.prepare({type:'finder-environment',asset:environment}));SceneWorkspace.createPrimitive('Skybox');
  await EditorHDRI.warm(editorDB.snapshot,undefined,{native:true});
  const sky=nativeBaselineGame(editorDB.snapshot);game=sky;if(!sky.nativeScene.environment)throw Error('Native Scene EXR not connected');
  if(!nativeFrame(160,100,'3d').pixels.some((v,i)=>i%4<3&&v>0))throw Error('Native Skybox pixels empty');
  const beforeFailedImport=NativeHost.call({op:'snapshot'});let rejectedExr=false;try{await NativeAssets.start('environment',exrBytes.slice(0,32),'broken.exr').promise;}catch{rejectedExr=true;}
  if(!rejectedExr||NativeHost.call({op:'snapshot'}).generation!==beforeFailedImport.generation)throw Error('Failed EXR import changed game');
  await SceneWorkspace.enable(false);
  report('native-save-reopen-cancel-and-failure');
  if(!await SceneWorkspace.enable(true))throw Error('Saved replay editor open');
  const replaySettings=EditorContractCore.clone(editorDB.snapshot.gameSettings);
  const scenario=replaySettings.alkkagi;
  scenario.seed=246813579;
  Object.assign(scenario.newGame.custom,{startCounts:{P:1,E:2},hp:40,noise:true});
  scenario.placements=[
    {side:'P',number:1,objectId:'native_scene_stone'},
    {side:'E',number:1,objectId:'native_scene_field'}
  ];
  SceneWorkspace.execute({action:'settings',value:replaySettings});

  const replay=async()=>{
    if(!SceneWorkspace.enabled&&!await SceneWorkspace.enable(true))throw Error('Replay Scene editor open');
    const previous=game;
    if(!SceneWorkspace.play())throw Error('Replay Scene Play: '+SceneWorkspace.status);
    for(let i=0;i<200&&(SceneWorkspace.enabled||game===previous);i++)await new Promise(resolve=>setTimeout(resolve,10));
    if(SceneWorkspace.enabled||game===previous||!game?.nativeConnected)throw Error('Replay Scene Play did not start');

    const initial=NativeHost.call({op:'snapshot'}),player=game.actor(),target=game.s.units.find(u=>u.side==='E'&&u.number===1);
    const at=(unit,x,y)=>unit&&Math.abs(unit.x-x)<1e-4&&Math.abs(unit.y-y)<1e-4;
    if(initial.tick!==0||initial.units.length!==3||!at(player,370,440)||player.hp!==40||
       player.mat!=='fire'||!at(target,480,300)||target.hp!==40){
      throw Error('Saved replay initial state differs: '+JSON.stringify({
        tick:initial.tick,units:initial.units.map(({id,x,y,hp,mat})=>({id,x,y,hp,mat}))
      }));
    }
    const sample=frame=>({
      tick:frame.tick,phase:frame.phase,actor:frame.actorId,angle:frame.angle,power:frame.power,queue:frame.queue,
      cursor:frame.cursor,eventSequence:frame.eventSequence,units:frame.units,progression:frame.progression,
      effects:frame.effects.filter(e=>e.kind==='number'||e.kind==='break')
    });
    const trace=[sample(initial)];
    if(!game.queueNative('Aim',{angle:AlkkagiCore.aimAngle(player,target)}))throw Error('Replay aim was not queued');
    let frame=advance();
    if(frame.phase!=='aim')throw Error('Replay aim did not reach the core');
    trace.push(sample(frame));
    for(let i=0;i<360&&game.nativeGauge.power!==1;i++)frame=advance();
    NativeBoard.draw(game,sceneMaterials(),true);
    renderGauge();
    if(game.nativeDisplayedGauge?.revision!==frame.revision||game.nativeDisplayedGauge.gauge.power!==1||
       !game.launchTimed())throw Error('Replay full-power launch failed: '+JSON.stringify({
         frame:frame.revision,receipt:game.nativeDisplayedGauge,phase:game.s.phase
       }));
    frame=advance();
    if(frame.phase!=='physics')throw Error('Replay launch did not reach the core');
    trace.push(sample(frame));
    for(let i=0;i<75&&frame.phase==='physics';i++){
      frame=advance(8);
      trace.push(sample(frame));
    }
    if(frame.phase!=='ai'||frame.units.some(u=>u.id===target.id)||
       !trace.some(t=>t.effects.some(e=>e.kind==='break'&&e.id===target.id&&Number.isSafeInteger(e.coreTick)))){
      throw Error('Replay did not exercise a first-shot HP removal and turn change');
    }
    return {generation:initial.generation,trace};
  };
  report('native-edited-preview-save-roundtrip');
  const previewRef={kind:'Master',id:'MM_Unlit'};
  const editPreviewColor=value=>{
    const material=EditorMaterials.material(editorDB.snapshot,previewRef);
    editorDB.commit(editorDB.prepare({type:'value',...previewRef,parameterId:'MM_Unlit_color',
      schemaRevision:material.bundle.schemaRevision,value}));
  };
  const savedMaterialPreview=()=>{
    const material=EditorMaterials.material(editorDB.snapshot,previewRef);
    const frame=NativePreview.request(material,{width:96,height:96,shape:'sphere',yaw:.6,elevation:.35,distance:3.4});
    if(!frame.backend.includes('OpenGL')||frame.pixels?.length!==96*96*4)throw Error('Saved material preview did not render');
    return EditorImages.base64(frame.pixels);
  };
  editPreviewColor([.18,.52,.31,1]);
  const beforePreview=savedMaterialPreview();

  const beforeSave=await replay();
  const saved=await NativeIO.begin('saveAs',{proofCase:'save'});if(!saved.saved)throw Error('Native save failed: '+saved.error);
  const savedProject=EditorContractCore.canonical(NativeIO.savedSnapshot),savedId=editorDB.snapshot.sceneObjects[0].id;
  if(!await SceneWorkspace.enable(true))throw Error('IO edit scene');
  SceneWorkspace.execute({action:'update',id:savedId,value:{name:'Changed after save'}});
  const changed=EditorContractCore.clone(editorDB.snapshot.gameSettings);
  changed.alkkagi.seed++;
  changed.alkkagi.newGame.custom.hp=200;
  changed.alkkagi.placements=[];
  SceneWorkspace.execute({action:'settings',value:changed});
  editPreviewColor([.75,.1,.2,1]);
  if(savedMaterialPreview()===beforePreview)throw Error('Edited material did not change preview pixels');
  const beforeCancel=editorDB.snapshot,beforeGame=game;
  const closeConfirm=window.confirm;window.confirm=()=>false;try{if(NativeIO.close()!==false||editorDB.snapshot!==beforeCancel)throw Error('Close discarded unsaved edits');}finally{window.confirm=closeConfirm;}
  const cancelled=await NativeIO.begin('open',{proofCase:'cancel'});if(!cancelled.cancelled||editorDB.snapshot!==beforeCancel||game!==beforeGame)throw Error('Cancelled open changed document');
  const invalid=await NativeIO.begin('open',{proofCase:'invalid'});if(!invalid.error||editorDB.snapshot!==beforeCancel||game!==beforeGame)throw Error('Failed open changed document');
  const opened=await NativeIO.begin('open',{proofCase:'open'});if(!opened.loaded||EditorContractCore.canonical(editorDB.snapshot)!==savedProject||game!==null)throw Error('Native reopen differs: '+(opened.error||'saved snapshot mismatch'));
  if(savedMaterialPreview()!==beforePreview)throw Error('Reopened material preview differs from saved preview');
  report('native-saved-settings-battle-replay');
  const afterOpen=await replay();
  if(afterOpen.generation<=beforeSave.generation||JSON.stringify(afterOpen.trace)!==JSON.stringify(beforeSave.trace)){
    throw Error('Reopened project does not reproduce the saved battle');
  }
  if(__nativeErrors.length)throw Error(__nativeErrors.join(' | '));
  chrome.webview.postMessage({kind:'proof',ok:true});
};

async function verifyNativePresentation(){
  projectEngine.stop();
  try{
    NativeViewTransition.begin();await setRendererMode('3d');
    for(let frame=0;frame<2;frame++)await new Promise((resolve,reject)=>requestAnimationFrame(()=>{
      try{
        boardDirty=true;if(!flushBoard(0))throw Error('Native RAF presentation absent');
        const view=renderer3D,gl=view.gl,old=gl.getParameter(gl.READ_FRAMEBUFFER_BINDING),pixels=new Uint8Array(64*64*4);
        try{gl.bindFramebuffer(gl.READ_FRAMEBUFFER,null);gl.readPixels(Math.floor(view.canvas.width/2)-32,Math.floor(view.canvas.height/2)-32,64,64,gl.RGBA,gl.UNSIGNED_BYTE,pixels);}
        finally{gl.bindFramebuffer(gl.READ_FRAMEBUFFER,old);}
        let light=0;for(let i=0;i<pixels.length;i+=4)if(pixels[i]+pixels[i+1]+pixels[i+2]>30)light++;
        if(gl.getError()!==gl.NO_ERROR||light<2048)throw Error('Native RAF output black at frame '+frame);
        resolve();
      }catch(error){reject(error);}
    }));
    const view=renderer3D,phase=game.s.phase,debug=debugEnabled;
    try{
      NativeViewTransition.cancel();game.s.phase='physics';view.prepareCamera(game,{snap:true});view.frustum=view.clipPlanes();
      if(game.s.units.some(u=>!Number.isFinite(view.projectedDiameter(u))||view.uiLevel(u)===0))throw Error('Native HUD dimensions depend on Web target');
      NativeViewTransition.begin();view.prepareCamera(game,{delta:.016});game.s.phase=phase;view.prepareCamera(game,{delta:.016});
      for(let i=0;i<40;i++)view.prepareCamera(game,{delta:.016});
      NativeViewTransition.pending.start=performance.now()-NativeViewTransition.duration-1;NativeViewTransition.pending.end=NativeViewTransition.pending.start+NativeViewTransition.duration;view.prepareCamera(game,{delta:.016});
      const eye=[...view.eye];NativeViewTransition.cancel();view.prepareCamera(game,{delta:.016});
      if(Math.hypot(...eye.map((n,i)=>n-view.eye[i]))>1e-4)throw Error('Native camera completion discontinuity');
      debugEnabled=true;renderDebug();
      if($('debug-counts').textContent.includes('—')||$('debug-render').textContent.startsWith('2D'))throw Error('Native diagnostics use Web target');
      const labels=view.buildGeometry(view.nativeFrame.displayGame,{effectAge:()=>0},true);
      if(labels.status.length||labels.aim.length||!labels.labels.length)throw Error('Native HP/aim duplicated in Web');
      const cadence={};let submissions=0;for(let i=0;i<30;i++)submissions+=+NativeFramePacer.take(cadence,(i+1)*16.6);
      if(submissions<28||submissions>30)throw Error('Near-60Hz cadence lost residual time');
      const jitter={};let stable=0;for(let i=0;i<600;i++)stable+=+NativeFramePacer.take(jitter,(i+1)*1000/60+(i%2?.1:-.1));
      if(stable!==600)throw Error('60Hz jitter repeated frames');
      const size=[view.canvas.width,view.canvas.height],material=EditorMaterials.material(editorDB.snapshot,{kind:'Master',id:'MM_Unlit'});
      view.beginPreview();
      try{
        view.resize(128,96,1);view.drawPreview({material});const pixels=view.nativePreviewFrame.pixels;
        view.drawPreview({material,yaw:.8});
        if(!view.target.nativeOnly||view.canvas.width!==size[0]||view.canvas.height!==size[1])throw Error('Native Preview allocated or resized Web output');
        if(view.nativePreviewFrame.pixels!==pixels)throw Error('Native Preview pixel owner not reused');
        const memory=view.memory();if(memory.previewTarget!==0||memory.nativePreviewTexture!==128*96*4||memory.nativeGpu<=0)throw Error('Native Preview memory domains missing');
        view.drawPreview({material:null});if(view.target.nativeOnly||!view.target.frame)throw Error('Preview Web fallback missing');
      }finally{view.endPreview();}
      if(view.canvas.width!==size[0]||view.canvas.height!==size[1])throw Error('Preview return size differs');
    }finally{game.s.phase=phase;debugEnabled=debug;NativeViewTransition.cancel();renderGame();}
  }finally{await finishNativeProofView('2d');projectEngine.start(animationFrame);}
}

async function runNativeSceneProof(){
  const check=(value,message)=>{if(!value)throw Error('Scene: '+message);};
  const priorConfirm=window.confirm;window.confirm=()=>true;
  try{
    check(await SceneWorkspace.enable(true),'editor open '+SceneWorkspace.status);
    await verifyNativeEditorLayout();
    const initial=editorDB.snapshot,settings={targetScore:5,winMessage:"승리",winConditionEnabled:true,...EditorContractCore.clone(initial.gameSettings)};
    settings.runtimeKind='alkkagi';settings.alkkagi=EditorContractCore.clone(AlkkagiProject.definition(initial));
    Object.assign(settings.alkkagi.newGame,{difficulty:'easy',startMode:'material',randomPlacement:false,localTwoPlayer:false,customPriority:false});
    Object.assign(settings.alkkagi.newGame.custom,{material:'fire',level:1,startCounts:{P:4,E:2},noise:false,hp:175,resistance:20,push:12,vmax:800,damping:2,restitution:.6});
    SceneWorkspace.execute({action:'settings',value:settings});
    const make=(id,name,kind,position,scale)=>{
      const p=editorDB.snapshot,record=SceneMesh.primitive(kind),{asset,existing}=EditMesh.assetForRecord(p,record);
      const object=SceneProject.object(id,kind);object.name=name;object.transform.position=position;object.transform.scale=scale;
      object.components=[{id:'mesh',type:'MeshRenderer',meshId:asset.id,materialAssignments:Object.fromEntries(asset.data.slots.map(slot=>[slot.id,EditorContractCore.clone(p.engineSettings.defaultMaterialRef)]))}];
      SceneWorkspace.execute({action:'create',object,...(!existing?{asset}:{})});return id;
    };
    const stone=make('native_scene_stone','Native Stone','cube',[-1.1,.2,1.4],[.35,.35,.35]);
    const field=make('native_scene_field','Native Field','cube',[0,-.15,0],[9.6,.2,6]);
    const select=(id,value)=>{const input=$(id);check(input,'control '+id);input.value=value;input.dispatchEvent(new Event('change',{bubbles:true}));};
    const toggle=(kind,value)=>{const input=$('scene-native-'+kind+'-toggle');check(input&&!input.disabled&&input.checked!==value,'toggle '+kind);input.click();check($('scene-native-'+kind+'-toggle').checked===value,'link '+kind+' '+SceneWorkspace.status);};
    SceneWorkspace.selected=[stone];SceneWorkspace.render();
    select('scene-native-stone-role','P:1');select('scene-native-stone-object',stone);toggle('stone',true);
    select('scene-native-field-object',field);toggle('field',true);
    for(const [sectionId,toggleId] of [['scene-bridge','scene-native-field-toggle'],['scene-visual','scene-native-stone-toggle']]){
      const summary=$(sectionId).querySelector(':scope>summary'),label=$(toggleId).closest('.scene-active-control');
      check(label?.parentElement===summary&&label.nextElementSibling?.classList.contains('scene-title-actions'),'header toggle layout');
    }
    const bound=editorDB.snapshot;
    check(bound.gameSettings.alkkagi.sceneBindings.fieldObjectId===field&&bound.gameSettings.alkkagi.sceneBindings.stoneObjectIds.includes(stone),'saved links');
    const previousGame=game;
    check(SceneWorkspace.play(),'Scene Play start '+SceneWorkspace.status);
    for(let i=0;i<200&&(SceneWorkspace.enabled||game===previousGame);i++)await new Promise(resolve=>setTimeout(resolve,10));
    check(!SceneWorkspace.enabled&&game?.nativeBaseline,'Scene Play finish '+SceneWorkspace.status);
    const unit=game.s.units.find(u=>u.side==='P'&&u.number===1);
    check(Math.abs(unit.x-370)<1e-4&&Math.abs(unit.y-440)<1e-4,'native placement '+unit?.x+','+unit?.y);
    check(game.s.units.filter(u=>u.side==='P').length===4&&game.s.units.filter(u=>u.side==='E').length===2,
          'edited starting counts');
    check(unit.hp===175&&unit.baseR===20&&unit.baseK===12&&unit.mat==='fire'&&
          game.s.teams.P.levels.fire===1&&game.s.teams.P.inventory.heal===1,'edited gameplay settings');
    check(game.nativeScene.field&&game.nativeScene.roles.includes('P:1')&&game.nativeScene.meshes===1,'native visuals');
    const before=nativeFrame(320,200,'3d'),overlay=nativeFrame(960,600,'2d',true);
    check(overlay.pixels.some((value,i)=>i%4===3&&value>0),'2D overlay pixels');
    drawBoard2D();
    check(NativeSceneStart.frame===NativeBoard.last&&NativeBoard.image?.data.some((value,index)=>index%4===3&&value>0),'Native 2D linked scene frame');
    const retained=NativeHost.call({op:'snapshot'});
    const request={op:'begin-game',seed:bound.gameSettings.alkkagi.seed,...NativeSceneStart.build(bound)};
    const mustReject=(patch,reason)=>{
      let rejected=false;try{NativeHost.call({...request,...patch});}catch{rejected=true;}
      const after=NativeHost.call({op:'snapshot'});
      check(rejected&&after.generation===retained.generation&&after.revision===retained.revision&&
            JSON.stringify(after.units)===JSON.stringify(retained.units)&&
            JSON.stringify(after.sceneBindings)===JSON.stringify(retained.sceneBindings),reason);
    };
    mustReject({settings:{...request.settings,damping:.4}},'out-of-range settings preserved the game');
    mustReject({placements:[{side:'P',number:1,x:420,y:440}]},'overlapping placement preserved the game');
    mustReject({placements:[{side:'P',number:1.5,x:360,y:440}]},'fractional slot preserved the game');
    const invalid=structuredClone(request.sceneBindings);invalid.stones[0].colors=[];
    mustReject({sceneBindings:invalid},'failed render bindings preserved the game');
    check(game.restart()&&game.actor().x===unit.x&&game.actor().hp===175&&game.s.teams.P.inventory.heal===1,
          'edited round restart');
    check(await SceneWorkspace.enable(true),'editor return');
    SceneWorkspace.selected=[stone];SceneWorkspace.render();toggle('stone',false);
    const unbound=nativeBaselineGame(editorDB.snapshot);
    check(!unbound.nativeScene.roles.length&&unbound.nativeScene.field,'native unlink');
    const colorBefore=nativeFrame(320,200,'3d');
    const project=editorDB.snapshot,component=project.sceneObjects.find(o=>o.id===field).components[0];
    const slot=project.assets.find(a=>a.id===component.meshId).data.slots[0].id,ref=component.materialAssignments[slot],material=EditorMaterials.material(project,ref);
    const command={type:ref.kind==='Master'?'value':'override',kind:ref.kind,id:ref.id,parameterId:material.masterId+'_color',schemaRevision:material.bundle.schemaRevision,value:[.95,.05,.05,1]};
    editorDB.commit(editorDB.prepare(command));
    game=nativeBaselineGame(editorDB.snapshot);
    const after=nativeFrame(320,200,'3d');
    check(after.pixels.some((value,i)=>value!==colorBefore.pixels[i]),'edited slot material reaches Native render');
    SceneWorkspace.render();toggle('field',false);
    const cleared=nativeBaselineGame(editorDB.snapshot);
    check(!cleared.nativeScene.field&&!cleared.nativeScene.roles.length&&cleared.nativeScene.meshes===0,'all links released');
    await SceneWorkspace.enable(false);
  }catch(error){throw Error(error.stack||error.message);}finally{window.confirm=priorConfirm;}
}

async function finishNativeProofView(mode){
  const ready=await setRendererMode(mode);if(!ready)return false;
  const deadline=performance.now()+2000;
  while(NativeViewTransition.active()){
    if(performance.now()>deadline)throw Error('Native view transition timed out');
    await new Promise(resolve=>requestAnimationFrame(()=>{flushBoard(0);resolve();}));
  }
  flushBoard(0);return true;
}
function verifyNativeDisplayContracts(){
  const host=$('fullscreen-host'),screen=$('play-screen'),background=$('background-color');
  const previousBackground=background.value,previousStyles=host.style.cssText;
  const previousFullscreen=host.classList.contains('window-fullscreen'),menu=NativeStartMenu;
  const {t, intro, leaving}=menu,previousMask=menu.mask.style.cssText;
  const sample=document.createElement('canvas');
  sample.width=sample.height=1;
  const ctx=sample.getContext('2d',{willReadFrequently:true});
  const marginColor=()=>{
    ctx.fillStyle=getComputedStyle(host).backgroundColor;ctx.fillRect(0,0,1,1);
    return [...ctx.getImageData(0,0,1,1).data].slice(0,3);
  };
  try{
    background.value='#315779';applyPlayTheme();
    const expectedColor=getComputedStyle(screen).backgroundColor;
    if(expectedColor!=='rgb(49, 87, 121)')throw Error('Play background did not update');
    for(const fullscreen of [false,true]){
      host.classList.toggle('window-fullscreen',fullscreen);
      for(const [width,height] of [[960,540],[960,720],[1080,480],[480,720]]){
        host.style.width=width+'px';host.style.height=height+'px';
        const outer=host.getBoundingClientRect(),inner=screen.getBoundingClientRect();
        const wantedWidth=Math.min(width,height*16/9),wantedHeight=wantedWidth*9/16;
        const near=(a,b)=>Math.abs(a-b)<.1;
        if(!near(inner.width,wantedWidth)||!near(inner.height,wantedHeight)||
           !near(inner.x-outer.x,(width-wantedWidth)/2)||!near(inner.y-outer.y,(height-wantedHeight)/2))
          throw Error('Play viewport fit differs for '+width+'×'+height);
        const g={cx:inner.width/2,cy:inner.height/2,u:inner.width/1920};
        const [first,last]=menu.iris,mid=(first+last)/2;
        const cases=[
          [true,false,first,[0,0,0]],
          [true,true,mid,[24.5,43.5,60.5]],
          [false,false,first,[49,87,121]],
          [false,false,mid,[24.5,43.5,60.5]],
          [false,false,last,[0,0,0]],
          [false,true,mid,[24.5,43.5,60.5]],
          [false,true,first,[49,87,121]]
        ];
        for(const [isIntro,isLeaving,at,color] of cases){
          Object.assign(menu,{t:at,intro:isIntro,leaving:isLeaving});menu.paintIris(g);
          if(marginColor().some((channel,i)=>Math.abs(channel-color[i])>1))throw Error('Play margin did not follow the iris');
        }
        if(getComputedStyle(screen).backgroundColor!==expectedColor)throw Error('Menu changed the game background');
      }
    }
  }finally{
    host.style.cssText=previousStyles;
    host.classList.toggle('window-fullscreen',previousFullscreen);
    Object.assign(menu,{t,intro,leaving});menu.mask.style.cssText=previousMask;
    background.value=previousBackground;applyPlayTheme();
  }
  for(const mode of ['2d','3d']){
    const p={mode,alphaFrom:mode==='2d'?0:1,fadeStart:mode==='2d'?120:0,fadeEnd:mode==='2d'?300:180};
    const start=NativeViewTransition.opacity(p,p.fadeStart),middle=NativeViewTransition.opacity(p,(p.fadeStart+p.fadeEnd)/2),end=NativeViewTransition.opacity(p,p.fadeEnd);
    if(start!==p.alphaFrom||Math.abs(middle-.5)>1e-9||end!==(mode==='2d'?1:0))throw Error('Render overlap endpoints');
    const reverse={mode:mode==='2d'?'3d':'2d',alphaFrom:middle,fadeStart:100,fadeEnd:280};
    if(NativeViewTransition.opacity(reverse,100)!==middle)throw Error('Render overlap reversal continuity');
  }
  for(const hz of [60,144]){
    const state={costMs:9};let frames=0;for(let i=0;i<hz;i++)frames+=Number(NativeFramePacer.take(state,i*1000/hz));
    if(frames<Math.min(hz,110))throw Error('Measured cost must not halve display cadence');
  }
  for(const hz of [60,120,144,240]){
    const state={};for(let i=0;i<hz;i++){
      const at=i*1000/hz;
      if(!NativeFramePacer.take(state,at)||NativeFramePacer.take(state,at))throw Error('Display cadence must follow RAF once');
    }
  }
  const packet={origin:{eye:[0,10,0],target:[0,0,0],offset:0},destination:{eye:[-2.4,1.26,3.57846],target:[-2.4,.06,1.5],offset:.3},segmentDuration:300};
  for(const progress of [0,.25,.5,.75,1]){
    const frame=NativeViewTransition.blend({...packet,progress});
    if(frame.target[2]<0||frame.target[2]>1.5||frame.eye.some(v=>!Number.isFinite(v)))throw Error('Aim camera target detour');
  }
  for(const progress of [0,1]){const motion=NativeViewTransition.trajectory({...packet,progress});if([...motion.velocity,...motion.acceleration].some(v=>Math.abs(v)>1e-8))throw Error('Camera endpoint motion');}
}

async function verifyNativeEditorLayout(){
  if(!SceneWorkspace.enabled||!SceneWorkspace.redrawLayout())throw Error('Editor frame unavailable');
  const camera=JSON.stringify(SceneWorkspace.camera),selection=JSON.stringify(SceneWorkspace.selected),project=editorDB.snapshot,draw=renderer3D.draw;
  let battleDraws=0;renderer3D.draw=function(){battleDraws++;return draw.apply(this,arguments);};
  try{
    NativeInput.beforeLayout();NativeInput.settleLayout();const deadline=performance.now()+2500;
    while(NativeInput.layoutPending&&performance.now()<deadline)await new Promise(resolve=>requestAnimationFrame(resolve));
    if(NativeInput.layoutPending||battleDraws||!renderer3D.renderView.includes('B')||JSON.stringify(SceneWorkspace.camera)!==camera||JSON.stringify(SceneWorkspace.selected)!==selection||editorDB.snapshot!==project)throw Error('Editor layout changed view or document');
  }finally{renderer3D.draw=draw;}
}
