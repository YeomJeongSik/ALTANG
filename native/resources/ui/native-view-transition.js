'use strict';
const NativeViewTransition={
  pending:null,serial:0,duration:600,
  begin(){
    this.cancel();
    if(!game?.nativeBaseline||SceneWorkspace.enabled||showSetup)return;
    this.pending={game,generation:game.nativeGeneration,serial:++this.serial,start:null};
    const animate=()=>{
      if(!this.pending)return;
      if(rendererWanted!=='3d'||showSetup||SceneWorkspace.enabled||document.hidden||renderer3D?.lost||this.pending.game!==game||this.pending.generation!==game.nativeGeneration){this.cancel();return;}
      drawBoard();this.animation=requestAnimationFrame(animate);
    };
    this.animation=requestAnimationFrame(animate);
  },
  cancel(){if(this.animation)cancelAnimationFrame(this.animation);this.animation=null;this.pending=null;},
  active(){return !!this.pending;},
  sample(width,height){
    const p=this.pending;
    if(!p)return null;
    if(p.game!==game||p.generation!==game.nativeGeneration||rendererWanted!=='3d'||SceneWorkspace.enabled||showSetup||document.hidden){this.cancel();return null;}
    const now=performance.now();p.start??=now;
    return {serial:p.serial,progress:Math.min(1,(now-p.start)/this.duration),scale:visibleBoardViewport(width,height,width/canvas.getBoundingClientRect().width).scale};
  },
  drawn(packet){
    if(packet?.progress===1){this.cancel();drawBoard();requestAimPointer();}
  },
  // Position, yaw and elevation use the same linear progress on both render paths.
  blend(eye,target,offset,packet,heightPixels,fov=45){
    const t=packet.progress,direction=eye.map((v,i)=>v-target[i]),distance=Math.hypot(...direction);
    const yaw=Math.atan2(direction[2],direction[0]),delta=((yaw-Math.PI/2+Math.PI)%(2*Math.PI)+2*Math.PI)%(2*Math.PI)-Math.PI;
    const elevation=Math.PI/2+(Math.asin(Math.max(-1,Math.min(1,direction[1]/distance)))-Math.PI/2)*t,angle=Math.PI/2+delta*t;
    const height=heightPixels/(200*packet.scale*Math.tan(fov*Math.PI/360));
    const position=eye.map((v,i)=>(i===1?height:0)*(1-t)+v*t),out=[Math.cos(angle)*Math.cos(elevation),Math.sin(elevation),Math.sin(angle)*Math.cos(elevation)];
    const length=height+(distance-height)*t;
    return {eye:position,target:position.map((v,i)=>v-out[i]*length),up:[-Math.sin(elevation)*Math.cos(angle),Math.cos(elevation),-Math.sin(elevation)*Math.sin(angle)],offset:offset*t};
  }
};
const originalNativeTransitionMode=setRendererMode;
setRendererMode=function(mode,scene){
  if(mode==='2d'||scene||SceneWorkspace.enabled)NativeViewTransition.cancel();
  return originalNativeTransitionMode(mode,scene);
};
const originalNativeCanAim=canAim;
canAim=function(){return !NativeViewTransition.active()&&originalNativeCanAim();};
const originalNativeCamera=Render3D.View.prototype.prepareCamera;
Render3D.View.prototype.prepareCamera=function(owner,visual){
  originalNativeCamera.call(this,owner,visual);
  if(owner!==game||SceneWorkspace.enabled||visual.viewId&&visual.viewId!=='A')return;
  const packet=NativeViewTransition.sample(this.target.w,this.target.h);this.nativeTransitionPacket=packet;
  if(!packet||packet.progress===1)return;
  const frame=NativeViewTransition.blend(this.eye,this.camera.c,this.camera.offset,packet,this.target.h,this.settings.fov);
  this.eye=frame.eye;this.view=Render3D.lookAt(frame.eye,frame.target,frame.up);
  this.projection=Render3D.perspective(this.rect.width/this.rect.height,this.settings.fov,frame.offset);
  this.vp=Render3D.multiply(this.projection,this.view);this.invVP=Render3D.inverse(this.vp);
  this.right=[this.view[0],this.view[4],this.view[8]];this.up=[this.view[1],this.view[5],this.view[9]];this.cameraMoving=true;
};
const originalNativeTransitionDraw=NativeBaselineView.prototype.draw;
NativeBaselineView.prototype.draw=function(owner,visual){
  this.nativeTransitionPacket=null;
  const result=originalNativeTransitionDraw.call(this,owner,visual);
  if(result&&owner===game)NativeViewTransition.drawn(this.nativeTransitionPacket);
  return result;
};
addEventListener('blur',()=>NativeViewTransition.cancel());
document.addEventListener('visibilitychange',()=>{if(document.hidden)NativeViewTransition.cancel();});
