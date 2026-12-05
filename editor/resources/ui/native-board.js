'use strict';
const sourceNativeBoardDraw=drawBoard2D;
const NativeBoard={
  image:null,canvas:null,
  presentationKey(game){
    const s=game.s,materials=this.materials2D(sceneMaterials()),time=m=>!!m?.bundle?.extensions.alkkagiEditor.shadow.dependencies.time,data=NativeBattleVisual.views.get('2d');
    const sceneTime=[data?.field,...[...(data?.descriptors.values()||[])].map(d=>d.high)].some(d=>d?.bindings?.some(b=>time(b.material)));
    const animated=s.effects.length||game.magneticFields().length||time(materials.field)||s.units.some(u=>time(materials.unit(u)))||sceneTime;
    return [game.nativeGeneration,s.units,s.phase,s.paused,s.actorId,s.stage,s.round,s.cursor,NativeInput.sequence,NativeInput.aimPower(game),animated?s.clock:0,s.effects];
  },
  materialViews:new WeakMap(),
  materials2D(materials){
    const cached=this.materialViews.get(materials);if(cached)return cached;
    const project=editorDB.snapshot,editor=project.extensions.alkkagiEditor,defaults=NativeStoneMaterialRefs,roles=new Set();
    const templates=editor.visualTemplates.map(t=>{
      if(t.materialRef.kind!=='Instance'||t.materialRef.id!==defaults[t.id])return t;
      roles.add(t.id);return {...t,materialRef:{kind:'Master',id:'legacy'}};
    });
    if(!roles.size)return materials;
    const legacy=EditorMaterials.material(project,{kind:'Master',id:'legacy'}),isDefault=u=>roles.has(u.boss?'boss':u.mat);
    const projected={...project,extensions:{...project.extensions,alkkagiEditor:{...editor,visualTemplates:templates}}};
    const view={...materials,field:roles.has('field')?legacy:materials.field,visualPlan:VisualDescriptor.build(projected),
      baseUnit:u=>isDefault(u)?legacy:materials.baseUnit(u),
      unit:u=>isDefault(u)?materials.overrideUnit(u)||legacy:materials.unit(u)};
    this.materialViews.set(materials,view);return view;
  },
  labels(game){
    const rows=[],text=(value,x,y,size,color,bold=false,alpha=1)=>rows.push({text:String(value),x,y,size,color,bold,alpha});
    for(const unit of game.s.units)text(game.label(unit),unit.x,unit.y+4,unit.boss?15:12,'#142319',true);
    for(const e of game.s.effects){const t=clamp(Math.max(game.s.clock-e.at,outEffectAges.get(e)||0)/.6,0,1);if(e.kind==='number'&&t<1)text(e.text,e.x,e.y-e.r-24-t*30,17,e.text.startsWith('+')?'#277749':e.side==='P'?'#a681cf':'#ef526c',true,1-t);}
    const actor=game.actor(),radius=actor?game.abilityRadius(actor):0;if(radius&&!bossDirector&&['prepare','aim','ai'].includes(game.s.phase))text('현재 위치 기준 종료 범위 '+radius,actor.x,actor.y-radius-10,11,actor.mat==='water'?'#176d92':actor.mat==='ice'?'#87dcee':'#a54426');
    return rows;
  },
  draw(game,materials=sceneMaterials(),force=false,composite=false){
    materials=this.materials2D(materials);
    const data=NativeBattleVisual.prepare(game,{materials,native2D:true});if(data.error)throw data.error;
    const surfaceIds=game.s.units.filter(u=>data.descriptors.get(u.id)?.high||materials.unit(u).masterId!=="legacy").map(u=>u.id),fieldSurface=!!data.field||materials.field.masterId!=="legacy";
    const rect=canvas.getBoundingClientRect(),ratio=devicePixelRatio||1,w=Math.max(64,Math.round(rect.width*ratio)),h=Math.max(64,Math.round(rect.height*ratio)),scale=Math.min(1,4096/w,4096/h,Math.sqrt(8294400/(w*h))),width=Math.max(64,Math.floor(w*scale)),height=Math.max(64,Math.floor(h*scale));
    if(canvas.width!==w||canvas.height!==h){canvas.width=w;canvas.height=h;this.presentedFrame=null;}
    const actor=game.actor(),viewport=visibleBoardViewport(width,height,ratio*scale);
    const aim=actor&&!bossDirector&&['prepare','aim','ai'].includes(game.s.phase)?NativeInput.aimRange(game,actor):null;
    const background=playBackground(),reduced=matchMedia('(prefers-reduced-motion: reduce)').matches;
    const scope=JSON.stringify([game.nativeGeneration,data.key,w,h,width,height,viewport,appliedGraphics,background,reduced,game.s.phase,game.s.paused,game.s.stage,game.s.round,game.s.cursor,game.s.actorId,game.s.units.map(u=>[u.id,u.hp]),NativeInput.charging(game)]),now=NativeFramePacer.now(),key=scope+'|'+game.nativeRevision+'|'+NativeInput.sequence;
    let rendered=this.key!==key&&NativeFramePacer.take(this,now,force||!NativeSceneStart.frame||!this.last||this.scope!==scope);
    let frame=rendered?NativeHost.call({op:'view-2d',generation:game.nativeGeneration,snapshotRevision:game.nativeRevision,surfaceIds,fieldSurface,graphics:appliedGraphics,width,height,viewport,pixelScope:scope,pixelKey:key,asyncPixels:!force&&this.scope===scope&&!(typeof NativeViewTransition!=='undefined'&&NativeViewTransition.active())&&!NativeInput.layoutPending,labels:this.labels(game),background,reduced,presentation:{angle:game.s.angle,power:NativeInput.aimPower(game),magneticFields:game.magneticFields(),aim,abilityRadius:actor?game.abilityRadius(actor):0}}):this.last;
    if(rendered){this.costMs=NativeHost.timings['view-2d'];if(frame.pending){frame=this.last;rendered=false;}else{this.scope=scope;this.key=frame.pixelKey||key;this.renderedAt=now;}}
    if(!frame)return;
    if(frame.battleFrame&&game.applyNativeFrame(frame.battleFrame)){updateSounds();NativeBattleAudio.sync(game);NativeUI.refresh(game);}
    NativeSceneStart.overlaySuppressed=false;this.rejected="";
    NativeSceneStart.frame=frame;NativeSceneStart.visual=data;
    if(!this.image||this.image.width!==width||this.image.height!==height)this.image=new ImageData(width,height);if(rendered)NativePixels.read(frame,this.image.data);
    this.timings={rendered,transferredBytes:rendered?width*height*4:0,ageMs:performance.now()-this.renderedAt};
    if(this.presentedFrame===frame){this.timings.submitted=false;if(!composite)NativeFrameStats.record('Native 2D',rendered,false,this.timings.ageMs);this.last=frame;return;}
    this.timings.submitted=true;this.presentedFrame=frame;NativeInput.presentGauge(game,frame.gaugeReceipt);
    if(!composite)NativeFrameStats.record('Native 2D',rendered,true,this.timings.ageMs);
    if(w===width&&h===height){ctx.setTransform(1,0,0,1,0,0);ctx.putImageData(this.image,0,0);this.last=frame;return;}
    this.canvas??=document.createElement('canvas');if(this.canvas.width!==width||this.canvas.height!==height){this.canvas.width=width;this.canvas.height=height;}this.canvas.getContext('2d').putImageData(this.image,0,0);
    ctx.setTransform(1,0,0,1,0,0);ctx.clearRect(0,0,w,h);ctx.drawImage(this.canvas,0,0,w,h);this.last=frame;
  }
};
drawBoard2D=function(){
  const fallback=()=>{if(game?.nativeBaseline){game.nativePresentedGauge=null;renderGauge();}NativeBoard.presentedFrame=null;NativeSceneStart.frame=NativeSceneStart.visual=null;NativeSceneStart.key='';return sourceNativeBoardDraw();};
  if(!game?.nativeBaseline||globalThis.NativeRecovery?.failed)return fallback();
  const materials=sceneMaterials(),scope=[game.nativeGeneration,editorDB.generation,editorDB.revision,editorRuntime.revision,canvas.width,canvas.height,devicePixelRatio,JSON.stringify(appliedGraphics),NativeBattleVisual.identity(materials),game.s.units.map(u=>u.id+':'+u.mat+':'+u.number).join(',')].join('|');
  if(NativeBoard.rejected===scope)return fallback();
  NativeSceneStart.overlaySuppressed=false;
  if(materials.customEffects)return fallback();
  try{return NativeBoard.draw(game,materials);}catch(error){
    if(error.message==='NATIVE_DISPLAY_STALE'){try{game.pullNative();NativeBoard.scope='';return NativeBoard.draw(game,materials);}catch(retryError){error=retryError;}}
    NativeBoard.error=error.message;NativeBoard.rejected=scope;NativeSceneStart.overlaySuppressed=true;NativeSceneStart.frame=NativeSceneStart.visual=null;renderNotice('Native 2D 대체 표시 · '+error.message,true);return fallback();
  }
};
canvas.addEventListener('contextlost',()=>{NativeBoard.presentedFrame=null;});
canvas.addEventListener('contextrestored',()=>{NativeBoard.presentedFrame=null;boardDirty=true;});
