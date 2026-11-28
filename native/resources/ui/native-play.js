'use strict';
document.body.classList.add('native-play-only');
document.getElementById('fullscreen-host').classList.add('native-play-host');
const nativePageChrome=[document.querySelector('.brand')?.closest('header'),document.querySelector('body > footer'),document.querySelector('.prototype-description'),document.getElementById('play-details')].filter(Boolean);
for(const element of nativePageChrome){element.classList.add('native-page-chrome');element.inert=true;}
const nativeOriginalTabSwitch=switchTab;
switchTab=index=>{if(index===3)nativeOriginalTabSwitch(3,false);

const nativeOriginalRewards=renderRewards;
renderRewards=()=>{
  if(!game?.nativeBaseline||game.s.phase!=='won'||showSetup)return nativeOriginalRewards();
  const panel=$('rewards'), signature='native-victory:'+game.nativeGeneration;
  panel.hidden=false;
  if(rewardSignature===signature)return;
  rewardSignature=signature;
  panel.innerHTML='<div class="reward-dialog"><h3>전투 승리</h3><button id="native-restart-round" class="primary" type="button">라운드 다시 시작</button></div>';
  $('native-restart-round').addEventListener('click',()=>{if(game.restart())resetUI();});
};};
nativeOriginalTabSwitch(3,false);

const nativeOriginalRewards=renderRewards;
renderRewards=()=>{
  if(!game?.nativeBaseline||game.s.phase!=='won'||showSetup)return nativeOriginalRewards();
  const panel=$('rewards'), signature='native-victory:'+game.nativeGeneration;
  panel.hidden=false;
  if(rewardSignature===signature)return;
  rewardSignature=signature;
  panel.innerHTML='<div class="reward-dialog"><h3>전투 승리</h3><button id="native-restart-round" class="primary" type="button">라운드 다시 시작</button></div>';
  $('native-restart-round').addEventListener('click',()=>{if(game.restart())resetUI();});
};
