'use strict';
globalThis.__nativeErrors=[];
addEventListener('error',e=>__nativeErrors.push(String(e.error?.stack||e.message||('Resource load failed: '+(e.target?.src||e.target?.href||'unknown')))),true);
addEventListener('unhandledrejection',e=>__nativeErrors.push(String(e.reason?.stack||e.reason?.message||e.reason)));
const NativeHost={call(request){
  if(['view','view-2d','scene-render','preview-material','rig-preview'].includes(request.op)&&NativePixels.buffer)request={...request,pixelBuffer:NativePixels.id};
  const invoke=value=>{const result=JSON.parse(chrome.webview.hostObjects.sync.altang.request(JSON.stringify(value)));if(result.renderMemory)this.renderMemory=result.renderMemory;return result;};
  const start=performance.now();let reply;
  try{reply=invoke(NativeTransfer.prepare(request));if(!reply.ok&&reply.error==='NATIVE_REFERENCE_STALE'){NativeTransfer.reset();reply=invoke(request);}if(!reply.ok)throw Error(reply.error||'Native request failed');NativeTransfer.accepted(request,reply);if(Number.isSafeInteger(reply.generation))this.generation=reply.generation;return reply;}
  finally{this.timings??={};this.timings[request.op]=performance.now()-start;}
}};
// Presentation fields follow Project-ALTANG's NativeGame reward snapshot.
function nativeRewardState(frame){
  const p=frame.progression;
  if(p==null)return {available:false,stage:1,rewardSide:'P',choices:[],rewardSelected:false,rewardKey:null,nativeView:{rewards:[]}};
  const fail=()=>{throw Error('Native reward snapshot');},key=value=>typeof value==='string'&&/^[a-z0-9_|-]{1,80}$/.test(value);
  if(!Number.isSafeInteger(p.stage)||p.stage<1||p.rewardSide!=='P'||!Array.isArray(p.choices)||p.choices.length>3||typeof p.rewardSelected!=='boolean'||!Array.isArray(p.nativeView?.rewards))fail();
  if(p.teams){for(const team of ['P','E']){
    const t=p.teams[team];if(!t||!['hp','resistance','push','angle','power'].every(k=>Number.isFinite(t[k])&&t[k]>=0))fail();
    if(!['hp','resistance','push','accuracy'].every(k=>Number.isInteger(t.grades?.[k])&&t.grades[k]>=0&&t.grades[k]<=4)||
       !AlkkagiCore.MATERIALS.every(k=>Number.isInteger(t.levels?.[k])&&t.levels[k]>=0&&t.levels[k]<=3)||
       !['heal','push','resist'].every(k=>Number.isInteger(t.inventory?.[k])&&t.inventory[k]>=0&&t.inventory[k]<=3))fail();
  }}
  const keys=new Set();
  for(const c of p.choices){
    if(!key(c.key)||keys.has(c.key)||!['hp','resistance','push','accuracy','material','level','clone','charge'].includes(c.kind)||!Number.isInteger(c.grade)||c.grade<0||c.grade>3||typeof c.detail!=='string')fail();
    if(['material','level'].includes(c.kind)?!AlkkagiCore.MATERIALS.includes(c.detail):c.kind==='charge'?!['heal','push','resist'].includes(c.detail):c.detail!=='')fail();
    if(c.baseGrade!==undefined&&(!Number.isInteger(c.baseGrade)||c.baseGrade<0||c.baseGrade>4))fail();
    keys.add(c.key);
  }
  if(p.rewardKey!==null&&(!p.rewardSelected||!keys.has(p.rewardKey)))fail();
  const mapped=new Set();
  for(const entry of p.nativeView.rewards){
    if(!keys.has(entry.key)||mapped.has(entry.key)||!Array.isArray(entry.targets)||entry.targets.length>10)fail();
    const ids=new Set();
    for(const t of entry.targets){if(!Number.isSafeInteger(t.id)||ids.has(t.id)||!frame.units.some(u=>u.id===t.id&&u.side===p.rewardSide))fail();ids.add(t.id);}
    mapped.add(entry.key);
  }
  if(mapped.size!==keys.size)fail();
  return {available:true,stage:p.stage,rewardSide:p.rewardSide,choices:structuredClone(p.choices),rewardSelected:p.rewardSelected,rewardKey:p.rewardKey,nativeView:structuredClone(p.nativeView),teams:p.teams?structuredClone(p.teams):null};
}
function nativeBaselineGame(input={}){
  const start=NativeSceneStart.build(input),options=start.options;
  NativeModes.validate(options);
  const request={op:'begin-game',seed:options.seed,sceneBindings:start.sceneBindings,preserveCurrent:options.mode==='material'&&typeof game!=='undefined'&&game?.nativeBaseline&&game.s.mode==='normal'};
  if(start.settings)Object.assign(request,{settings:start.settings,placements:start.placements});
  if(options.campaign)request.campaign=options.campaign;
  const view=new AlkkagiCore.Game(options),initial=NativeHost.call(request);
  view.nativeVisualSource=input?.sceneObjects?input:null;
  NativeBattleAudio.attach(view,input);
  view.nativeBaseline=true;view.nativeUnits=new Map();view.nativeNumbers=new Map();view.nativeGeneration=0;view.nativeRevision=0;NativeInput.sequence=0;
  view.queueNative=(kind,payload={})=>NativeInput.submit(view,kind,payload);
  view.applyNativeFrame=(frame,{force=false}={})=>{
    if(!Number.isSafeInteger(frame.generation)||!Number.isSafeInteger(frame.revision)||frame.generation<1||frame.revision<1||!Array.isArray(frame.units)||frame.units.length>20)throw Error('Native frame scope');
    if(frame.generation<view.nativeGeneration||frame.generation===view.nativeGeneration&&(frame.revision<view.nativeRevision||frame.revision===view.nativeRevision&&!force))return false;
    const ids=new Set();
    for(const u of frame.units){if(!Number.isSafeInteger(u.id)||u.id<1||ids.has(u.id)||!['P','E'].includes(u.side)||![u.x,u.y,u.r,u.hp,u.maxHP,u.vx,u.vy].every(Number.isFinite)||u.r<=0||u.maxHP<=0)throw Error('Native frame unit');ids.add(u.id);}
    if(frame.actorId&&!ids.has(frame.actorId)||![frame.angle,frame.power,frame.clock].every(Number.isFinite))throw Error('Native frame HUD');
    const reward=nativeRewardState(frame);
    if(view.nativeGeneration>0&&reward.stage!==view.s.stage)NativeInput.blockStageClick(view);
    const replacement=frame.generation!==view.nativeGeneration;
    const motion=NativeInput.aimMotion;
    const localAim=motion?.game===view&&motion.generation===frame.generation&&motion.actor===frame.actorId&&motion.round===frame.round&&motion.cursor===frame.cursor&&!frame.paused&&['prepare','aim'].includes(frame.phase);
    if(localAim&&Math.abs(((motion.target-motion.angle+540)%360)-180)<.001&&Math.abs(((frame.angle-motion.angle+540)%360)-180)<.001)NativeInput.aimMotion=null;
    if(replacement||frame.phase==='lost'&&view.s.phase!=='lost')lossDismissed=false;
    if(replacement||frame.round!==view.s.round||frame.cursor!==view.s.cursor||frame.actorId!==view.s.actorId){view.s.timing=null;view.nativeDisplayedGauge=null;view.nativePresentedGauge=null;}
    const templates={P:view.s.units.filter(u=>u.side==='P'),E:view.s.units.filter(u=>u.side==='E')},next=new Map();
    if(replacement){view.nativeNumbers.clear();view.nativeCounts={P:0,E:0};}
    const units=frame.units.map(record=>{
      if(Number.isSafeInteger(record.number)&&record.number>0){view.nativeNumbers.set(record.id,record.number);view.nativeCounts[record.side]=Math.max(view.nativeCounts[record.side],record.number);}
      else if(!view.nativeNumbers.has(record.id))view.nativeNumbers.set(record.id,++view.nativeCounts[record.side]);
      const number=view.nativeNumbers.get(record.id),old=!replacement&&view.nativeUnits.get(record.id);
      const unit=old||{...templates[record.side][number-1],number,vx:0,vy:0,mat:'none',buffs:{push:0,resist:0},corrosion:null,shock:null};
      Object.assign(unit,record,{number,nativeMaxHP:record.maxHP,baseHP:record.baseHP??record.maxHP});next.set(record.id,unit);return unit;
    });
    if(frame.damageStats){
      for(const key of ['P','E','stageP','stageE','outP','outE'])if(!Number.isFinite(frame.damageStats[key])||frame.damageStats[key]<0)throw Error('Native damage statistics');
      view.s.stats={...frame.damageStats};view.s.nativeStatsUnavailable=false;
    }else view.s.nativeStatsUnavailable=true;
    view.s.log=frame.log||[];
    view.nativeProgressionAvailable=reward.available;
    Object.assign(view.s,{stage:reward.stage,rewardSide:reward.rewardSide,choices:reward.choices,rewardSelected:reward.rewardSelected,rewardKey:reward.rewardKey,nativeView:reward.nativeView});
    if(reward.teams)view.s.teams=reward.teams;
    if(replacement){view.nativeRewardError='';NativeInput.sequence=0;}
    view.nativeUnits=next;view.s.units=units;Object.assign(view.s,{actorId:frame.actorId,firstSide:frame.first,phase:frame.phase,paused:frame.paused,angle:frame.angle,power:frame.power,clock:frame.clock,ticks:frame.tick,round:frame.round,queue:frame.queue,cursor:frame.cursor});
    if(localAim)view.s.angle=motion.angle;
    if(frame.nativeOptions)Object.assign(view.s.config,frame.nativeOptions);
    if(frame.campaignDifficulty)view.s.difficulty=frame.campaignDifficulty;
    if(replacement)view.nativeEffects=new Map();
    const nextEffects=new Map();
    view.s.effects=(frame.effects||[]).map(effect=>{
      const previous=view.nativeEffects?.get(effect.nativeSequence),stable=previous?Object.assign(previous,effect):effect;
      if(effect.nativeSequence)nextEffects.set(effect.nativeSequence,stable);return stable;
    });
    view.nativeEffects=nextEffects;view.s.actionId=frame.round+':'+frame.cursor;
    for(const effect of view.s.effects)outEffectAges.set(effect,frame.effectAges?.[String(effect.nativeSequence)]||0);
    const p=frame.presentation;bossDirector=p?.active&&frame.phase!=='lost'?{key:p.id,x:p.x,y:p.y,r:38,elapsed:p.elapsed,duration:p.duration,scale:p.scale}:null;
    view.nativeScene=frame.sceneBindings;
    view.nativeMagneticFields=(frame.magneticFields||[]).map(field=>({...field,members:field.points}));
    view.nativeGauge=frame.gauge;view.nativeGeneration=frame.generation;view.nativeRevision=frame.revision;view.nativeConnected=frame.gameplayConnected;return true;
  };
  view.magneticFields=()=>view.nativeMagneticFields||[];
  view.pullNative=(paced=false)=>{
    view.nativePoll??={};if(paced&&!NativeFramePacer.take(view.nativePoll,NativeFramePacer.now()))return false;
    return view.applyNativeFrame(NativeHost.call({op:'snapshot'}));
  };
  view.maxHP=unit=>unit.nativeMaxHP;
  view.resistance=unit=>unit.nativeResistance;view.mass=unit=>unit.nativeMass;
  view.s.nativeStatsUnavailable=true;view.s.log=[];
  view.restart=()=>{
    const frame=NativeHost.call({op:'restart-round'});
    NativeInput.sequence=0;
    return view.applyNativeFrame(frame);
  };
  view.targets=card=>(view.s.nativeView.rewards.find(r=>r.key===card.key)?.targets||[]).map(t=>view.nativeUnits.get(t.id));
  view.swapPriorities=(fromId,toId)=>view.progressionCommand('SwapPriorities',{fromId,toId});
  view.confirmPriorities=()=>view.progressionCommand('ConfirmPriorities');
  view.progressionCommand=(kind,payload={})=>{
    try{
      const expected={generation:view.nativeGeneration,revision:view.nativeRevision};
      const frame=NativeHost.call({op:'progress-command',kind,payload,expected});
      if(typeof frame.accepted!=='boolean'||frame.accepted&&(frame.generation<expected.generation||frame.generation===expected.generation&&frame.revision<=expected.revision))throw Error('Native reward receipt');
      const changed=view.applyNativeFrame(frame);
      const order=kind==='SwapPriorities'||kind==='ConfirmPriorities';
      view.nativeRewardError=frame.accepted?'':order?'순서 요청이 적용되지 않았습니다. 현재 순서 편집 상태를 확인하세요.':frame.reason==='PROGRESSION_UNAVAILABLE'?'현재 버전에서는 보상 진행을 사용할 수 없습니다.':'보상 요청이 적용되지 않았습니다. 현재 선택을 확인하세요.';
      if(!frame.accepted&&typeof renderRewards==='function')renderRewards();
      return frame.accepted&&changed;
    }catch(error){
      view.nativeRewardError=String(error.message).includes('CAMPAIGN_SAVE_FAILED')?'게임 진행을 저장하지 못했습니다. 보상 선택을 다시 시도하세요.':(kind==='SwapPriorities'||kind==='ConfirmPriorities'?'순서':'보상')+' 요청을 완료하지 못했습니다. 다시 시도하세요.';
      if(typeof renderRewards==='function')renderRewards();
      return false;
    }
  };
  view.confirmReward=(key,targetId=0)=>{
    const card=view.s.choices.find(c=>c.key===key);
    if(!view.nativeProgressionAvailable||view.s.phase!=='won'||view.s.rewardSelected||!card)return false;
    if(['clone','material'].includes(card.kind)?!view.targets(card).some(u=>u.id===targetId):targetId!==0)return false;
    return view.progressionCommand('ConfirmReward',{key,targetId});
  };
  view.nextStage=()=>view.nativeProgressionAvailable&&view.s.phase==='won'&&view.s.rewardSelected?view.progressionCommand('NextStage'):false;
  view.advanceRewardTeam=()=>false;
  view.useActive=type=>view.progressionCommand('UseActive',{type,actorId:view.s.actorId});
  view.restartStage=()=>false;
  view.step=()=>{};view.launch=()=>view.queueNative('Fire');view.launchTimed=view.launch;
  view.pause=()=>{if(view.s.phase==='order')return false;if(view.nativeGeneration!==NativeHost.generation){view.s.paused=true;return false;}if(view.s.paused)return false;const queued=view.queueNative('Pause');if(queued)view.s.paused=true;return queued;};view.resume=()=>view.s.phase!=='order'&&view.s.paused?view.queueNative('Resume'):false;
  view.applyNativeFrame(initial);return view;
}
function nativeFrame(width,height,mode,overlayOnly=false,visual={}){
  const start=performance.now();
  const frame=NativeHost.call({op:'view',mode,width,height,overlayOnly,graphics:appliedGraphics,background:visual.background||editorDB.initialSettings.presentation.background,reduced:!!visual.reduced,snap:!!visual.snap,...(visual.camera?{camera:visual.camera}:{}),...(visual.transition?{transition:visual.transition}:{}),...(visual.presentation?{presentation:visual.presentation}:{}),...(visual.snapshotRevision?{generation:game.nativeGeneration,snapshotRevision:visual.snapshotRevision}:{}),bottomUp:mode==='3d',...(visual.pixelScope?{pixelScope:visual.pixelScope,pixelKey:visual.pixelKey,asyncPixels:!!visual.asyncPixels}:{})});
  if(frame.pending)return null;
  const copied=performance.now(),bytes=width*height*4;
  frame.pixels=NativePixels.read(frame,visual.pixelDestination?.length===bytes?visual.pixelDestination:null);
  frame.receivedAt=performance.now();frame.timings={...frame.timings,rpcMs:copied-start,copyMs:frame.receivedAt-copied,bytes};return frame;
}
