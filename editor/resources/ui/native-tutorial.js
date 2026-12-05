'use strict';
// First-run tutorial. A trusted Play click arms it only when no saved run can be continued.
// Loaded before native-input.js so its window capture listeners see keys first.
const NativeTutorial={
  armed:false,active:false,index:-1,swallowed:new Set(),holes:[],from:[],shown:0,lastPanel:null,
  ease:p=>1-(1-p)**3,
  steps:[
    {title:'알땅에 오신 것을 환영합니다',text:'유리 돌을 튕겨 적군 돌을 모두 제거하면 스테이지를 이깁니다. 돌은 HP가 0이 되거나 중심이 전장 밖으로 나가면 제거됩니다.'},
    {title:'아군과 적군',text:'왼쪽은 아군, 오른쪽은 적군 돌 목록입니다. 남은 돌과 상태를 여기서 확인합니다.',spot:()=>['.player-roster','.enemy-roster']},
    {title:'행동 순서',text:'가운데에는 행동 순서와 양 팀의 남은 돌 수가 표시됩니다. 돌마다 라운드당 한 번 행동하고, 모두 행동하면 다음 라운드가 시작됩니다.',spot:()=>[['#hud-turn','#queue','#hud-player','#hud-enemy']]},
    {title:'피해와 진행',text:'왼쪽은 누적 피해, 오른쪽은 게임 모드와 라운드·스테이지입니다.',spot:()=>[$('hud-score')?.parentElement,$('hud-stage')?.parentElement]},
    {title:'발사 게이지와 아이템',text:'아래 게이지에 발사 세기가 표시됩니다. 오른쪽 버튼으로 회복·밀치기·저항 아이템을 사용합니다.',spot:()=>['.battle-dock>.timing-panel','.battle-dock>.dock-actives'],dock:true},
    {title:'시점 전환',text:'{Tab} 키를 눌러 2D·3D 시점을 바꿔 보세요.',keys:['Tab'],done(s){return s.pressed&&(rendererWanted!==s.view||performance.now()-s.pressed>1200);}},
    {title:'일시정지',text:'{P} 키를 눌러 전투를 일시정지하세요.',keys:['KeyP'],done(s){return s.pressed&&game.s.paused;}},
    {title:'이어서 진행',text:'다시 {P} 키를 눌러 전투를 이어서 진행하세요.',keys:['KeyP'],done(s){return s.pressed&&!game.s.paused;}},
    {title:'조준',text:'마우스를 좌우로 움직이거나 {←}·{→} 키로 조준 방향을 돌려 보세요.',keys:['ArrowLeft','ArrowRight'],aim:true,done(s){return s.turned>=15;}},
    {title:'발사',text:'{Space} 또는 {왼쪽 클릭}을 누르고 있으면 세기가 모입니다. 원하는 세기에서 떼어 발사하세요.',keys:['Space'],pointer:true,left:true,done(s){return s.pressed&&!['prepare','aim'].includes(game.s.phase);}},
    {title:'준비 완료',text:'적군 돌을 모두 제거해 스테이지를 이기세요. 이기면 보상을 골라 다음 스테이지로 진행합니다.',last:true}
  ],
  arm(){try{this.armed=!game&&!NativeHost.call({op:'campaign-status'}).available;}catch{this.armed=false;}if(this.armed)this.loop();},
  screen(){return $('play-screen');},
  build(){
    if(this.pop)return;const s=this.screen();
    this.mask=Object.assign(document.createElement('div'),{className:'native-tutorial-mask'});this.mask.dataset.hide='';
    this.pop=Object.assign(document.createElement('div'),{className:'native-tutorial-pop'});this.pop.dataset.hide='';this.pop.setAttribute('role','status');
    this.pop.innerHTML='<b></b><p></p><small></small>';s.append(this.mask,this.pop);
  },
  ready(){return game?.nativeBaseline&&!showSetup&&!NativeStartMenu.mode&&!NativeStartMenu.leaving&&game.humanControlled(game.actor())&&['prepare','aim'].includes(game.s.phase)&&!game.s.paused;},
  alive(){return game===this.game&&!showSetup&&!['won','lost'].includes(game?.s.phase);},
  loop(){if(this.raf)return;const f=now=>{this.raf=0;if(this.frame(now))this.raf=requestAnimationFrame(f);};this.raf=requestAnimationFrame(f);},
  frame(now){
    if(this.armed&&!this.active){
      // Back in the menu after the battle started: the player left before the tutorial could begin.
      if(game&&!showSetup)this.started=true;else if(this.started&&showSetup){this.armed=this.started=false;return false;}
      if(!this.ready()){this.since=0;return true;}
      this.since||=now;if(now-this.since<450)return true;
      this.armed=this.started=false;this.active=true;this.game=game;this.build();this.go(0);
    }
    if(!this.active)return false;
    if(!this.alive()){this.finish();return false;}
    const st=this.steps[this.index],s=this.state;
    if(st.aim){const a=game.s.angle;s.turned+=Math.abs(((a-s.angle+540)%360)-180);s.angle=a;}
    if(st.last&&now-s.start>6000){this.finish();return false;}
    if(st.done?.(s)){this.go(this.index+1);}
    this.place(now);return true;
  },
  go(i){
    const old=this.steps[this.index];if(old?.dock)delete document.querySelector('.battle-dock')?.dataset.tutorialShow;
    if(i>=this.steps.length){this.finish();return;}
    this.index=i;const st=this.steps[i];
    this.state={start:performance.now(),view:rendererWanted,angle:game.s.angle,turned:0};
    if(st.dock)document.querySelector('.battle-dock').dataset.tutorialShow='';
    if(st.keys)try{canvas.focus({preventScroll:true});}catch{}
    this.from=this.holes.length&&this.mask.dataset.hide===undefined?this.holes.map(r=>({...r})):[];this.shown=performance.now();
    this.text(st);
  },
  text(st){
    const p=this.pop,write=()=>{
      const [b,t,h]=p.children;b.textContent=st.title;this.fill(t,st.text);
      this.fill(h,st.keys?'키를 누르면 다음으로 넘어갑니다 · {Esc} 건너뛰기':st.last?'아무 키나 눌러 닫기':'아무 키나 눌러 계속 · {Esc} 건너뛰기');
      this.posStep=st;this.style();delete p.dataset.hide;
    };
    clearTimeout(this.swap);
    if(p.dataset.hide!==undefined)requestAnimationFrame(write);else{p.dataset.hide='';this.swap=setTimeout(write,360);}
  },
  // {Key} marks a key name, drawn as a white key cap.
  fill(el,str){el.replaceChildren(...str.split(/\{([^}]+)\}/).map((s,i)=>i%2?Object.assign(document.createElement('kbd'),{textContent:s}):document.createTextNode(s)));},
  // Same surface as the gauge panel, whatever the active theme paints it.
  style(){
    const panel=document.querySelector('.battle-dock>.timing-panel');if(!panel)return;const cs=getComputedStyle(panel);
    for(const k of ['background-color','border-top','border-right','border-bottom','border-left','color','font-family','backdrop-filter','box-shadow'])this.pop.style.setProperty(k,cs.getPropertyValue(k));
  },
  rects(st){
    const scr=this.screen().getBoundingClientRect(),u=scr.width/1280,pad=8*u,out=[];
    const box=el=>{if(!el)return null;const r=el.getBoundingClientRect();return r.width>0&&r.height>0?r:null;};
    for(const item of st.spot?.()||[]){
      const els=(Array.isArray(item)?item:[item]).map(x=>typeof x==='string'?document.querySelector(x):x);
      let l=Infinity,t=Infinity,r=-Infinity,b=-Infinity;
      for(const el of els){const q=box(el);if(!q)continue;l=Math.min(l,q.left);t=Math.min(t,q.top);r=Math.max(r,q.right);b=Math.max(b,q.bottom);}
      if(l<r)out.push({x:l-scr.left-pad,y:t-scr.top-pad,w:r-l+2*pad,h:b-t+2*pad});
    }
    return out;
  },
  place(now){
    const st=this.steps[this.index],scr=this.screen().getBoundingClientRect(),u=scr.width/1280,to=this.rects(st);
    if(to.length){
      const p=this.ease(Math.min(1,(now-this.shown)/360)),from=this.from.length?this.from:to,n=Math.max(from.length,to.length);
      const mid=r=>({x:r.x+r.w/2,y:r.y+r.h/2,w:0,h:0}),lerp=(a,b)=>({x:a.x+(b.x-a.x)*p,y:a.y+(b.y-a.y)*p,w:a.w+(b.w-a.w)*p,h:a.h+(b.h-a.h)*p});
      this.holes=[];for(let i=0;i<n;i++){const a=from[i]||mid(to[i]),b=to[i]||mid(from[i]);this.holes.push(lerp(a,b));}
      const R=12*u,rr=({x,y,w,h})=>{const r=Math.min(R,w/2,h/2);return `M${x+r} ${y}H${x+w-r}A${r} ${r} 0 0 1 ${x+w} ${y+r}V${y+h-r}A${r} ${r} 0 0 1 ${x+w-r} ${y+h}H${x+r}A${r} ${r} 0 0 1 ${x} ${y+h-r}V${y+r}A${r} ${r} 0 0 1 ${x+r} ${y}Z`;};
      this.mask.style.clipPath=`path(evenodd,'M0 0H${scr.width}V${scr.height}H0Z${this.holes.map(rr).join('')}')`;
      delete this.mask.dataset.hide;
    }else if(this.mask.dataset.hide===undefined){this.mask.dataset.hide='';this.holes=[];}
    // Size first, then position: the box never sits lower than the gauge panel's bottom edge.
    const panel=document.querySelector('.battle-dock>.timing-panel')?.getBoundingClientRect();
    if(panel?.width>0)this.lastPanel={left:panel.left-scr.left,bottom:scr.bottom-panel.bottom,w:scr.width};
    const at=this.lastPanel||{left:scr.width*.39,bottom:scr.height*.02,w:scr.width},k=scr.width/at.w,w=300*u,gap=12*u,m=8*u;
    Object.assign(this.pop.style,{width:w+'px',padding:`${10*u}px ${12*u}px`,fontSize:14*u+'px',borderRadius:22*u+'px',bottom:'auto'});
    const ps=this.posStep;if(!ps)return;
    const h=this.pop.offsetHeight,floor=scr.height-at.bottom*k,clamp=(v,lo,hi)=>Math.max(lo,Math.min(hi,v));
    let x=(scr.width-w)/2,y=floor-h;
    if(ps.dock||ps.left)x=Math.max(m,at.left*k-gap-w);
    else{
      // HUD steps: beside the lit area (below, right, left, then above), never over it.
      const holes=this.rects(ps),a=holes[0];
      if(a){
        const hit=(cx,cy)=>holes.some(r=>cx<r.x+r.w&&cx+w>r.x&&cy<r.y+r.h&&cy+h>r.y);
        for(const [cx,cy] of [[a.x+a.w/2-w/2,a.y+a.h+gap],[a.x+a.w+gap,a.y+a.h/2-h/2],[a.x-gap-w,a.y+a.h/2-h/2],[a.x+a.w/2-w/2,a.y-gap-h]]){
          const px=clamp(cx,m,scr.width-w-m),py=clamp(cy,m,floor-h);
          if(!hit(px,py)){x=px;y=py;break;}
        }
      }
    }
    this.pop.style.left=x+'px';this.pop.style.top=y+'px';
  },

  finish(){
    this.active=false;this.armed=false;clearTimeout(this.swap);
    delete document.querySelector('.battle-dock')?.dataset.tutorialShow;
    if(this.pop){this.pop.dataset.hide='';this.mask.dataset.hide='';}
    this.holes=[];this.from=[];this.index=-1;this.game=null;
  },
  swallow(e){e.preventDefault();e.stopImmediatePropagation();},
  key(e,down){
    if(!this.active)return;const st=this.steps[this.index];
    if(!down){if(this.swallowed.delete(e.code))this.swallow(e);return;}
    if(['Shift','Control','Alt','Meta'].includes(e.key)||e.ctrlKey||e.altKey||e.metaKey||e.isComposing)return;
    if(e.code==='Escape'){this.swallowed.add(e.code);this.swallow(e);this.finish();return;}
    if(st.keys?.includes(e.code)){if(!e.repeat)this.state.pressed||=performance.now();return;}
    this.swallowed.add(e.code);this.swallow(e);
    if(!st.keys&&!e.repeat){if(st.last)this.finish();else if(performance.now()-this.state.start>300)this.go(this.index+1);}
  },
  pointer(e){
    if(!this.active||e.target.closest?.('#fullscreen-toggle'))return;const st=this.steps[this.index];
    if(st.pointer){if(e.type==='pointerdown'&&e.button===0)this.state.pressed||=performance.now();return;}
    this.swallow(e);
    if(e.type==='pointerdown'&&!st.keys&&performance.now()-this.state.start>300){if(st.last)this.finish();else this.go(this.index+1);}
  }
};
addEventListener('keydown',e=>NativeTutorial.key(e,true),true);
addEventListener('keyup',e=>NativeTutorial.key(e,false),true);
for(const type of ['pointerdown','pointerup','mousedown','mouseup','click'])addEventListener(type,e=>NativeTutorial.pointer(e),true);
