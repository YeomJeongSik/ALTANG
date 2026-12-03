'use strict';
const NativeViewTransition={
  pending:null,serial:0,duration:300,
  begin(){
    this.cancel();
    if(!game?.nativeBaseline||SceneWorkspace.enabled||showSetup||matchMedia('(prefers-reduced-motion: reduce)').matches)return;
    this.pending={game,generation:game.nativeGeneration,serial:++this.serial,start:null};
    this.controls();
    const animate=()=>{
      if(!this.pending)return;
      if(rendererWanted!=='3d'||showSetup||SceneWorkspace.enabled||document.hidden||renderer3D?.lost||this.pending.game!==game||this.pending.generation!==game.nativeGeneration){this.cancel();return;}
      drawBoard();this.animation=requestAnimationFrame(animate);
    };
    this.animation=requestAnimationFrame(animate);
  },
  cancel(){if(this.animation)cancelAnimationFrame(this.animation);const changed=!!this.pending;this.animation=null;this.pending=null;if(changed){aimLockEligible=canLockAim();renderGame();drawBoard();}},
  controls(){
    if(!this.active())return;
    for(const id of ['fire','cancel-aim','angle','angle-number'])$(id).disabled=true;
    $('control-reason').textContent='카메라 전환 중 · Esc로 전환 종료';
  },
  active(){return !!this.pending;},
  sample(width,height,view,visual){
    const p=this.pending;
    if(!p)return null;
    if(p.game!==game||p.generation!==game.nativeGeneration||rendererWanted!=='3d'||SceneWorkspace.enabled||showSetup||document.hidden){this.cancel();return null;}
    if(visual.reduced){this.cancel();return null;}
    const viewport=visibleBoardViewport(width,height,width/canvas.getBoundingClientRect().width);
    const scope=JSON.stringify([width,height,viewport.scale,view.settings.fov,view.settings.aimElevation,view.settings.overviewElevation,view.safeBottom,game.s.actorId,game.s.stage,game.s.round,game.s.cursor,game.s.phase,visual.cinematic?.key]);
    const now=NativeFramePacer.now();p.start??=now;
    if(p.scope!==scope){
      if(p.destination){const previous=this.packet(p,now),velocity=this.trajectory(previous,p.height,p.fov).velocity;p.origin=this.blend(previous,p.height,p.fov);p.velocity=velocity;p.segmentStart=now;}
      p.scope=scope;p.destination={eye:[...view.eye],target:[...view.camera.c],offset:view.camera.offset,camera:{...view.camera,c:[...view.camera.c]}};
      p.scale=viewport.scale;p.height=height;p.fov=view.settings.fov;p.serial=++this.serial;
    }
    return this.packet(p,now);
  },
  packet(p,now){return {serial:p.serial,progress:Math.min(1,(now-p.start)/this.duration),segmentProgress:p.origin?(now>=p.start+this.duration?1:Math.min(1,(now-p.segmentStart)/Math.max(1,p.start+this.duration-p.segmentStart))):null,segmentDuration:p.origin?Math.max(1,p.start+this.duration-p.segmentStart):this.duration,velocity:p.velocity,origin:p.origin,scale:p.scale,destination:p.destination};},
  drawn(packet){
    if(packet?.progress===1){this.cancel();drawBoard();requestAimPointer();}
  },
  // Cubic Hermite keeps endpoint speed zero and carries current speed across retargets.
  trajectory(packet,heightPixels,fov=45){
    const {eye,target,offset}=packet.destination;
    const height=heightPixels/(200*packet.scale*Math.tan(fov*Math.PI/360));
    const origin=packet.origin||{eye:[0,height,0],target:[0,0,0],offset:0},t=packet.segmentProgress??packet.progress;
    const from=origin.eye.map((v,i)=>v-origin.target[i]),direction=eye.map((v,i)=>v-target[i]),distance=Math.hypot(...direction),fromDistance=Math.hypot(...from);
    const yaw=packet.origin?Math.atan2(from[2],from[0]):Math.PI/2,goalYaw=Math.atan2(direction[2],direction[0]),delta=((goalYaw-yaw+Math.PI)%(2*Math.PI)+2*Math.PI)%(2*Math.PI)-Math.PI;
    const fromElevation=Math.asin(Math.max(-1,Math.min(1,from[1]/fromDistance))),goalElevation=Math.asin(Math.max(-1,Math.min(1,direction[1]/distance)));
    const start=[...origin.eye,yaw,fromElevation,fromDistance,origin.offset],goal=[...eye,yaw+delta,goalElevation,distance,offset],duration=packet.segmentDuration||this.duration;
    const weight=t*t*(3-2*t),tangent=t*(t-1)*(t-1),slope=6*t*(1-t),tangentSlope=3*t*t-4*t+1;
    return {values:start.map((value,i)=>value+(goal[i]-value)*weight+(packet.velocity?.[i]||0)*duration*tangent),velocity:start.map((value,i)=>(goal[i]-value)*slope/duration+(packet.velocity?.[i]||0)*tangentSlope)};
  },
  blend(packet,heightPixels,fov=45){
    const {values}=this.trajectory(packet,heightPixels,fov),position=values.slice(0,3),[angle,elevation,length,offset]=values.slice(3),out=[Math.cos(angle)*Math.cos(elevation),Math.sin(elevation),Math.sin(angle)*Math.cos(elevation)];
    return {eye:position,target:position.map((v,i)=>v-out[i]*length),up:[-Math.sin(elevation)*Math.cos(angle),Math.cos(elevation),-Math.sin(elevation)*Math.sin(angle)],offset};
  }
};
const originalNativeTransitionMode=setRendererMode;
setRendererMode=function(mode,scene){
  const result=originalNativeTransitionMode(mode,scene);
  if(mode==='2d'||scene||SceneWorkspace.enabled)NativeViewTransition.cancel();
  return result;
};
const originalNativeCanAim=canAim;
canAim=function(){return !NativeViewTransition.active()&&originalNativeCanAim();};
const originalNativeTransitionUI=renderGame;
renderGame=function(){const result=originalNativeTransitionUI.apply(this,arguments);NativeViewTransition.controls();return result;};
const originalNativeCamera=Render3D.View.prototype.prepareCamera;
Render3D.View.prototype.prepareCamera=function(owner,visual){
  const battle=owner===game&&!SceneWorkspace.enabled&&(!visual.viewId||visual.viewId==='A');
  // Capture the final goal, not an intermediate pose of the older camera animation.
  originalNativeCamera.call(this,owner,battle&&NativeViewTransition.active()?{...visual,snap:true}:visual);
  if(!battle)return;
  const width=this.nativeCameraSize?.[0]||this.target?.w||this.canvas.width,height=this.nativeCameraSize?.[1]||this.target?.h||this.canvas.height;
  const packet=NativeViewTransition.sample(width,height,this,visual);this.nativeTransitionPacket=packet;
  const frame=packet?NativeViewTransition.blend(packet,height,this.settings.fov):{eye:[...this.eye],target:[...this.camera.c],up:[0,1,0],offset:this.camera.offset};
  this.nativeCamera={...frame,fov:this.settings.fov};
  if(!packet)return;
  this.camera={...packet.destination.camera,c:[...packet.destination.camera.c]};this.cameraTurning=false;
  this.eye=frame.eye;this.view=Render3D.lookAt(frame.eye,frame.target,frame.up);
  this.projection=Render3D.perspective(this.rect.width/this.rect.height,this.settings.fov,frame.offset);
  this.vp=Render3D.multiply(this.projection,this.view);this.invVP=Render3D.inverse(this.vp);
  this.right=[this.view[0],this.view[4],this.view[8]];this.up=[this.view[1],this.view[5],this.view[9]];this.cameraMoving=true;
};
const originalNativeTransitionDraw=NativeBaselineView.prototype.draw;
NativeBaselineView.prototype.draw=function(owner,visual){
  this.nativeTransitionPacket=null;
  const result=originalNativeTransitionDraw.call(this,owner,visual);
  if(result&&owner===game&&(!this.nativeVisualState||!this.nativeTimings?.deferred))NativeViewTransition.drawn(this.nativeTransitionPacket);
  return result;
};
addEventListener('blur',()=>NativeViewTransition.cancel());
document.addEventListener('visibilitychange',()=>{if(document.hidden)NativeViewTransition.cancel();});
addEventListener('keydown',event=>{
  if(event.code!=='Escape'||event.isComposing||focusedDialog||editorIO.busy||!NativeViewTransition.active())return;
  NativeViewTransition.cancel();releaseAimPointer();cancelAim();event.preventDefault();event.stopImmediatePropagation();
},true);
matchMedia('(prefers-reduced-motion: reduce)').addEventListener('change',event=>{if(event.matches)NativeViewTransition.cancel();});
