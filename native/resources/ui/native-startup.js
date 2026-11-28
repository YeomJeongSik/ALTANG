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
    const rect=canvas.getBoundingClientRect(),viewport=visibleBoardViewport(rect.width,rect.height);
    canvas.dispatchEvent(new PointerEvent('pointermove',{
      bubbles:true,isPrimary:true,
      clientX:rect.left+viewport.x+x*viewport.scale,clientY:rect.top+viewport.y+y*viewport.scale
    }));
  };

  report('initial-state-and-projection');
  const initial=NativeHost.call({op:'initial-state'});
  if(initial.first!=='P'||initial.units.length!==6||initial.units.some(u=>u.hp!==100))throw Error('Initial state differs');
  const a=nativeFrame(320,200,'2d'),b=nativeFrame(320,200,'3d');
  if(a.pixels.every((value,i)=>value===b.pixels[i]))throw Error('Projection did not change');

  report('keyboard-pointer-and-pause');
  startNormal();
  if(!game?.nativeBaseline||!game.nativeConnected||game.s.units.length!==6)throw Error('Native game adapter not connected');
  await setRendererMode('2d');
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
  key('Space',' ');
  const fired=advance(1,true);
  if(fired.phase!=='physics'||fired.units[0].y===aimed.units[0].y)throw Error('Keyboard fire did not move the native stone');

  const sequence=NativeInput.sequence;
  key('Space',' ');
  if(NativeInput.sequence!==sequence)throw Error('Fire was queued while a stone was already moving');
  const staleActor={op:'input-command',generation:game.nativeGeneration,id:++NativeInput.sequence,actor:999,kind:'Fire'};
  if(!NativeHost.call(staleActor).queued||!NativeHost.call(staleActor).duplicate||
     advance().phase!=='physics')throw Error('Stale actor or duplicate command was not ignored');

  report('native-ai-hp-and-victory');
  const fixture=NativeHost.call({op:'proof-battle'});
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
  key('Space',' ');
  let result=advance();
  for(let i=0;i<50&&result.phase==='physics';i++)result=advance(16);
  renderGame();
  if(result.phase!=='won'||result.units.some(u=>u.side==='E')||
     $('rewards').hidden||$('rewards').querySelectorAll('[data-reward]').length!==3)throw Error('Victory result did not reach the HUD');

  report('native-reward-selection-and-stage-transition');
  const won=NativeHost.call({op:'snapshot'}),scope={generation:won.generation,revision:won.revision};
  const premature=NativeHost.call({op:'progress-command',kind:'NextStage',payload:{},expected:scope});
  if(premature.accepted||premature.revision!==won.revision||premature.progression.stage!==1)throw Error('Premature transition changed battle');
  const card=game.s.choices.find(c=>c.kind==='hp')||game.s.choices[0];
  let button=$('rewards').querySelector('[data-reward="'+card.key+'"]');button.click();
  if(game.s.rewardSelected)throw Error('Reward applied on first click');
  $('rewards').querySelector('[data-reward="'+card.key+'"]').click();
  if(['clone','material'].includes(card.kind)){
    if(game.confirmReward(card.key,999))throw Error('Invalid target accepted');
    const targets=game.targets(card),buttons=$('rewards').querySelectorAll('[data-target]');
    if(!targets.length||buttons.length!==targets.length)throw Error('Native reward targets differ');
    buttons[0].click();if(game.s.rewardSelected)throw Error('Target applied on first click');
    $('rewards').querySelector('[data-target="'+targets[0].id+'"]').click();
  }
  if(!game.s.rewardSelected||game.s.rewardKey!==card.key||$('next-stage').disabled||game.confirmReward(card.key))throw Error('Native reward confirmation differs');
  const selected=NativeHost.call({op:'snapshot'}),survivors=selected.units.filter(u=>u.side==='P').sort((a,b)=>b.priority-a.priority||a.id-b.id);
  const duplicate=NativeHost.call({op:'progress-command',kind:'ConfirmReward',payload:{key:card.key,targetId:0},expected:scope});
  if(duplicate.accepted||duplicate.reason!=='PROGRESSION_STALE'||duplicate.revision!==selected.revision)throw Error('Duplicate reward changed battle');
  $('next-stage').click();
  const players=game.s.units.filter(u=>u.side==='P');
  if(game.s.stage!==2||game.nativeGeneration<=won.generation||game.s.phase!=='prepare'||!$('rewards').hidden||NativeInput.sequence!==0||players.length!==survivors.length)throw Error('Native stage transition not displayed');
  if(players.some((u,i)=>u.mat!==survivors[i].mat||u.baseHP!==survivors[i].baseHP||u.hp!==u.nativeMaxHP))throw Error('Survivor growth differs after transition');
  if(game.s.units.filter(u=>u.side==='E').length!==3||pendingCardKey!==null||pendingTarget!==null)throw Error('New stage roster or selection differs');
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
  await setRendererMode('2d');
  game.applyNativeFrame(NativeHost.call({op:'proof-battle',loss:true}));
  NativeInput.sequence=0;
  let loss=advance(60);
  for(let i=0;i<50&&loss.phase==='physics';i++)loss=advance(16);
  renderGame();
  if(loss.phase!=='lost'||loss.units.some(u=>u.side==='P')||$('loss-actions').hidden)throw Error('Loss result did not reach the HUD');
  report('native-boss-and-active-state');
  game.applyNativeFrame(NativeHost.call({op:'proof-boss'}));renderGame();
  const boss=game.s.units.find(u=>u.boss);
  if(game.s.stage!==10||!boss||boss.r!==38||boss.hp!==300||game.s.queue.filter(q=>q.id===boss.id).length!==3)throw Error('Boss state did not reach Web UI');
  if(!game.useActive('push')||game.s.teams.P.inventory.push!==0||game.actor().buffs.push!==10||game.useActive('push'))throw Error('Native active receipt differs');
  if(!game.restart()||game.s.stage!==10||game.s.units.filter(u=>u.boss).length!==1)throw Error('Boss restart differs');
  if(__nativeErrors.length)throw Error(__nativeErrors.join(' | '));
  chrome.webview.postMessage({kind:'proof',ok:true});
};
