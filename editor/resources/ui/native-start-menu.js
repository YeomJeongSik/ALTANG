'use strict';
// Both game menus share the iris, glass stone and staggered row animation.
// Switching between the menus reverses and replays only the three rows.
// Reference frame 1920x1080: circle (960,540) r220; row text left 1220/1250/1220, centers 426/540/654.
const NativeStartMenu={
  iris:[0,700],grow:[600,1100],settle:[130,600],shrink:[130,1100],overshoot:1.25,rowStart:1100,stagger:110,rowTime:330,extent:1.35,readyLimit:4000,
  titleSize:84,titleCenter:.467,page:'front',rowPosition:0,rowDirection:0,pendingPage:'',
  t:0,dir:0,mode:'',leaving:false,wait:0,frame:0,last:0,done:null,geometry:null,light:[-1.4,1.4],target:[-1.4,1.4],styled:new Set(),
  props:['left','top','width','height','font-size','line-height','opacity','translate'],
  end(){return this.rowStart+2*this.stagger+this.rowTime;},
  reduced(){return matchMedia('(prefers-reduced-motion: reduce)').matches;},
  init(){
    const cover=$('board-cover'),panel=cover?.querySelector('.start-panel');if(!panel)return;
    this.cover=cover;this.panel=panel;this.screen=$('play-screen');this.host=$('fullscreen-host');
    this.mask=Object.assign(document.createElement('div'),{className:'native-start-iris'});
    this.canvas=Object.assign(document.createElement('canvas'),{className:'native-start-glass'});
    // Keep the visible image out of WebGL's disposable fullscreen presentation surface.
    this.image=this.canvas.getContext('2d',{alpha:true,willReadFrequently:true});this.glCanvas=document.createElement('canvas');
    this.canvas.addEventListener('contextlost',e=>e.preventDefault());
    this.canvas.addEventListener('contextrestored',()=>this.refresh());
    this.glCanvas.addEventListener('webglcontextlost',e=>e.preventDefault());
    this.glCanvas.addEventListener('webglcontextrestored',()=>{this.gl=this.setupGL();this.canvas.classList.toggle('fallback',!this.gl);this.refresh();});
    this.label=Object.assign(document.createElement('span'),{className:'native-start-label',textContent:'게임 시작'});
    this.title=Object.assign(document.createElement('span'),{className:'native-start-title',textContent:'altang'});
    for(const node of [this.mask,this.canvas,this.label,this.title])node.setAttribute('aria-hidden','true');
    cover.prepend(this.mask,this.canvas);panel.append(this.label,this.title);
    this.settingsRows=[[this.label,$('start-normal'),$('show-advanced')],[panel.querySelector('.start-difficulty')],[$('mode-buttons'),$('cover-message'),$('setup-error')]];
    this.frontRows=[['새로 하기',()=>this.switchPage('start')],['이어 하기',()=>this.continueOrRetry()],['종료 하기',()=>NativeIO.close()]].map(([text,action])=>{
      const button=Object.assign(document.createElement('button'),{type:'button',className:'native-front-action',textContent:text});
      button.addEventListener('click',()=>{if(!cover.hasAttribute('data-start-busy'))action();});
      panel.append(button);
      return [button];
    });
    this.frontError=Object.assign(document.createElement('small'),{className:'native-front-error'});
    this.frontError.setAttribute('role','status');
    this.frontRows[2].push(this.frontError);
    panel.append(this.frontError);
    // Clicking the "게임 시작" title goes back to the front menu.
    this.label.addEventListener('click',()=>{if(this.page==='start'&&!cover.hasAttribute('data-start-busy')&&!cover.hasAttribute('data-start-advanced'))this.switchPage('front');});
    this.gl=this.setupGL();if(!this.gl)this.canvas.classList.add('fallback');
    const sync=()=>this.sync();
    new MutationObserver(sync).observe(cover,{attributes:true,subtree:true,attributeFilter:['hidden','data-state','data-settings']});
    new ResizeObserver(()=>this.refresh()).observe(cover);
    document.addEventListener('fullscreenchange',()=>this.refresh());
    addEventListener('resize',()=>this.refresh());
    // Controls and letterbox margins are outside the cover; capture before controls consume the move.
    this.host.addEventListener('pointermove',e=>{
      const g=this.geometry;if(this.mode!=='main'||!g)return;
      const b=cover.getBoundingClientRect();if(!b.width||!b.height)return;
      this.pointer((e.clientX-b.left)*2*g.cx/b.width,(e.clientY-b.top)*2*g.cy/b.height);
    },true);
    addEventListener('keydown',e=>this.key(e),true);
    // The prototype hides the pause button as the menu opens; note it first so the menu can open out of it.
    $('new-game').addEventListener('click',()=>{const b=$('pause-indicator');this.pauseWas=!!b&&!b.hidden;},true);
    // Starting a game blocks the page while the battle and its view are built. Show the loading arc first, let it paint
    // (two frames), then replay the click; the arc spins on the compositor through the stall.
    $('start-normal').addEventListener('click',e=>{
      if(e.isTrusted&&!game)NativeTutorial.arm();
      if(!e.isTrusted||this.mode!=='main'||this.leaving||this.dir<0||this.reduced())return;
      e.preventDefault();e.stopImmediatePropagation();this.cover.dataset.startLoading='';
      requestAnimationFrame(()=>requestAnimationFrame(()=>{$('start-normal').click();setTimeout(()=>{if(!this.leaving)delete this.cover.dataset.startLoading;},0);}));
    },true);
    sync();
  },
  sync(){
    const c=this.cover,setup=!c.hidden&&c.dataset.state==='setup'&&!window.SceneWorkspace?.enabled;
    if(setup)c.toggleAttribute('data-start-advanced',this.panel.dataset.settings==='advanced');
    if(this.leaving){if(!setup)return;this.reset();}
    const page=setup?'main':'';
    if(page===this.mode)return;
    // A started game keeps the menu on screen until its first frame is ready, then reverses it.
    if(!page&&this.t>0&&game&&!showSetup&&!window.SceneWorkspace?.enabled&&!this.reduced()){this.leaving=true;this.wait=0;this.dir=0;this.done=()=>this.reset();c.dataset.startLeaving='';this.play();return;}
    this.reset();if(!page)return;
    this.mode='main';c.dataset.startMenu='main';this.screen?.setAttribute('data-start-menu','');
    this.intro=!game;
    this.frontError.textContent='';
    const resume=this.frontRows[1][0];
    resume.textContent=game?'다시 하기':'이어 하기';
    resume.disabled=!game;
    if(!game&&this.hostReady)this.refreshContinue();
    this.selectPage('front');
    const pb=$('pause-indicator');this.pauseFrom=!!pb&&!!this.pauseWas&&!!game&&!this.reduced();this.pauseWas=false;
    if(this.pauseFrom){try{pauseAnimation?.cancel();pauseAnimation=null;}catch{}this.pauseDriven=true;pb.hidden=false;}
    this.layout();this.t=this.reduced()?this.end():0;this.dir=1;this.apply();this.play();
  },
  reset(){
    const c=this.cover,was=this.mode;this.stop();this.renderPending=false;this.clear();this.cool();this.warmed=false;this.handoff=false;this.pauseFrom=false;this.releasePause(false);this.mode='';this.leaving=false;this.done=null;this.dir=0;this.t=0;
    this.rowDirection=0;this.rowPosition=0;this.pendingPage='';
    for(const name of ['startMenu','startPage','startBusy','startLeaving','startLoading'])delete c.dataset[name];
    if(c.hidden||c.dataset.state!=='setup')c.removeAttribute('data-start-advanced');
    this.screen?.removeAttribute('data-start-menu');this.host.style.removeProperty('--menu-darkness');this.canvas.style.filter='';
    // Aim capture was held while the menu covered the battle; hand it back now.
    if(was&&game?.nativeBaseline&&!showSetup)try{NativeInput.syncAim();}catch{}
  },
  // A 2D start builds the 3D view once under the menu, so the first TAB does not load.
  warmup(){
    if(this.warmed)return;this.warmed=true;
    if(renderer3D?.ready||rendererWanted!=='2d'||window.SceneWorkspace?.enabled||editorIO.busy||!game?.nativeBaseline)return;
    this.warming=true;originalNativeTransitionMode('3d',false).then(ok=>{if(!ok)this.cool();},()=>this.cool());
  },
  cool(){if(!this.warming)return;this.warming=false;if(rendererWanted==='3d')originalNativeTransitionMode('2d',false);},
  ready(){
    if(this.wait>=this.readyLimit||!game?.nativeBaseline)return true;
    if(this.warming&&rendererPending)return false;
    if(rendererWanted!=='3d')return true;
    const frame=renderer3D?.nativeFrame;return !!frame&&frame.generation===game.nativeGeneration;
  },
  set(el,prop,value){if(!el)return;el.style.setProperty(prop,value,'important');this.styled.add(el);},
  clear(){for(const el of this.styled)for(const prop of this.props)el.style.removeProperty(prop);this.styled.clear();},
  rowsEls(){return this.page==='front'?this.frontRows:this.settingsRows;},
  selectPage(page){
    this.page=page;this.cover.dataset.startPage=page;
    for(const els of this.frontRows)for(const el of els)el.inert=page!=='front'||this.rowDirection!==0;
    for(const els of this.settingsRows)for(const el of els)el.inert=page!=='start'||this.rowDirection!==0;
  },
  onHostReady(){
    this.hostReady=true;
    if(this.mode==='main'&&!game)this.refreshContinue();
  },
  refreshContinue(){
    const status=NativeHost.call({op:'campaign-status'});
    this.frontRows[1][0].disabled=!status.available;
    if(status.invalid)this.frontError.textContent='이전 진행 저장 파일을 읽을 수 없습니다.';
  },
  continueOrRetry(){
    this.frontError.textContent='';
    try{
      if(game){$('restart').click();return;}
      const status=NativeHost.call({op:'campaign-status'});
      if(!status.available)throw Error('저장된 진행을 불러올 수 없습니다.');
      const candidate=nativeBaselineGame({campaign:'continue',difficulty:status.difficulty,
        background:$('background-color').value,soundVolume:Number($('sound-volume').value)/100});
      game=candidate;savedNormal=null;
      $('difficulty').value=game.s.difficulty;$('start-mode').value='normal';
      $('random-placement').checked=!!game.s.config.randomPlacement;
      $('custom-priority').checked=!!game.s.config.customPriority;
      gameSettingValues.set(game,newGameValues());
      resetUI();
    }catch(error){this.frontError.textContent='게임을 다시 시작하지 못했습니다. '+error.message;}
  },
  focusPage(){(this.page==='front'?this.frontRows[0][0]:$('start-normal')).focus({preventScroll:true});},
  switchPage(page){
    if(this.rowDirection){
      if(this.rowDirection<0&&this.page===page){this.pendingPage='';this.rowDirection=1;}
      else if(this.rowDirection>0&&this.page!==page){this.pendingPage=page;this.rowDirection=-1;}
      return;
    }
    if(page===this.page)return;
    if(this.reduced()||this.t<this.end()){this.selectPage(page);this.apply();if(this.reduced())this.focusPage();return;}
    this.pendingPage=page;this.rowPosition=this.end()-this.rowStart;this.rowDirection=-1;
    this.selectPage(this.page);this.apply();this.play();
  },
  layout(){
    const b=this.cover.getBoundingClientRect(),W=b.width,H=b.height;if(!W||!H)return;
    const u=Math.min(W/1920,H/1080),cx=W/2,cy=H/2,R=220*u,h=Math.max(40,64*u),x=cx+260*u,px=v=>v+'px';
    // The stone starts and ends at the first frame of the pause button's appear animation: 1.4x its size (clamp(48px,6cqw,92px)).
    const pb=$('pause-indicator'),pause=pb&&!pb.hidden&&pb.offsetWidth||Math.max(48,Math.min(92,.06*(this.screen?.clientWidth||W)));this.geometry={cx,cy,R,u,small:Math.min(1,1.4*pause/(2*R))};
    this.cover.style.setProperty('--start-menu-font',px(Math.max(12,24*u)));
    this.cover.style.setProperty('--start-menu-note',px(Math.max(11,17*u)));
    // The play and settings icons keep their proportion to the button as the window grows.
    this.cover.style.setProperty('--start-menu-icon',px(.55*h));
    const box=(el,left,center,width,height=h)=>{if(!el)return;this.set(el,'left',px(left));this.set(el,'top',px(center-height/2));if(width!=null)this.set(el,'width',px(width));this.set(el,'height',px(height));};
    this.set(this.label,'font-size',px(48*u));this.set(this.label,'line-height',px(h));
    // Wordmark left of the stone (reference frame: x 375..670, baseline near y 568).
    this.set(this.title,'font-size',px(this.titleSize*u));this.set(this.title,'left',px(cx-585*u));this.set(this.title,'top',px(cy-this.titleSize*u*this.titleCenter));
    box(this.label,x,cy-114*u,null);
    this.frontRows.forEach(([button],i)=>{
      this.set(button,'font-size',px(48*u));this.set(button,'line-height',px(h));
      box(button,i===1?cx+290*u:x,cy+(i-1)*114*u,null);
    });
    const play=x+this.label.getBoundingClientRect().width+20*u;box($('start-normal'),play,cy-114*u,h);box($('show-advanced'),play+h+12*u,cy-114*u,h);
    box(this.panel.querySelector('.start-difficulty'),cx+290*u,cy,360*u);
    box($('mode-buttons'),x,cy+114*u,360*u);
    const note=cy+114*u+h/2+14*u;
    this.set(this.frontError,'left',px(x));this.set(this.frontError,'top',px(note));
    for(const [id,top] of [['cover-message',note],['setup-error',note+Math.max(18,26*u)]]){this.set($(id),'left',px(x));this.set($(id),'top',px(top));}
    const size=2*this.extent*R,device=Math.max(2,Math.min(1600,Math.round(size*Math.min(2,devicePixelRatio||1))));
    this.canvas.style.width=this.canvas.style.height=px(size);
    if(this.glCanvas.width!==device)this.glCanvas.width=this.glCanvas.height=device;
    this.aa=2*this.extent/device;
    try{updateDifficultySelection();updateModeSelection();}catch{}
  },
  play(){if(!this.frame&&this.mode==='main'){this.last||=performance.now();this.frame=requestAnimationFrame(now=>this.tick(now));}},
  stop(){if(this.frame)cancelAnimationFrame(this.frame);this.frame=0;this.last=0;},
  refresh(){
    if(this.mode!=='main')return;
    this.stop();this.frameKey=null;this.renderPending=false;this.layout();this.play();
  },
  tick(now){
    this.frame=0;if(this.mode!=='main')return;
    // Include rendering time in the timeline; resetting the clock after each draw slows the animation.
    now=performance.now();let dt=Math.max(0,now-this.last);this.last=now;
    // The page stays invisible until startup ends; hold the timeline until then.
    const starting=document.documentElement.classList.contains('native-starting');
    // A paused new battle draws nothing new by itself; keep the board dirty until its first frame exists.
    if(this.leaving&&!this.dir){this.wait+=dt;this.warmup();if(this.ready()){
      this.cool();delete this.cover.dataset.startLoading;this.reverse(this.done);
      // First-frame preparation belongs to the loading phase, not the opening animation.
      dt=0;this.last=performance.now();
    }else{this.cover.dataset.startLoading='';boardDirty=true;try{drawBoard();}catch{}}}
    if(this.dir&&!starting){
      this.t+=this.dir*dt*(this.dir<0?1.3:1);
      if(this.dir>0&&this.t>=this.end()){this.t=this.end();this.dir=0;this.focusPage();}
      else if(this.dir<0&&this.t<=0){this.t=0;this.dir=0;const done=this.done;this.done=null;this.apply();done?.();return;}
    }
    if(this.rowDirection){
      const span=this.end()-this.rowStart;
      this.rowPosition=Math.max(0,Math.min(span,this.rowPosition+this.rowDirection*dt));
      if(this.rowDirection<0&&!this.rowPosition){
        this.selectPage(this.pendingPage);this.pendingPage='';this.rowDirection=1;
      }else if(this.rowDirection>0&&this.rowPosition===span){
        this.rowDirection=0;this.selectPage(this.page);this.focusPage();
      }
    }
    const k=1-Math.exp(-dt/70);let moving=false;
    for(let i=0;i<2;i++){const d=this.target[i]-this.light[i];if(Math.abs(d)>.002){this.light[i]+=d*k;moving=true;}else this.light[i]=this.target[i];}
    this.apply();
    if(this.dir||this.rowDirection||moving||starting||this.leaving||this.renderPending)this.play();else this.last=0;
  },
  irisEase(x){return x<.5?4*x*x*x:1-(-2*x+2)**3/2;},
  paintIris(g){
    const [start,end]=this.iris;
    const closing=this.intro&&!this.leaving?1:Math.max(0,Math.min(1,(this.t-start)/(end-start)));
    const darkness=this.irisEase(closing),far=Math.hypot(g.cx,g.cy)+2,dot=Math.max(1.5,3*g.u);
    const radius=far+(dot-far)*darkness,black='var(--menu-black,#000)';
    this.host.style.setProperty('--menu-darkness',`${darkness*100}%`);
    this.mask.style.background=closing>=1?black:`radial-gradient(circle at 50% 50%,transparent ${radius}px,${black} ${radius+1}px)`;
    const soft=closing>0&&closing<1?4*Math.min(1,closing/.25):0;
    this.mask.style.backdropFilter=soft>.05?`blur(${soft.toFixed(2)}px)`:'';
    return closing;
  },
  apply(){
    const g=this.geometry;if(!g||this.mode!=='main')return;
    const t=this.t,seg=(a,b)=>Math.max(0,Math.min(1,(t-a)/(b-a)));
    const grow=seg(...this.grow),stone=1-(1-grow)**3,closing=this.paintIris(g);
    // The stone grows from the pause button's size to full size with an overshoot (and, reversed, swells slightly before shrinking).
    const back=(x,k)=>{const y=x-1;return 1+(k+1)*y**3+k*y**2;},unit=g.small/1.4,size=back(grow,this.overshoot);
    const handoff=this.handoff&&this.dir<0;let scale=unit+(1-unit)*size,opacity=Math.min(1,grow*4),blur=16*(1-stone);
    if(handoff){
      // Esc back to a paused battle, one continuous move: the stone swells slightly, then shrinks (log scale, so it slows
      // evenly) through the pause button's size on to 60% of it. It is almost faded out by the time it lies over the pause
      // button, which plays its own appear animation (1.4x -> 1x) underneath as the opening iris uncovers it.
      const p=1-seg(...this.shrink),E=1+Math.log(.6)/Math.log(unit),g=this.irisEase(p)-.25*Math.sin(Math.PI*p)*(1-p)**2,f=Math.max(0,Math.min(1,(p-.22)/.38));
      scale=unit**(E*g);opacity=1-f*f*(3-2*f);blur=3*f;
      if(this.pauseTarget){if(t<this.settle[1])this.drivePause(this.pauseEase(1-seg(...this.settle)));}else this.releasePause(false);
    }else if(this.pauseFrom){
      // Opened from a paused battle: the pause button stays still under the menu until the closing iris has covered it.
      opacity=Math.min(1,grow*3);blur=6*(1-stone);
      if(this.dir>0&&closing<1)this.setPause(1,.72,0,4);else{this.pauseFrom=false;this.releasePause(false);}
    }
    this.canvas.style.opacity=String(opacity);this.canvas.style.transform=`translate(-50%,-50%) scale(${scale})`;
    this.canvas.style.filter=blur>.01?`blur(${blur.toFixed(2)}px)`:'';
    this.rowsEls().forEach((els,i)=>{
      const rowPosition=this.rowDirection?this.rowPosition:t-this.rowStart;
      const progress=Math.max(0,Math.min(1,(rowPosition-i*this.stagger)/this.rowTime));
      const k=1-(1-progress)**3;
      for(const el of els){this.set(el,'opacity',String(k));this.set(el,'translate',(-48*g.u*(1-k))+'px 0');}
    });
    {const k=1-(1-seg(this.rowStart+this.stagger,this.rowStart+this.stagger+this.rowTime))**3;this.set(this.title,'opacity',String(k));this.set(this.title,'translate',(48*g.u*(1-k))+'px 0');}
    if(this.dir||this.rowDirection||this.leaving||t<this.end())this.cover.dataset.startBusy='true';else delete this.cover.dataset.startBusy;
    if(grow>0)this.render(1);
  },
  pointer(x,y){
    const g=this.geometry;if(this.mode!=='main'||!g)return;
    this.target=[(x-g.cx)/g.R,-(y-g.cy)/g.R];this.play();
  },
  // The prototype's pause button appear animation: cubic-bezier(.22,.61,.36,1) over scale 1.4->1, opacity .95->.72, blur 6->0.
  pauseEase(x){
    const b=(a,c,s)=>3*a*s*(1-s)**2+3*c*s*s*(1-s)+s**3;let lo=0,hi=1;
    for(let i=0;i<24;i++){const m=(lo+hi)/2;if(b(.22,.36,m)<x)lo=m;else hi=m;}return b(.61,1,(lo+hi)/2);
  },
  pauseFrames:[{transform:'translate(-50%,-50%) scale(1.4)',opacity:.95,filter:'blur(6px)',backdropFilter:'blur(8px)'},{transform:'translate(-50%,-50%) scale(1)',opacity:.72,filter:'blur(0px)',backdropFilter:'blur(4px)'}],
  inOutBack(x,c){const d=c*1.525,y=2*x;return y<1?y*y*((d+1)*y-d)/2:((y-2)**2*((d+1)*(y-2)+d)+2)/2;},
  drivePause(q){this.setPause(1.4-.4*q,.95-.23*q,6*(1-q),8-4*q);},
  setPause(scale,opacity,blur,backdrop){
    const b=$('pause-indicator');if(!b)return;
    if(!this.pauseDriven){this.pauseDriven=true;try{pauseAnimation?.cancel();pauseAnimation=null;}catch{}b.hidden=false;}
    Object.assign(b.style,{transform:`translate(-50%,-50%) scale(${scale.toFixed(4)})`,opacity:String(opacity),filter:`blur(${blur.toFixed(2)}px)`,backdropFilter:`blur(${backdrop.toFixed(2)}px)`});
  },
  // Settled: leave the button to the prototype exactly as its own finished appear animation would.
  releasePause(settled){
    if(!this.pauseDriven)return;this.pauseDriven=false;const b=$('pause-indicator');if(!b)return;
    for(const p of ['transform','opacity','filter','backdropFilter'])b.style[p]='';
    if(!settled){b.hidden=!pauseVisible;return;}
    try{pauseVisible=true;pauseAnimation=b.animate(this.pauseFrames,{duration:360,easing:'cubic-bezier(.22,.61,.36,1)',fill:'both'});pauseAnimation.finish();pauseAnimation.onfinish=()=>{if(!pauseVisible)b.hidden=true;};}catch{}
  },
  // A started game resumes as the reverse starts; Esc keeps the battle paused for the pause-button hand-off.
  reverse(done,keepPaused=false){
    this.dir=-1;this.done=done;
    if(keepPaused&&this.geometry){
      // Measure the real pause button so the stone lands on its first frame exactly.
      const b=$('pause-indicator'),hidden=b?.hidden;if(b)b.hidden=false;const size=b?.offsetWidth||0;if(b)b.hidden=hidden;
      if(size>0)this.geometry.small=Math.min(1,1.4*size/(2*this.geometry.R));
      this.pauseTarget=!!b&&!!game?.s.paused&&!['won','lost'].includes(game.s.phase);
    }
    if(!keepPaused&&game?.s.paused&&game.s.phase!=='order'){if(game.nativeBaseline)game.resume();else game.s.paused=false;}
    this.play();
  },
  key(e){
    if(e.code!=='Escape'||e.isComposing)return;
    // In battle, a real Esc opens the start screen; synthetic Esc keeps cancelling the aim.
    if(game&&!this.mode&&e.isTrusted&&!showSetup&&this.cover.hidden&&activeTab===3&&activeEditor==='none'&&!window.SceneWorkspace?.enabled&&!focusedDialog&&!editorIO.busy&&!NativeViewTransition.active()&&!editorTextTarget(e.target)){
      e.preventDefault();e.stopImmediatePropagation();$('new-game').click();return;
    }
    if(this.mode!=='main'||this.leaving||this.cover.hasAttribute('data-start-advanced')||(focusedDialog&&focusedDialog!==this.cover))return;
    e.preventDefault();e.stopImmediatePropagation();
    if(this.dir<0||e.repeat)return;
    if(this.page==='start'||this.pendingPage==='start'){this.switchPage('front');return;}
    if(!game||this.rowDirection)return;
    const close=()=>$('close-setup').click();
    if(this.reduced()){close();return;}
    // The pause button has already settled on the timeline; hand it to the prototype finished, then close.
    this.handoff=true;this.reverse(()=>{if(this.pauseDriven)this.releasePause(true);close();},true);
  },
  setupGL(){
    const gl=this.glCanvas.getContext('webgl',{alpha:true,premultipliedAlpha:true,antialias:false,depth:false,stencil:false});if(!gl)return null;
    const shader=(type,source)=>{const s=gl.createShader(type);gl.shaderSource(s,source);gl.compileShader(s);if(!gl.getShaderParameter(s,gl.COMPILE_STATUS))throw Error('START_GLASS_SHADER '+gl.getShaderInfoLog(s));return s;};
    try{
      const program=gl.createProgram();
      // readPixels rows become ImageData rows; flip the shader's Y to keep cursor lighting upright.
      gl.attachShader(program,shader(gl.VERTEX_SHADER,'attribute vec2 a;varying vec2 v;void main(){v=vec2(a.x,-a.y);gl_Position=vec4(a,0.,1.);}'));
      gl.attachShader(program,shader(gl.FRAGMENT_SHADER,this.fragment));
      gl.linkProgram(program);if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error('START_GLASS_LINK');
      gl.useProgram(program);
      const buffer=gl.createBuffer();gl.bindBuffer(gl.ARRAY_BUFFER,buffer);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array([-1,-1,3,-1,-1,3]),gl.STATIC_DRAW);
      const a=gl.getAttribLocation(program,'a');gl.enableVertexAttribArray(a);gl.vertexAttribPointer(a,2,gl.FLOAT,false,0,0);
      this.uniforms=Object.fromEntries(['uL','uE','uAA','uA'].map(n=>[n,gl.getUniformLocation(program,n)]));
      this.program=program;this.vertexBuffer=buffer;this.position=a;
      this.frameKey=null;
      return gl;
    }catch(error){console.warn(error.message);return null;}
  },
  render(alpha){
    const gl=this.gl;if(!gl||gl.isContextLost()){this.renderPending=false;return;}const u=this.uniforms;
    // Bound readback while moving; the first settled frame restores the full layout resolution.
    const moving=this.dir||this.rowDirection||this.leaving||this.light.some((v,i)=>v!==this.target[i]);
    const limit=moving?768:1600,w=Math.min(this.glCanvas.width,limit),h=Math.min(this.glCanvas.height,limit),aa=2*this.extent/w;
    const key=[w,h,...this.light,aa,alpha].join('|');if(key===this.frameKey){this.renderPending=false;return;}
    gl.useProgram(this.program);gl.bindBuffer(gl.ARRAY_BUFFER,this.vertexBuffer);gl.enableVertexAttribArray(this.position);gl.vertexAttribPointer(this.position,2,gl.FLOAT,false,0,0);
    gl.viewport(0,0,w,h);gl.clearColor(0,0,0,0);gl.clear(gl.COLOR_BUFFER_BIT);
    // PointLight sits at the cursor, lifted toward the viewer.
    gl.uniform3f(u.uL,this.light[0],this.light[1],1.25);gl.uniform1f(u.uE,this.extent);gl.uniform1f(u.uAA,aa);gl.uniform1f(u.uA,alpha);
    gl.drawArrays(gl.TRIANGLES,0,3);
    if(!this.framePixels||this.framePixels.width!==w||this.framePixels.height!==h)this.framePixels=new ImageData(w,h);
    const pixels=this.framePixels.data;
    gl.readPixels(0,0,w,h,gl.RGBA,gl.UNSIGNED_BYTE,pixels);
    // A GPU reset can return a blank/solid frame before Context loss arrives. Keep the last good CPU image.
    if(gl.isContextLost()||gl.getError()!==gl.NO_ERROR||!pixels[(Math.floor(h/2)*w+Math.floor(w/2))*4+3]||pixels[3]>8){
      if(!this.renderPending)this.renderDeadline=performance.now()+2000;
      this.renderPending=performance.now()<this.renderDeadline;return;
    }
    if(this.canvas.width!==w||this.canvas.height!==h){this.canvas.width=w;this.canvas.height=h;}
    this.image.putImageData(this.framePixels,0,0);
    this.frameKey=key;
    this.renderPending=false;
  },
  // Lens-profile glass disc (MI_Glass body/edge tint, IOR 1.52) lit by one point light; the caustic lands opposite the light.
  fragment:`precision highp float;
varying vec2 v;uniform vec3 uL;uniform float uE,uAA,uA;
const vec3 BODY=vec3(.75,.9,.97),EDGE=vec3(.86,.96,1.);
float sat(float x){return clamp(x,0.,1.);}
void main(){
  vec2 p=v*uE;float r=length(p);
  vec2 c=-uL.xy/(uL.z+1.)*.45;float cl=length(c);if(cl>.6)c*=.6/cl;
  float s=sqrt(max(1.-r*r,1e-3)),k=.42;
  vec3 n=normalize(vec3(k*p/s,1.)),P=vec3(p,k*s),Lv=uL-P,V=vec3(0.,0.,1.);
  float d2=dot(Lv,Lv),att=3./(1.+.08*d2);vec3 L=Lv*inversesqrt(d2),H=normalize(L+V);
  float nh=max(dot(n,H),0.),spec=(pow(nh,400.)*6.+pow(nh,40.)*.35)*att;
  float F=.04+.96*pow(1.-max(n.z,0.),5.);
  vec3 R=reflect(-V,n);
  vec3 env=vec3(.02,.025,.03)+EDGE*.06*sat(R.y*.5+.5)+vec3(pow(max(dot(R,L),0.),12.)*.9*att);
  vec3 T=refract(-V,n,1./1.52);float th=2.*P.z;
  vec2 dq=p+T.xy/max(-T.z,.2)*th*.6-c;
  float caus=(exp(-dot(dq,dq)/.012)*1.8+exp(-dot(dq,dq)/.09)*.35)*sat(uL.z*.6+.2)*att;
  vec2 ld=length(uL.xy)>1e-4?normalize(uL.xy):vec2(-.7071,.7071);
  float ring=smoothstep(.72,.97,r)*(1.-smoothstep(.97,1.,r))*(.25+.75*sat(dot(p/max(r,1e-4),-ld)));
  vec3 trans=BODY*(.04+caus+ring*.5*att)*mix(vec3(1.),BODY,sat(th));
  vec3 col=trans*(1.-F)+env*F+vec3(spec)+EDGE*smoothstep(.93,1.,r)*.15;
  float inside=1.-smoothstep(1.-uAA,1.+uAA,r);
  vec2 fq=p-c*1.8;vec3 floorLight=BODY*exp(-dot(fq,fq)/.6)*.08*att*(1.-smoothstep(uE*.7,uE*.97,r));
  col=mix(floorLight,col,inside);col=pow(col/(1.+col),vec3(1./2.2));
  float alpha=max(inside,max(col.r,max(col.g,col.b)));
  gl_FragColor=vec4(col,alpha)*uA;
}`
};
NativeStartMenu.init();
// While the menu still covers a started battle, the runtime must not capture the mouse (raw aim) or charge a shot.
for(const name of ['aimOwner','chargeOwner']){const original=NativeInput[name];NativeInput[name]=function(){return !NativeStartMenu.mode&&original.call(this);};}
// Blur UI (start menu, settings window, pause button, reward) is mostly gray: the play theme's colors keep lightness and alpha and 22% of their tint.
const NativeGrayTheme={
  tint:.22,names:['--frosted-surface','--ui-surface','--hud-surface','--ui-text','--ui-muted','--hud-ink','--ui-border','--setting-accent','--setting-empty'],
  gray(value){
    const v=value.trim();let c=null;
    const hex=/^#([0-9a-f]{6})([0-9a-f]{2})?$/i.exec(v);
    if(hex)c=[0,2,4].map(i=>parseInt(hex[1].slice(i,i+2),16)).concat(hex[2]?parseInt(hex[2],16)/255:1);
    const fn=/^rgba?\(([^)]+)\)$/i.exec(v);
    if(fn){const p=fn[1].split(',').map(Number);if(p.length>=3&&p.every(Number.isFinite))c=[p[0],p[1],p[2],p[3]??1];}
    if(!c)return value;
    const l=.2126*c[0]+.7152*c[1]+.0722*c[2],k=v=>Math.round(Math.max(0,Math.min(255,l+(v-l)*this.tint)));return 'rgba('+k(c[0])+','+k(c[1])+','+k(c[2])+','+c[3]+')';
  },
  apply(){const style=$('play-screen')?.style;if(!style)return;for(const name of this.names){const v=style.getPropertyValue(name);if(v)style.setProperty(name,this.gray(v));}}
};
const nativeOriginalPlayTheme=applyPlayTheme;
applyPlayTheme=function(){const result=nativeOriginalPlayTheme.apply(this,arguments);NativeGrayTheme.apply();return result;};
NativeGrayTheme.apply();
