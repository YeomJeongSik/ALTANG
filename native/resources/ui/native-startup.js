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
  chrome.webview.postMessage({kind:'proof-step',step:'initial-state'});
  const initial=NativeHost.call({op:'initial-state'});
  if(initial.first!=='P'||initial.units.length!==6||initial.units.some(u=>u.hp!==100))throw Error('Initial state differs');
  chrome.webview.postMessage({kind:'proof-step',step:'native-frames'});
  const a=nativeFrame(320,200,'2d'),b=nativeFrame(320,200,'3d');
  if(a.pixels.every((value,i)=>value===b.pixels[i]))throw Error('Projection did not change');
  let rejected=false;try{NativeHost.call({op:'view',mode:'bad',width:320,height:200});}catch{rejected=true;}
  if(!rejected)throw Error('Invalid mode accepted');
  chrome.webview.postMessage({kind:'proof-step',step:'start-normal'});
  startNormal();if(!game?.nativeBaseline||game.s.units.length!==6)throw Error('Native game adapter not connected');
  chrome.webview.postMessage({kind:'proof-step',step:'renderer-mode'});
  NativeHost.call({op:'input-focus',active:true});
  const capture={runtimeFocused:true},press=NativeHost.call({op:'input-key',key:'Fire',down:true,capture}),repeat=NativeHost.call({op:'input-key',key:'Fire',down:true,repeat:true,capture});
  NativeHost.call({op:'input-key',key:'Fire',down:false,capture});
  if(press.intent!=='Fire'||repeat.intent!==null)throw Error('Input edge/repeat differs');
  const center=NativeHost.call({op:'input-point',mode:'2d',x:960,y:540,width:1920,height:1080}).point;
  const projected=NativeHost.call({op:'input-point',mode:'3d',x:480,y:300,width:960,height:600}).point;
  if(center[0]!==480||center[1]!==300||Math.abs(projected[0]-480)>.05||Math.abs(projected[1]-300)>.05)throw Error('Input coordinate differs');
  const command={op:'input-command',generation:game.nativeGeneration,id:100,actor:game.s.actorId,kind:'Fire'},queued=NativeHost.call(command),duplicate=NativeHost.call(command);
  if(!queued.queued||queued.accepted!==false||!duplicate.duplicate||duplicate.pending!==1)throw Error('Input handoff differs');
  await Promise.race([setRendererMode('3d'),new Promise((_,reject)=>setTimeout(()=>reject(Error('3D mode initialization timed out')),8000))]);
  renderer3D.draw(game,{});
  if(!renderer3D?.nativeFrameCount)throw Error('Native display not connected');
  if(!renderer3D.nativeHudVertices)throw Error('Native HUD geometry missing');
  const stable=NativeHost.call({op:'snapshot'}),copy=structuredClone(stable),oldUnit=game.s.units[0];copy.revision++;copy.units[0].x+=20;copy.units[0].hp-=10;copy.first='E';copy.actorId=copy.units.find(u=>u.side==='E').id;copy.angle=45;copy.power=.75;copy.gauge.power=.75;
  if(!game.applyNativeFrame(copy)||game.s.units[0]!==oldUnit||game.s.units[0].x!==copy.units[0].x||game.s.units[0].hp!==90||game.maxHP(game.s.units[0])!==100||game.s.firstSide!=='E'||game.s.angle!==45||game.s.power!==.75)throw Error('Snapshot HUD update differs');
  if(game.applyNativeFrame(stable))throw Error('Stale snapshot accepted');
  renderGame();renderer3D.draw(game,{});if(!renderer3D.nativeHudVertices)throw Error('Updated HUD missing');
  const aiming=structuredClone(copy);aiming.revision++;aiming.first='P';aiming.actorId=aiming.units.find(u=>u.side==='P').id;aiming.paused=false;aiming.gameplayConnected=true;aiming.phase='aim';
  game.applyNativeFrame(aiming);NativeInput.sequence=100;const priorAngle=game.s.angle;
  if(!setAimAngle(90)||game.s.angle!==priorAngle||!game.lastNativeInput.queued)throw Error('Aim transport mutated display state');
  cancelAim();if(game.s.phase!=='aim'||!game.lastNativeInput.queued)throw Error('Cancel transport mutated display state');
  startNormal();await setRendererMode('3d');renderer3D.draw(game,{});
  if(__nativeErrors.length)throw Error(__nativeErrors.join(' | '));
  chrome.webview.postMessage({kind:'proof',ok:true});
};
