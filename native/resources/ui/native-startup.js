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
  if(__nativeErrors.length)throw Error(__nativeErrors.join(' | '));
  chrome.webview.postMessage({kind:'proof',ok:true});
};
