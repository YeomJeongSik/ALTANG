'use strict';
const NativeViewTransition={
  pending:null,serial:0,duration:300,overlapDuration:180,
  begin(mode='3d'){
    if(!game?.nativeBaseline||SceneWorkspace.enabled||showSetup||matchMedia('(prefers-reduced-motion: reduce)').matches)return false;
    const old=this.pending,frame=old?.presented||old?.last;
    const origin=frame||((rendererWanted==='3d'&&renderer3D?.nativeCamera)?structuredClone(renderer3D.nativeCamera):null);
    const motion=old?.presentedPacket?this.trajectory(old.presentedPacket):null,alpha=old?.alpha;
    this.cancel(false,true);
    this.pending={mode,origin,alpha:alpha??(mode==='2d'?0:1),alphaFrom:alpha??(mode==='2d'?0:1),interrupted:alpha!==undefined,velocity:motion?.velocity,acceleration:motion?.acceleration,game,generation:game.nativeGeneration,serial:++this.serial,start:null};
    releaseAimPointer();this.controls();
    const animate=()=>{
      if(!this.pending)return;
      if(rendererWanted!=='3d'||showSetup||SceneWorkspace.enabled||document.hidden||renderer3D?.lost||this.pending.game!==game||this.pending.generation!==game.nativeGeneration){this.cancel();return;}
      drawBoard();this.animation=requestAnimationFrame(animate);
    };
    this.animation=requestAnimationFrame(animate);return true;
  },
  cancel(redraw=true,preserveOverlay=false){
    if(this.animation)cancelAnimationFrame(this.animation);
    const previous=this.pending;this.animation=null;this.pending=null;if(this.overlay&&!preserveOverlay){this.overlay.hidden=true;this.overlay.width=this.overlay.height=1;}
    if(previous&&redraw){if(previous.mode==='2d')originalNativeTransitionMode('2d');aimLockEligible=canLockAim();renderGame();drawBoard();}
  },
  controls(){
    if(!this.active())return;
    for(const id of ['fire','cancel-aim','angle','angle-number'])$(id).disabled=true;
    $('control-reason').textContent='카메라 전환 중 · Esc로 전환 종료';
  },
  active(){return !!this.pending;},
  top(width,height,fov){
    const scale=visibleBoardViewport(width,height,width/canvas.getBoundingClientRect().width).scale;
    return {eye:[0,height/(200*scale*Math.tan(fov*Math.PI/360)),0],target:[0,0,0],up:[0,0,-1],offset:0};
  },
  sample(width,height,view,visual){
    const p=this.pending;if(!p)return null;
    if(p.game!==game||p.generation!==game.nativeGeneration||rendererWanted!=='3d'||SceneWorkspace.enabled||showSetup||document.hidden||visual.reduced){this.cancel();return null;}
    const scope=JSON.stringify([width,height,view.settings.fov,view.settings.aimElevation,view.settings.overviewElevation,view.safeBottom,game.s.actorId,game.s.stage,game.s.round,game.s.cursor,game.s.phase,visual.cinematic?.key]);
    const now=performance.now();p.start??=now;p.end??=p.start+this.duration;
    if(p.scope!==scope){
      if(p.destination){const previous=this.packet(p,now);const motion=this.trajectory(previous);p.velocity=motion.velocity;p.acceleration=motion.acceleration;p.origin=this.blend(previous);p.segmentStart=now;p.end=Math.max(p.end,now+120);p.alphaFrom=p.alpha??p.alphaFrom;p.fadeStart=now;p.fadeEnd=Math.min(p.end,now+this.overlapDuration);}
      p.scope=scope;p.camera={...view.camera,c:[...view.camera.c]};p.height=height;p.fov=view.settings.fov;
      p.origin??=this.top(width,height,p.fov);
      p.destination=p.mode==='2d'?this.top(width,height,p.fov):{eye:[...view.eye],target:[...view.camera.c],offset:view.camera.offset};
      p.serial=++this.serial;
    }
    p.fadeStart??=p.mode==='2d'&&!p.interrupted?Math.max(p.start,p.end-this.overlapDuration):p.start;
    p.fadeEnd??=Math.min(p.end,p.fadeStart+this.overlapDuration);
    const packet=this.packet(p,now);p.last=this.blend(packet,height,p.fov);return packet;
  },
  packet(p,now){
    const duration=Math.max(1,p.end-(p.segmentStart??p.start));
    return {serial:p.serial,alpha:this.opacity(p,now),progress:Math.min(1,Math.max(0,(now-p.start)/(p.end-p.start))),segmentProgress:Math.min(1,Math.max(0,(now-(p.segmentStart??p.start))/duration)),segmentDuration:duration,velocity:p.velocity,acceleration:p.acceleration,origin:p.origin,destination:p.destination,camera:p.camera};
  },
  drawn(packet){
    const p=this.pending;if(!p||!packet)return;
    if(!p.presented){const delay=Math.max(0,performance.now()-p.start);for(const key of ['start','end','segmentStart','fadeStart','fadeEnd'])if(p[key]!=null)p[key]+=delay;}
    p.presented=this.blend(packet,p.height,p.fov);p.presentedPacket=packet;
    if(packet.progress===1){
      const mode=p.mode;this.cancel(false);
      if(mode==='2d')originalNativeTransitionMode('2d');
      renderGame();drawBoard();if(mode==='3d')requestAimPointer();
    }
  },
  opacity(p,now){
    const start=p.fadeStart??p.start,end=p.fadeEnd??p.end,t=Math.max(0,Math.min(1,(now-start)/Math.max(1,end-start)));
    const smooth=t*t*t*(10+t*(-15+6*t));return p.alphaFrom+((p.mode==='2d'?1:0)-p.alphaFrom)*smooth;
  },
  overlap(packet,view){
    const p=this.pending;if(!p||!packet)return;
    const alpha=packet.alpha;p.alpha=alpha;
    if(alpha<=0){if(this.overlay)this.overlay.hidden=true;return;}
    const frame=view.nativeFrame,currentNative=view.nativeVisualState&&frame?.generation===game.nativeGeneration;
    const display=currentNative?frame.displayGame:game,rect=canvas.getBoundingClientRect();
    const key=JSON.stringify([NativeBoard.presentationKey(display),rect.width,rect.height,canvas3D.width,canvas3D.height,devicePixelRatio,view.contextGeneration,editorDB.generation,editorDB.revision,editorRuntime.revision,appliedGraphics,playBackground(),view.nativeVisualState?.key]);
    if(p.overlapKey!==key||!this.overlay){
      NativeBoard.key='';NativeBoard.nextBudgetAt=-Infinity;
      try{NativeBoard.draw(display,sceneMaterials(),true,true);}catch{sourceNativeBoardDraw();}
      this.overlay??=Object.assign(document.createElement('canvas'),{className:'native-view-overlap'});
      this.overlay.width=canvas.width;this.overlay.height=canvas.height;this.overlay.getContext('2d').drawImage(canvas,0,0);
      canvas.parentElement.append(this.overlay);p.overlapKey=key;
    }
    this.overlay.hidden=false;this.overlay.style.opacity=String(alpha);
  },
  // Interpolate the look target, not eye and direction independently.
  trajectory(packet){
    const origin=packet.origin,{eye,target,offset}=packet.destination;
    const from=origin.eye.map((v,i)=>v-origin.target[i]),direction=eye.map((v,i)=>v-target[i]),distance=Math.hypot(...direction),fromDistance=Math.hypot(...from);
    const yaw=Math.hypot(from[0],from[2])<1e-8?Math.PI/2:Math.atan2(from[2],from[0]);
    const goalYaw=Math.hypot(direction[0],direction[2])<1e-8?Math.PI/2:Math.atan2(direction[2],direction[0]);
    const delta=((goalYaw-yaw+Math.PI)%(2*Math.PI)+2*Math.PI)%(2*Math.PI)-Math.PI;
    const fromElevation=Math.asin(Math.max(-1,Math.min(1,from[1]/fromDistance))),goalElevation=Math.asin(Math.max(-1,Math.min(1,direction[1]/distance)));
    const start=[...origin.target,yaw,fromElevation,fromDistance,origin.offset],goal=[...target,yaw+delta,goalElevation,distance,offset],duration=packet.segmentDuration||this.duration,t=packet.segmentProgress??packet.progress;
    const weight=t*t*t*(10+t*(-15+6*t)),slope=30*t*t*(t-1)*(t-1),curve=60*t*(2*t*t-3*t+1);
    const tangent=t-6*t**3+8*t**4-3*t**5,tangentSlope=1-18*t*t+32*t**3-15*t**4,tangentCurve=-36*t+96*t*t-60*t**3;
    const bend=.5*t*t-1.5*t**3+1.5*t**4-.5*t**5,bendSlope=t-4.5*t*t+6*t**3-2.5*t**4,bendCurve=1-9*t+18*t*t-10*t**3;
    return {values:start.map((value,i)=>value+(goal[i]-value)*weight+(packet.velocity?.[i]||0)*duration*tangent+(packet.acceleration?.[i]||0)*duration*duration*bend),
      velocity:start.map((value,i)=>(goal[i]-value)*slope/duration+(packet.velocity?.[i]||0)*tangentSlope+(packet.acceleration?.[i]||0)*duration*bendSlope),
      acceleration:start.map((value,i)=>(goal[i]-value)*curve/(duration*duration)+(packet.velocity?.[i]||0)*tangentCurve/duration+(packet.acceleration?.[i]||0)*bendCurve)};
  },
  blend(packet){
    const {values}=this.trajectory(packet),target=values.slice(0,3),[angle,elevation,distance,offset]=values.slice(3),out=[Math.cos(angle)*Math.cos(elevation),Math.sin(elevation),Math.sin(angle)*Math.cos(elevation)];
    return {eye:target.map((v,i)=>v+out[i]*distance),target,up:[-Math.sin(elevation)*Math.cos(angle),Math.cos(elevation),-Math.sin(elevation)*Math.sin(angle)],offset};
  }
};
const originalNativeTransitionMode=setRendererMode;
setRendererMode=function(mode,scene){
  if(!scene&&!SceneWorkspace.enabled&&['2d','3d'].includes(mode)&&(NativeViewTransition.pending||rendererWanted!==mode)){
    if((mode==='3d'||renderer3D?.ready&&rendererMode==='3d')&&NativeViewTransition.begin(mode)){
      if(mode==='2d')return Promise.resolve(true);
      return originalNativeTransitionMode('3d',false).then(ready=>{if(!ready)NativeViewTransition.cancel();return ready;});
    }
  }
  NativeViewTransition.cancel(false);return originalNativeTransitionMode(mode,scene);
};
const originalNativeCanAim=canAim;
canAim=function(){return !NativeViewTransition.active()&&originalNativeCanAim();};
const originalNativeTransitionUI=renderGame;
renderGame=function(){const result=originalNativeTransitionUI.apply(this,arguments);if(game?.nativeBaseline&&canAim()){if(NativeInput.rawActive)$('control-reason').textContent='중앙 조준 · 마우스 상대 이동 · SPACE 발사 · Esc 커서 해제';else if(NativeInput.userReleased)$('control-reason').textContent='커서 해제됨 · 전장 클릭으로 중앙 조준 재개';}NativeViewTransition.controls();return result;};
const originalNativeCamera=Render3D.View.prototype.prepareCamera;
Render3D.View.prototype.prepareCamera=function(owner,visual){
  const battle=owner===game&&!SceneWorkspace.enabled&&(!visual.viewId||visual.viewId==='A');
  originalNativeCamera.call(this,owner,battle&&NativeViewTransition.active()?{...visual,snap:true}:visual);
  if(!battle)return;
  const width=this.nativeCameraSize?.[0]||this.target?.w||this.canvas.width,height=this.nativeCameraSize?.[1]||this.target?.h||this.canvas.height;
  const packet=NativeViewTransition.sample(width,height,this,visual);this.nativeTransitionPacket=packet;
  const frame=packet?NativeViewTransition.blend(packet):{eye:[...this.eye],target:[...this.camera.c],up:[0,1,0],offset:this.camera.offset};
  this.nativeCamera={...frame,fov:this.settings.fov};if(!packet)return;
  this.camera={...packet.camera,c:[...packet.camera.c]};this.cameraTurning=false;
  this.eye=frame.eye;this.view=Render3D.lookAt(frame.eye,frame.target,frame.up);
  this.projection=Render3D.perspective(this.rect.width/this.rect.height,this.settings.fov,frame.offset);
  this.vp=Render3D.multiply(this.projection,this.view);this.invVP=Render3D.inverse(this.vp);
  this.right=[this.view[0],this.view[4],this.view[8]];this.up=[this.view[1],this.view[5],this.view[9]];this.cameraMoving=true;
};
const originalNativeTransitionDraw=NativeBaselineView.prototype.draw;
NativeBaselineView.prototype.draw=function(owner,visual){
  this.nativeTransitionPacket=null;
  const result=originalNativeTransitionDraw.call(this,owner,visual);
  const packet=this.nativeVisualState?this.nativeFrame?.transition:this.nativeTransitionPacket;
  if(result&&owner===game&&packet?.serial===NativeViewTransition.pending?.serial){NativeViewTransition.overlap(packet,this);NativeViewTransition.drawn(packet);}
  return result;
};
addEventListener('blur',()=>NativeViewTransition.cancel());
document.addEventListener('visibilitychange',()=>{if(document.hidden)NativeViewTransition.cancel();});
addEventListener('keydown',event=>{
  if(event.code!=='Escape'||event.isComposing||focusedDialog||editorIO.busy||!NativeViewTransition.active())return;
  NativeViewTransition.cancel();releaseAimPointer();cancelAim();event.preventDefault();event.stopImmediatePropagation();
},true);
matchMedia('(prefers-reduced-motion: reduce)').addEventListener('change',event=>{if(event.matches)NativeViewTransition.cancel();});
