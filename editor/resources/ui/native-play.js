'use strict';
document.body.classList.add('native-play-only');
const nativePlayHost=$('fullscreen-host');
nativePlayHost.classList.add('native-play-host');
const nativeApplyTheme=applyPlayTheme;
applyPlayTheme=function(){
  nativeApplyTheme();
  nativePlayHost.style.setProperty('--play-bg',$('play-screen').style.getPropertyValue('--play-bg'));
};
applyPlayTheme();
const nativePageChrome=[document.querySelector('.brand')?.closest('header'),document.querySelector('body > footer'),document.querySelector('.prototype-description'),document.getElementById('play-details')].filter(Boolean);
for(const element of nativePageChrome){element.classList.add('native-page-chrome');element.inert=true;}
const nativeOriginalTabSwitch=switchTab;
switchTab=index=>{if(index===3)nativeOriginalTabSwitch(3,false);};
nativeOriginalTabSwitch(3,false);

const nativeOriginalRewards=renderRewards;
let nativeRewardOwner=null,nativeRewardScope='',nativeRewardRevision=0;
renderRewards=()=>{
  if(!game?.nativeBaseline)return nativeOriginalRewards();
  const scope=game.nativeGeneration+'|'+game.s.stage+'|'+game.s.choices.map(c=>c.key).join(',');
  if(nativeRewardOwner!==game||nativeRewardScope!==scope){
    pendingCardKey=null;pendingTarget=null;rewardTargetReady=false;rewardSignature='';
    nativeRewardOwner=game;nativeRewardScope=scope;
  }
  if(nativeRewardRevision!==game.nativeRevision){rewardSignature='';nativeRewardRevision=game.nativeRevision;}
  nativeOriginalRewards();
  const panel=$('rewards');
  if(panel.hidden)return;
  const dialog=panel.querySelector('.reward-dialog');
  if(!game.nativeProgressionAvailable){
    dialog.querySelector('#next-stage')?.remove();
    if(!$('native-restart-round')){
      const button=document.createElement('button');button.id='native-restart-round';button.className='primary';button.type='button';button.textContent='라운드 다시 시작';
      button.addEventListener('click',()=>{if(game.restart())resetUI();});dialog.append(button);
    }
  }
  let status=$('native-reward-status');
  const message=game.nativeRewardError||(!game.nativeProgressionAvailable?'현재 버전에서는 보상 진행을 사용할 수 없습니다.':'');
  if(message){if(!status){status=document.createElement('p');status.id='native-reward-status';status.setAttribute('role','status');dialog.append(status);}status.textContent=message;}
  else status?.remove();
};
