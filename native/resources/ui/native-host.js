'use strict';
globalThis.__nativeErrors=[];
addEventListener('error',e=>__nativeErrors.push(String(e.message)));
addEventListener('unhandledrejection',e=>__nativeErrors.push(String(e.reason?.message||e.reason)));
const NativeHost={call(request){const reply=JSON.parse(chrome.webview.hostObjects.sync.altang.request(JSON.stringify(request)));if(!reply.ok)throw Error(reply.error||'Native request failed');return reply;}};
function nativeBaselineGame(options={}){
  if(options.mode&&options.mode!=='normal')throw Error('현재는 기준 전장 미리보기를 지원합니다.');
  const view=new AlkkagiCore.Game(options),initial=NativeHost.call({op:'begin-game'}),bySide={P:0,E:0};
  const templates={P:view.s.units.filter(u=>u.side==='P'),E:view.s.units.filter(u=>u.side==='E')};
  view.s.units=initial.units.map(unit=>({...templates[unit.side][bySide[unit.side]++],...unit,baseHP:unit.hp}));
  view.nativeGeneration=initial.generation;NativeInput.sequence=0;
  view.queueNative=(kind,payload={})=>NativeInput.submit(view,kind,payload);
  view.s.actorId=view.s.units.find(u=>u.side===initial.first).id;view.s.firstSide=initial.first;
  view.s.paused=true;view.nativeBaseline=true;
  // Only state/display transport is connected here; later battle commands use the game service.
  view.step=()=>{};view.launch=()=>false;view.launchTimed=()=>false;view.useActive=()=>false;
  view.pause=()=>{view.s.paused=true;};view.resume=()=>{};
  return view;
}
function nativeFrame(width,height,mode){
  const frame=NativeHost.call({op:'view',mode,width,height}),binary=atob(frame.rgba),pixels=new Uint8Array(binary.length);
  for(let i=0;i<binary.length;i++)pixels[i]=binary.charCodeAt(i);
  if(pixels.length!==width*height*4)throw Error('Native frame size differs');return {...frame,pixels};
}
