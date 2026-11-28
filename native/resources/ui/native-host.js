'use strict';
globalThis.__nativeErrors=[];
addEventListener('error',e=>__nativeErrors.push(String(e.message)));
addEventListener('unhandledrejection',e=>__nativeErrors.push(String(e.reason?.message||e.reason)));
const NativeHost={call(request){const reply=JSON.parse(chrome.webview.hostObjects.sync.altang.request(JSON.stringify(request)));if(!reply.ok)throw Error(reply.error||'Native request failed');return reply;}};
function nativeBaselineGame(options={}){
  if(options.mode&&options.mode!=='normal')throw Error('현재는 기준 전장 미리보기를 지원합니다.');
  const view=new AlkkagiCore.Game(options),initial=NativeHost.call({op:'begin-game'});
  view.nativeBaseline=true;view.nativeUnits=new Map();view.nativeGeneration=0;view.nativeRevision=0;NativeInput.sequence=0;
  view.queueNative=(kind,payload={})=>NativeInput.submit(view,kind,payload);
  view.applyNativeFrame=frame=>{
    if(!Number.isSafeInteger(frame.generation)||!Number.isSafeInteger(frame.revision)||frame.generation<1||frame.revision<1||!Array.isArray(frame.units)||frame.units.length>20)throw Error('Native frame scope');
    if(frame.generation<view.nativeGeneration||frame.generation===view.nativeGeneration&&frame.revision<=view.nativeRevision)return false;
    const ids=new Set();
    for(const u of frame.units){if(!Number.isSafeInteger(u.id)||u.id<1||ids.has(u.id)||!['P','E'].includes(u.side)||![u.x,u.y,u.r,u.hp,u.maxHP].every(Number.isFinite)||u.r<=0||u.maxHP<=0)throw Error('Native frame unit');ids.add(u.id);}
    if(frame.actorId&&!ids.has(frame.actorId)||![frame.angle,frame.power,frame.clock].every(Number.isFinite))throw Error('Native frame HUD');
    const replacement=frame.generation!==view.nativeGeneration;
    const templates={P:view.s.units.filter(u=>u.side==='P'),E:view.s.units.filter(u=>u.side==='E')},counts={P:0,E:0},next=new Map();
    const units=frame.units.map(record=>{
      const number=++counts[record.side],old=!replacement&&view.nativeUnits.get(record.id);
      const unit=old||{...templates[record.side][number-1],number,vx:0,vy:0,mat:'none',buffs:{push:0,resist:0},corrosion:null,shock:null};
      Object.assign(unit,record,{number,nativeMaxHP:record.maxHP,baseHP:record.maxHP});next.set(record.id,unit);return unit;
    });
    view.nativeUnits=next;view.s.units=units;Object.assign(view.s,{actorId:frame.actorId,firstSide:frame.first,phase:frame.phase,paused:frame.paused,angle:frame.angle,power:frame.power,clock:frame.clock,ticks:frame.tick});
    view.nativeGauge=frame.gauge;view.nativeGeneration=frame.generation;view.nativeRevision=frame.revision;view.nativeConnected=frame.gameplayConnected;return true;
  };
  view.pullNative=()=>view.applyNativeFrame(NativeHost.call({op:'snapshot'}));
  view.maxHP=unit=>unit.nativeMaxHP;
  for(const method of ['restart','restartStage','nextStage','confirmReward','useActive'])view[method]=()=>false;
  view.step=()=>{};view.launch=()=>view.queueNative('Fire');view.launchTimed=view.launch;
  view.pause=()=>view.s.paused?false:view.queueNative('Pause');view.resume=()=>view.s.paused?view.queueNative('Resume'):false;
  view.applyNativeFrame(initial);return view;
}
function nativeFrame(width,height,mode){
  const frame=NativeHost.call({op:'view',mode,width,height}),binary=atob(frame.rgba),pixels=new Uint8Array(binary.length);
  for(let i=0;i<binary.length;i++)pixels[i]=binary.charCodeAt(i);
  if(pixels.length!==width*height*4)throw Error('Native frame size differs');return {...frame,pixels};
}
