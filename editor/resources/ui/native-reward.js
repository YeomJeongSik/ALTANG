'use strict';
// Stage reward: the battle blur deepens behind the panel; each card grows from a point, overshoots and settles while flipping twice.
// Selection, title and buttons unlock after every card lands. One click selects a card or stone; the outlined white circle applies it.
// A stone-target card morphs the single apply circle into a stone pill (existing target-slot style) (drag/wheel scroll, bounce-back, edge fade).
// Applying plays the intro backwards over the next stage.
// Reference frame 1920x1080: title center y165, note y218, cards 360x540 at x390/780/1170 y270,
// footer center y902: collapsed 105 circle, expanded pill x780-1140 with 89px stones every 97px and a 90px apply circle at the right end.
const NativeReward={
  duration:1100,stagger:140,fadeOut:950,scope:'',ready:false,timer:0,
  targetKinds:['clone','material'],
  scroll:{x:0,drag:null,moved:false,idle:0},
  needsTarget(card){return !!card&&this.targetKinds.includes(card.kind);},
  reduced(){return matchMedia('(prefers-reduced-motion: reduce)').matches;},
  render(){
    const panel=$('rewards'),s=game?.s;
    if(!s||s.phase!=='won'||showSetup||bossDirector){this.close(panel);return;}
    const scope=game.nativeGeneration+'|'+s.stage+'|'+s.rewardSide+'|'+s.choices.map(c=>c.key).join(',');
    if(nativeRewardOwner!==game||nativeRewardScope!==scope){pendingCardKey=null;pendingTarget=null;rewardTargetReady=false;nativeRewardOwner=game;nativeRewardScope=scope;}
    panel.hidden=false;
    if(this.scope!==scope||!panel.querySelector('.native-reward')){this.scope=scope;this.build(panel,s);}
    this.update(panel,s);
  },
  close(panel){
    clearTimeout(this.timer);this.timer=0;this.scope='';this.ready=false;this.scroll.drag=null;
    if(!panel.hidden||panel.firstChild){panel.hidden=true;panel.replaceChildren();delete panel.dataset.rewardReady;delete panel.dataset.rewardIntro;}
    rewardSignature='';
  },
  build(panel,s){
    clearTimeout(this.timer);this.ready=false;delete panel.dataset.rewardReady;
    const team=s.config?.localTwoPlayer?(s.rewardSide==='P'?'A팀':'B팀')+' · ':'';
    const cards=s.choices.map((c,i)=>{const d=cardDescription(c);
      return '<button type="button" class="native-reward-card" data-reward="'+c.key+'" style="--i:'+i+'" disabled><span class="native-reward-flip"><span class="native-reward-face"><span class="badge" data-grade="'+d.grade+'">'+d.grade+'</span><b>'+d.title+'</b><span>'+d.text+'</span></span><span class="native-reward-back" aria-hidden="true"></span></span></button>';}).join('');
    panel.innerHTML='<div class="native-reward"><h3 class="native-reward-title">'+team+'스테이지 보상</h3><p id="native-reward-status" class="native-reward-note" role="status"></p>'+
      (s.choices.length?'<div class="native-reward-cards">'+cards+'</div>':'<p class="native-reward-empty">획득 가능한 보상 없음</p>')+
      '<div class="native-reward-footer"><div class="native-reward-viewport"><div class="native-reward-targets target-roster" role="group" aria-label="적용할 돌 선택"></div></div>'+
      '<button type="button" id="next-stage" class="native-reward-apply" aria-label="보상 적용" title="보상 적용" disabled><svg viewBox="0 0 24 24" aria-hidden="true"><path d="m5 12.5 4.5 4.5L19 7.5" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/></svg></button></div></div>';
    panel.querySelectorAll('[data-reward]').forEach(b=>b.addEventListener('click',()=>this.pick(b.dataset.reward)));
    panel.querySelector('#next-stage').addEventListener('click',()=>this.apply());
    this.bindScroll(panel.querySelector('.native-reward-viewport'));
    const count=s.choices.length;
    if(!count||this.reduced()){this.finish();return;}
    panel.dataset.rewardIntro='';
    this.timer=setTimeout(()=>this.finish(),this.duration+(count-1)*this.stagger+60);
  },
  // Unlocks selection, title and buttons once every card has landed.
  finish(){
    clearTimeout(this.timer);this.timer=0;const panel=$('rewards');
    this.ready=true;delete panel.dataset.rewardIntro;panel.dataset.rewardReady='';
    if(game?.s)this.update(panel,game.s);
  },
  update(panel,s){
    const card=s.choices.find(c=>c.key===pendingCardKey),locked=!this.ready||s.rewardSelected;
    panel.querySelectorAll('[data-reward]').forEach(b=>{const on=b.dataset.reward===(s.rewardKey||pendingCardKey);b.classList.toggle('selected',on);b.setAttribute('aria-pressed',String(on));b.disabled=locked;});
    const track=panel.querySelector('.native-reward-targets'),footer=panel.querySelector('.native-reward-footer'),show=this.ready&&!s.rewardSelected&&this.needsTarget(card);
    rewardTargetReady=show;footer.toggleAttribute('data-targets',show);
    const targets=show?game.targets(card):[],ids=targets.map(t=>t.id).join(',');
    if(track.dataset.ids!==ids){track.dataset.ids=ids;this.setScroll(0,false);
      track.innerHTML=targets.map(t=>'<button type="button" data-target="'+t.id+'" class="roster-slot target-slot '+t.mat+'" aria-pressed="false" aria-label="'+game.label(t)+' '+NAMES[t.mat]+' 체력 '+t.hp.toFixed(1)+' / '+game.maxHP(t)+'">'+stoneSlotContent(t)+'</button>').join('');
      track.querySelectorAll('[data-target]').forEach(b=>b.addEventListener('click',()=>{if(!this.ready||game.s.rewardSelected)return;pendingTarget=Number(b.dataset.target);this.update(panel,game.s);}));
    }
    track.querySelectorAll('[data-target]').forEach(b=>{const on=Number(b.dataset.target)===pendingTarget;b.classList.toggle('selected',on);b.setAttribute('aria-pressed',String(on));});
    const apply=panel.querySelector('#next-stage'),available=game.nativeProgressionAvailable!==false;
    const chosen=!!card&&(!this.needsTarget(card)||targets.some(t=>t.id===pendingTarget));
    apply.disabled=!this.ready||(available?!(s.rewardSelected||chosen||!s.choices.length):false);
    apply.title=apply.ariaLabel=!available?'라운드 다시 시작':s.rewardSelected?(s.config?.localTwoPlayer&&s.rewardSide==='P'?'B팀 보상 선택':'다음 스테이지'):'보상 적용';
    panel.querySelector('#native-reward-status').textContent=game.nativeRewardError||(!available?'현재 버전에서는 보상 진행을 사용할 수 없습니다.':
      s.rewardSelected?'보상 확정 · 다음 전장으로':!card?'보상 카드 1장을 선택하세요.':show?(chosen?'적용 버튼을 눌러 확정하세요.':'보상을 적용할 돌을 선택하세요.'):'적용 버튼을 눌러 확정하세요.');
  },
  // Horizontal stone scrolling: drag or wheel, rubber-band past the ends, spring back on release.
  bindScroll(view){
    const sc=this.scroll;
    view.addEventListener('pointerdown',e=>{if(e.button!==0)return;sc.drag={id:e.pointerId,x:e.clientX,start:sc.x};sc.moved=false;});
    view.addEventListener('pointermove',e=>{
      const d=sc.drag;if(!d||d.id!==e.pointerId)return;const dx=e.clientX-d.x;
      if(!sc.moved&&Math.abs(dx)>6){sc.moved=true;view.setPointerCapture(e.pointerId);}
      if(sc.moved)this.setScroll(this.rubber(d.start+dx),false);
    });
    const end=e=>{const d=sc.drag;if(!d||d.id!==e.pointerId)return;sc.drag=null;if(view.hasPointerCapture(e.pointerId))view.releasePointerCapture(e.pointerId);this.settle();};
    view.addEventListener('pointerup',end);view.addEventListener('pointercancel',end);
    view.addEventListener('click',e=>{if(sc.moved){sc.moved=false;e.preventDefault();e.stopImmediatePropagation();}},true);
    view.addEventListener('wheel',e=>{
      e.preventDefault();const {min}=this.bounds();if(!min)return;
      this.setScroll(this.rubber(sc.x-(Math.abs(e.deltaX)>Math.abs(e.deltaY)?e.deltaX:e.deltaY)),false);
      clearTimeout(sc.idle);sc.idle=setTimeout(()=>this.settle(),110);
    },{passive:false});
  },
  bounds(){
    const view=$('rewards').querySelector('.native-reward-viewport'),track=view?.firstElementChild;
    return {min:track?Math.min(0,view.clientWidth-track.scrollWidth):0,room:view?view.clientHeight*.6:0};
  },
  rubber(x){const {min,room}=this.bounds(),pull=v=>room*(1-1/(v/room*.55+1));return x>0?pull(x):x<min?min-pull(min-x):x;},
  settle(){const {min}=this.bounds(),x=Math.max(min,Math.min(0,this.scroll.x));this.setScroll(x,x!==this.scroll.x);},
  setScroll(x,spring){
    this.scroll.x=x;const panel=$('rewards'),track=panel.querySelector('.native-reward-targets'),view=track?.parentElement;if(!track)return;
    track.classList.toggle('springing',!!spring);track.style.transform='translateX('+x+'px)';
    const {min}=this.bounds();view.toggleAttribute('data-start',x>=-1);view.toggleAttribute('data-end',x<=min+1);
  },
  pick(key){
    const s=game.s;if(!this.ready||s.rewardSelected||!s.choices.some(c=>c.key===key))return;
    if(pendingCardKey!==key){pendingCardKey=key;pendingTarget=null;}
    this.update($('rewards'),s);
  },
  // Applying plays the intro backwards on a copy of the panel while the next stage starts underneath.
  // The copy holds still through the stage-change hitch and only starts once frames run smoothly again,
  // so a long first frame cannot swallow the time-based animation.
  fade(){
    const panel=$('rewards');if(panel.hidden||!panel.firstChild||this.reduced())return;
    panel.parentElement.querySelector('.native-reward-leave')?.remove();
    const veil=panel.cloneNode(true);veil.removeAttribute('id');veil.querySelectorAll('[id]').forEach(n=>n.removeAttribute('id'));
    veil.classList.add('native-reward-leave','native-reward-hold');veil.removeAttribute('data-reward-intro');veil.setAttribute('aria-hidden','true');veil.inert=true;
    panel.after(veil);
    const began=performance.now();let last=0,smooth=0;
    const wait=now=>{
      if(!veil.isConnected)return;
      smooth=last&&now-last<34?smooth+1:0;last=now;
      if(smooth<3&&now-began<2500){requestAnimationFrame(wait);return;}
      veil.classList.remove('native-reward-hold');setTimeout(()=>veil.remove(),this.fadeOut);
    };
    requestAnimationFrame(wait);
  },
  // The white circle confirms the selected reward and moves on; once confirmed it only moves on.
  apply(){
    const s=game.s;if(!this.ready)return;
    if(game.nativeProgressionAvailable===false){if(game.restart()){this.fade();resetUI();}return;}
    if(!s.rewardSelected&&s.choices.length){
      const card=s.choices.find(c=>c.key===pendingCardKey);if(!card)return;
      const target=this.needsTarget(card)?pendingTarget:undefined;if(this.needsTarget(card)&&target==null)return;
      if(!game.confirmReward(card.key,target)){renderGame();return;}
      pendingCardKey=null;pendingTarget=null;rewardTargetReady=false;
    }
    if(game.advanceRewardTeam()){pendingCardKey=null;pendingTarget=null;rewardTargetReady=false;this.scope='';renderGame();}
    else{this.fade();if(game.nextStage())resetUI();else{$('rewards').parentElement.querySelector('.native-reward-leave')?.remove();renderGame();}}
  }
};
const nativeLegacyRewards=renderRewards;
renderRewards=()=>game?.nativeBaseline?NativeReward.render():nativeLegacyRewards();
