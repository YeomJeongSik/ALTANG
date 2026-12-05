"""Package the pinned play UI and connect only the current Native state/display service."""
from pathlib import Path
import argparse,hashlib,json

SOURCE_SHA='c8613f7c0af2a62b6a5f4863fc278013ab90da2e9319e2161773539016daef97'
def stone_materials(text,output):
    import re
    seed=json.loads((Path(__file__).resolve().parents[1]/'assets/stone-materials.json').read_text(encoding='utf-8'))
    pattern=r'(<script id="editor-project" type="application/json">)(.*?)(</script>)'
    match=re.search(pattern,text,re.S)
    if not match:raise ValueError('STONE_MATERIAL_PROJECT_ANCHOR')
    document=json.loads(match[2]);project=document['project']
    builtins={m['id']:{k:v for k,v in m['committedBundle']['graph'].items() if k!='layout'} for m in project['masterMaterials'] if m['id'] in ['MM_Unlit','MM_StandardPBR']}
    for key,rows in [('assets',seed['assets']),('masterMaterials',seed['masters']),('materialInstances',seed['instances'])]:
        if {row['id'] for row in project[key]}&{row['id'] for row in rows}:raise ValueError('STONE_MATERIAL_ID_COLLISION')
        project[key].extend(rows)
    for template in project['extensions']['alkkagiEditor']['visualTemplates']:
        if template['id'] in seed['bindings']:template['materialRef']={'kind':'Instance','id':seed['bindings'][template['id']]}
    project['nonExecutableExtensions']['altang.teamDefaultMaterials']=seed['teamDefaults']
    safe=lambda value:json.dumps(value,ensure_ascii=False,separators=(',',':')).replace('<','\\u003c').replace('\u2028','\\u2028').replace('\u2029','\\u2029')
    (output/'native-default-project.js').write_text('globalThis.NativeStoneMaterialRefs='+safe(seed['bindings'])+';\nglobalThis.NativeBuiltinGraphs='+safe(builtins)+';\nglobalThis.NativeDefaultProject='+safe(project)+';\n',encoding='utf-8')
    begin=text.index('<script id="engine-script">');end=text.index('</script>',begin)
    engine=text[begin:end];old="EditorPersistence.project($('editor-project').textContent)"
    if engine.count(old)!=1:raise ValueError('DEFAULT_PROJECT_BOOT_ANCHOR')
    engine=engine.replace(old,'NativeDefaultProject',1)
    engine=engine.replace('try{return new EditorMaterials.Database(NativeDefaultProject,','try{const project=NativeDefaultProject;delete globalThis.NativeDefaultProject;return new EditorMaterials.Database(project,',1)
    engine=engine.replace('const editorDB=bootEditorDatabase();','const editorDB=bootEditorDatabase();delete globalThis.NativeDefaultProject;',1)
    return text[:begin]+'<script src="native-default-project.js"></script>'+engine+text[end:]

def source_sizes(text):
    tag='<script id="editor-source" type="application/json">';start=text.index(tag)+len(tag)
    from patch_play_shell import compatible_source
    source=compatible_source(json.loads(text[start:text.index('</script>',start)]))
    safe=lambda v:json.dumps(v,ensure_ascii=False,separators=(',',':')).replace('<','\\u003c').replace('\u2028','\\u2028').replace('\u2029','\\u2029')
    src=safe(source);shell=source['prefix']+tag+src+'</script>\n<script id="editor-project" type="application/json"></script>\n'+source['suffix']
    units=lambda v:len(v.encode('utf-16-le'))//2
    return {'chars':units(shell),'bytes':len(shell.encode('utf-8')),'work':2*(units(src)+units(source['prefix'])+units(source['suffix']))}

def build(source,output):
    data=source.read_bytes()
    if hashlib.sha256(data).hexdigest()!=SOURCE_SHA:raise ValueError('PROTOTYPE_SOURCE_HASH')
    text=data.decode('utf-8');tag='<script id="engine-script">';start=text.index(tag)+len(tag);end=text.index('</script>',start)
    engine=text[start:end]
    old="projectEngine.registerRuntime('alkkagi',input=>input?.sceneObjects?AlkkagiProject.create(input,AlkkagiCore.Game,SceneProject.world(input)):new AlkkagiCore.Game(input));"
    if engine.count(old)!=1:raise ValueError('RUNTIME_ANCHOR')
    engine=engine.replace(old,"projectEngine.registerRuntime('alkkagi',input=>nativeBaselineGame(input));")
    load="function loadProjectCandidate(candidate){try{const ticket=beginProjectLoad();"
    if engine.count(load)!=1:raise ValueError('PROJECT_LOAD_ANCHOR')
    engine=engine.replace(load,"function loadProjectCandidate(candidate,{preserveBackground=true}={}){try{const ticket=beginProjectLoad();if(!preserveBackground)ticket.keepBackground=false;",1)
    engine=engine.replace('function canAim(){','function canAim(){if(game?.nativeBaseline&&!game.nativeConnected)return false;',1)
    engine=engine.replace('new Render3D.View(canvas3D,legacyResources())','new NativeBaselineView(canvas3D,legacyResources())')
    activate="cancelAim();game=savedNormal;savedNormal=null;resetUI();"
    if engine.count(activate)!=1:raise ValueError('EXPERIMENT_RETURN_ANCHOR')
    engine=engine.replace(activate,"cancelAim();if(savedNormal.nativeBaseline)savedNormal.applyNativeFrame(NativeHost.call({op:'activate-game',generation:savedNormal.nativeGeneration}),{force:true});game=savedNormal;savedNormal=null;resetUI();",1)
    fire_sound=(Path(__file__).resolve().parents[2] / 'vfx' / 'FireIgnition.js').read_text(encoding='utf-8')
    sound_anchor="if(!audioContext||audioContext.state!=='running'||!Number.isFinite(volume)||volume<=0)return;"
    if engine.count(sound_anchor)!=1:raise ValueError('FIRE_AUDIO_ANCHOR')
    engine=engine.replace(sound_anchor,sound_anchor+"if(kind==='fire-ignition'){playFireIgnition(audioContext,soundOutput(),volume);return;}",1)
    sound_declaration='function soundTone(kind,damage=0){'
    if engine.count(sound_declaration)!=1:raise ValueError('FIRE_AUDIO_DECLARATION')
    engine=engine.replace(sound_declaration,fire_sound+'\n'+sound_declaration,1)
    tick_start=engine.index('function tickAlkkagi(time,delta){');tick_end=engine.index('\n}',tick_start)+2
    engine=engine[:tick_start]+"function tickAlkkagi(time,delta){if(game?.nativeBaseline&&activeTab===3&&!document.hidden&&!showSetup&&activeEditor==='none'&&!window.SceneWorkspace?.enabled&&game.pullNative(true)){boardDirty=true;updateSounds();NativeUI.refresh(game);}NativeBattleAudio.sync(game);NativeInput.centerTurn();return false;}"+engine[tick_end:]
    fps_start=engine.index('function updateFPS(time,rendered=false){');fps_end=engine.index('\n}',fps_start)+2
    engine=engine[:fps_start]+"function updateFPS(time,rendered=false){NativeFrameStats.sample(time,rendered);}"+engine[fps_end:]
    engine=engine.replace('projectEngine.start(animationFrame);','projectEngine.start(time=>NativeFramePacer.frame(time,animationFrame));',1)
    engine=engine.replace('prepareMaterialUsage(editorDB.snapshot,editorRuntime.entries,[],true,true,scene)', 'prepareMaterialUsage(editorDB.snapshot,editorRuntime.entries,[],true,true,scene,{nativeBattle:!scene&&!!game?.nativeBaseline})')
    toggle="setRendererMode(rendererWanted==='3d'?'2d':'3d').then"
    if engine.count(toggle)!=1:raise ValueError('VIEW_TRANSITION_ANCHOR')
    engine=engine.replace(toggle,"setRendererMode((NativeViewTransition.pending?.mode||rendererWanted)==='3d'?'2d':'3d').then",1)
    speed='<div>속력<strong>'
    if engine.count(speed)!=1:raise ValueError('ACTOR_SPEED_ANCHOR')
    engine=engine.replace(speed,'<div>속력<strong id="native-actor-speed">',1)
    engine=engine.replace('gaugeValues(game.s.clock-game.s.gaugeStarted)','(game.nativeGauge||gaugeValues(game.s.clock-game.s.gaugeStarted))')
    gauge='timing=s?.timing||(preparing?gaugeValues(s.clock-s.gaugeStarted):gaugeValues(0))'
    if engine.count(gauge)!=1:raise ValueError('NATIVE_GAUGE_DISPLAY_ANCHOR')
    engine=engine.replace(gauge,'timing=s?.timing||(game?.nativeBaseline?NativeInput.gauge(game):null)||(preparing?gaugeValues(s.clock-s.gaugeStarted):gaugeValues(0))',1)
    engine=engine.replace('function renderGauge(){','function renderGauge(){if(game?.nativeBaseline&&!game.s.timing)game.nativeDisplayedGauge=NativeInput.gaugeReceipt(game);',1)
    engine=engine.replace('powerError=perfect?0:basePowerError','powerError=perfect||(g.nativeBaseline&&g.humanControlled(u))?0:basePowerError',1)
    engine=engine.replace("'현재 기준 세기 '","'현재 발사 세기 '",1)
    engine=engine.replace(":'가능 세기 '+(range.lowPower*100).toFixed(0)",":game.nativeBaseline&&game.humanControlled(actor)?'발사 세기 '+(nominal*100).toFixed(0)+'%':'가능 세기 '+(range.lowPower*100).toFixed(0)",1)
    engine=engine.replace('다음 자기 행동 종료까지','부식을 건 유리 돌의 다음 차례 시작까지')
    engine=engine.replace('지역 내에서 0.5초마다 피해 2','전기줄 접촉 시 돌의 행동 턴당 한 번 피해 2')
    shock_detail="u.shock.transmitted?'피해 1 / 0.5초 · 다음 전체 행동 종료까지':'피해 1 / 0.5초 · 현재 움직임·행동 종료까지'"
    engine=engine.replace(shock_detail,"'공격 정산마다 피해 1 · 처음 감전을 건 돌의 다음 차례까지'")
    resume="if(battleResume)return false;const reason=battleResumeReason();if(reason){renderNotice('재개 보류 · '+reason,true);return false;}"
    if engine.count(resume)!=1:raise ValueError('BATTLE_RESUME_ANCHOR')
    engine=engine.replace(resume,resume+"if(game?.nativeBaseline){const result=game.s.phase==='order'?game.confirmPriorities():game.resume();syncInputs();renderGame();return result;}",1)
    engine=engine.replace("function setAimAngle(angle){if(!canAim()||!Number.isFinite(angle)||angle<0||angle>=360)return false;game.s.angle=angle;game.s.phase='aim';return true;}","function setAimAngle(angle){if(!canAim()||!Number.isFinite(angle)||angle<0||angle>=360)return false;if(game?.nativeBaseline)return game.queueNative('Aim',{angle});game.s.angle=angle;game.s.phase='aim';return true;}")
    engine=engine.replace("function cancelAim(){if(game?.s.phase==='aim')game.s.phase='prepare';}","function cancelAim(){if(game?.s.phase==='aim'){if(game.nativeBaseline)game.queueNative('CancelAim');else game.s.phase='prepare';}}")
    engine=engine.replace("if(!game)return;const s=game.s;drawMagneticFields();", "if(!game)return;if(game.nativeScene?.field||game.nativeScene?.roles?.length)NativeSceneStart.overlay(game);const s=game.s;drawMagneticFields();",1)
    engine=engine.replace("ctx.fillStyle=gradient;ctx.beginPath();ctx.arc(0,0,u.r,0,Math.PI*2);ctx.fill();ctx.shadowBlur=0;", "ctx.fillStyle=gradient;ctx.beginPath();ctx.arc(0,0,u.r,0,Math.PI*2);if(!game.nativeBaseline||!NativeSceneStart.linked(game,u))ctx.fill();ctx.shadowBlur=0;",1)
    pick="[...game.s.units].reverse().find(u=>Math.hypot(p.x-u.x,p.y-u.y)<=u.r)"
    if engine.count(pick)!=1:raise ValueError('BATTLE_PICK_ANCHOR')
    engine=engine.replace(pick,"(game.nativeBaseline?NativeBattleVisual.pick2D(game,p):"+pick+")",1)
    view='''
class NativeBaselineView extends Render3D.View {
 resize(width,height,dpr=1){
  if(this.previewActive||SceneWorkspace.enabled)return super.resize(width,height,dpr);
  if(!this.ready||this.lost||width<=0||height<=0)return false;
  this.nativeResize=[width,height,dpr];this.lastDPR=dpr;const size=this.targetDimensions(width,height,dpr);
  if(this.canvas.width!==size.w)this.canvas.width=size.w;if(this.canvas.height!==size.h)this.canvas.height=size.h;return true;
 }
 webDraw(game,visual){
  if(game?.nativeBaseline){game.nativePresentedGauge=null;renderGauge();}
  this.nativeCameraSize=null;
  if(this.nativeResize){super.resize(...this.nativeResize);if(this.target){if(this.canvas.width!==this.target.w)this.canvas.width=this.target.w;if(this.canvas.height!==this.target.h)this.canvas.height=this.target.h;}}
  const scope=[editorDB.generation,editorDB.revision,editorRuntime.revision,game.s.units.map(u=>u.mat+':'+!!u.boss).join('|')].join('|');
  if(this.nativeWebMaterials!==scope){const ticket=prepareMaterialUsage();if(ticket){this.commitMaterials(ticket);this.pruneMaterials();}this.nativeWebMaterials=scope;}
  return super.draw(game,visual);
 }
 prepareVisuals(game){super.prepareVisuals(game);NativeBattleVisual.webLinked(this,this.nativeRenderGame);}
 drawBridge(plan,time){NativeBattleVisual.skybox(this,this.nativeRenderGame);return super.drawBridge(plan,time);}
 drawFieldTopSelection(){return this.visualField?.nativeLinked?NativeBattleVisual.fieldSelection(this):super.drawFieldTopSelection();}
 pickStone(x,y){return NativeBattleVisual.pick(this,x,y);}
 draw(game,visual){
  this.nativeReduced=!!visual.reduced;
  this.nativeRenderGame=game?.nativeBaseline&&(!visual.viewId||visual.viewId==='A')?game:null;
  if(!game?.nativeBaseline){this.nativeVisualState=null;NativePreview.timing(this,'Source WebGL');return this.webDraw(game,visual);}
  if(!this.nativeRenderGame||visual.materials?.forceVisualLOD){this.nativeKey='';this.nativeVisualState=null;NativePreview.timing(this,'Source WebGL');return this.webDraw(game,visual);}
  const data=NativeBattleVisual.prepare(game,visual);
  if(data.error||!NativeBattleVisual.lightingSupported(game)||visual.debugMode&&visual.debugMode!=='lit'||visual.materials?.customEffects||visual.bridge||visual.fieldSelection){this.nativeKey='';this.nativeVisualState=null;NativePreview.timing(this,'Source WebGL');return this.webDraw(game,visual);}
  NativePreview.timing(this,'Native OpenGL');
  if(!this.rect||this.rect.height<=0){const rect=this.canvas.getBoundingClientRect();this.layout(rect.width>0&&rect.height>0?rect:{left:0,top:0,width:this.canvas.width,height:this.canvas.height},[]);}
  const scale=Math.min(1,4096/this.canvas.width,4096/this.canvas.height,Math.sqrt(8294400/(this.canvas.width*this.canvas.height))),width=Math.max(64,Math.floor(this.canvas.width*scale)),height=Math.max(64,Math.floor(this.canvas.height*scale));
  this.nativeCameraSize=[width,height];this.prepareCamera(game,visual);
  const scope=[game.nativeGeneration,width,height,this.contextGeneration,data.key,JSON.stringify(appliedGraphics),visual.background,!!visual.reduced,game.s.phase,game.s.paused,game.s.stage,game.s.round,game.s.cursor,game.s.actorId,game.s.units.map(u=>u.id+':'+u.hp).join(';'),NativeInput.charging(game)].join('|');
  const key=scope+'|'+game.nativeRevision+'|'+JSON.stringify(this.nativeCamera)+'|'+NativeInput.sequence,now=NativeFramePacer.now();
  // Continuous camera and aim updates coalesce; new content, targets and resources remain immediate.
  let rendered=this.nativeKey!==key&&NativeFramePacer.take(this,now,!this.nativeKey||!this.nativeFrame||this.nativeScope!==scope||this.nativeTransitionPacket?.progress===1);
  if(rendered){
   const actor=game.actor(),presentation={angle:game.s.angle,power:NativeInput.aimPower(game),aim:actor?NativeInput.aimRange(game,actor):null,abilityRadius:actor?game.abilityRadius(actor):0};
   try{const transition=this.nativeTransitionPacket,immediate=transition&&(transition.progress===0||transition.progress===1);const next=nativeFrame(width,height,'3d',false,{...visual,camera:this.nativeCamera,transition,presentation,snapshotRevision:game.nativeRevision,pixelDestination:this.nativeFrame?.pixels,pixelScope:scope,pixelKey:key,asyncPixels:this.nativeScope===scope&&!immediate&&!NativeInput.layoutPending});if(next)this.nativeFrame=next;else rendered=false;}
   catch(error){if(error.message!=='NATIVE_DISPLAY_STALE')throw error;game.pullNative();this.nativeKey='';boardDirty=true;return false;}
   if(rendered){this.nativeKey=this.nativeFrame.pixelKey||key;this.nativeScope=scope;}
   const display=this.nativeFrame.display;
   this.nativeFrame.displayGame=Object.assign(Object.create(game),{nativeGeneration:this.nativeFrame.generation,nativeRevision:this.nativeFrame.revision,s:{...game.s,...display,units:display.units.map(u=>({...u,nativeMaxHP:u.maxHP}))}});
  }
  if(!this.nativeFrame)return false;
  this.selectRenderView('A');
  const stateStart=performance.now(),frame=this.nativeFrame,gl=this.gl,{read,draw,active,texture,pbo,scissor,unpack}=NativePreview.capture(this);
  gl.activeTexture(gl.TEXTURE0);
  try{
   if(this.nativeContext!==this.contextGeneration){this.nativeTexture=this.nativeBuffer=null;this.nativeSize='';this.nativeUploadedFrame=null;this.nativeOutputSlots=[];this.nativeContext=this.contextGeneration;}
   this.nativeOutputSlots??=[];
   this.nativeOutputSlots=this.nativeOutputSlots.filter(slot=>{if(!slot.size||slot.size===width+'x'+height||slot.texture===texture)return true;if(slot.fence)gl.deleteSync(slot.fence);gl.deleteTexture(slot.texture);if(this.nativeAttachedTexture===slot.texture)this.nativeAttachedTexture=null;return false;});
   let output=this.nativeOutputSlots.find(slot=>slot.frame===frame);
   if(!output){
    output=this.nativeOutputSlots.find(slot=>!slot.fence||[gl.ALREADY_SIGNALED,gl.CONDITION_SATISFIED].includes(gl.clientWaitSync(slot.fence,0,0)));
    if(!output&&this.nativeOutputSlots.length<3){output={texture:gl.createTexture(),size:'',frame:null};this.nativeOutputSlots.push(output);}
    if(!output){boardDirty=true;return false;}
    if(output.fence){gl.deleteSync(output.fence);output.fence=null;}
   }
   this.nativeTexture=output.texture;this.nativeBuffer??=gl.createFramebuffer();
   gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER,null);gl.bindTexture(gl.TEXTURE_2D,this.nativeTexture);gl.pixelStorei(gl.UNPACK_ALIGNMENT,4);
   for(const key of [gl.UNPACK_ROW_LENGTH,gl.UNPACK_SKIP_PIXELS,gl.UNPACK_SKIP_ROWS,gl.UNPACK_FLIP_Y_WEBGL,gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL])gl.pixelStorei(key,0);gl.pixelStorei(gl.UNPACK_COLORSPACE_CONVERSION_WEBGL,gl.NONE);
   gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR);
   const uploadStart=performance.now(),changed=output.size!==width+'x'+height,uploadedFrame=output.frame!==frame;
   if(uploadedFrame){if(!changed)gl.texSubImage2D(gl.TEXTURE_2D,0,0,0,width,height,gl.RGBA,gl.UNSIGNED_BYTE,frame.pixels);else gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,width,height,0,gl.RGBA,gl.UNSIGNED_BYTE,frame.pixels);output.bytes=width*height*4;}
   const uploaded=performance.now();
   gl.bindFramebuffer(gl.READ_FRAMEBUFFER,this.nativeBuffer);if(changed||this.nativeAttachedTexture!==this.nativeTexture){this.nativeAttachedTexture=this.nativeTexture;gl.framebufferTexture2D(gl.READ_FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,this.nativeTexture,0);if(gl.checkFramebufferStatus(gl.READ_FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE)throw Error('Native presentation target');}
   gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,null);gl.disable(gl.SCISSOR_TEST);NativePreview.initializeOutput(gl);
   gl.blitFramebuffer(0,frame.bottomUp?0:height,width,frame.bottomUp?height:0,0,0,this.canvas.width,this.canvas.height,gl.COLOR_BUFFER_BIT,gl.LINEAR);
   NativePreview.checkError(this,changed,'Native presentation failed');NativeInput.presentGauge(game,frame.gaugeReceipt);output.size=width+'x'+height;output.frame=frame;this.nativeSize=output.size;this.nativeUploadedFrame=frame;
   this.nativeTimings={...frame.timings,rendered,deferred:this.nativeKey!==key,frameAgeMs:performance.now()-frame.receivedAt,transferredBytes:rendered?frame.timings.bytes:0,uploadedBytes:uploadedFrame?frame.timings.bytes:0,stateMs:uploadStart-stateStart,uploadMs:uploaded-uploadStart,presentMs:performance.now()-uploaded};
   this.gpuMs=frame.timings?.gpuMs??null;this.gpuStatus=this.gpuMs===null?'Native GPU 측정 대기':'Native OpenGL';
   this.view=new Float32Array(frame.view);this.projection=new Float32Array(frame.projection);this.vp=new Float32Array(frame.vp);this.invVP=new Float32Array(frame.invVP);this.eye=frame.eye;this.right=frame.right;this.up=frame.up;this.frustum=this.clipPlanes();
   this.debugMode=visual?.debugMode||null;this.wireColor=[.9,.95,.9];
   const display=frame.displayGame;
   if(!NativeBattleVisual.install(this,game,frame,data,display)){game.pullNative();renderGame();return false;}
   this.frameStats={vertices:frame.vertices||0,polygons:frame.polygons||0,drawCalls:frame.drawCalls||0};
   const hudStart=performance.now(),geometry=this.buildGeometry(display,{...visual,effectAge:e=>frame.display.effectAges[String(e.nativeSequence)]||0},true),hudBuilt=performance.now();
   // Labels blend over an already encoded Native image; HP and aim blend in Native linear space.
   for(let i=0;i<geometry.labels.length;i+=9)for(let j=3;j<6;j++){const c=geometry.labels[i+j];geometry.labels[i+j]=c<=.0031308?12.92*c:1.055*c**(1/2.4)-.055;}
   gl.bindFramebuffer(gl.FRAMEBUFFER,null);gl.viewport(0,0,this.canvas.width,this.canvas.height);this.batch(geometry.labels,{atlas:true,depth:false});
   if(output.fence)gl.deleteSync(output.fence);output.fence=gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE,0);gl.flush();
   this.costMs=this.nativeTimings.rpcMs+this.nativeTimings.copyMs+this.nativeTimings.uploadMs+this.nativeTimings.presentMs;
   this.nativeTimings.hudBuildMs=hudBuilt-hudStart;this.nativeTimings.hudSubmitMs=performance.now()-hudBuilt;
   NativeFrameStats.record('Native 3D',rendered,true,this.nativeTimings.frameAgeMs);this.nativeFrameCount=(this.nativeFrameCount||0)+Number(rendered);this.nativeHudVertices=geometry.status.length+geometry.aim.length+geometry.labels.length;return true;
  }finally{
   gl.bindFramebuffer(gl.READ_FRAMEBUFFER,read);gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,draw);gl.bindTexture(gl.TEXTURE_2D,texture);gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER,pbo);for(const [key,value]of unpack)gl.pixelStorei(key,value);gl.activeTexture(active);if(scissor)gl.enable(gl.SCISSOR_TEST);
  }
 }
 dispose(){for(const slot of this.nativeOutputSlots||[]){if(slot.fence)this.gl.deleteSync(slot.fence);this.gl.deleteTexture(slot.texture);}this.nativeOutputSlots=[];if(this.nativeBuffer)this.gl.deleteFramebuffer(this.nativeBuffer);this.nativeTexture=this.nativeBuffer=this.nativeFrame=this.nativeUploadedFrame=null;this.nativeSize='';super.dispose();}
}
'''
    registration=engine.index("projectEngine.registerRuntime('alkkagi'")
    engine=engine[:registration]+view+engine[registration:]
    text=text[:start]+engine+text[end:]
    renderer_start=text.index('<script id="scene-renderer-script">')+len('<script id="scene-renderer-script">');renderer_end=text.index('</script>',renderer_start)
    renderer=text[renderer_start:renderer_end]
    bounds="const levels=this.sceneMaterials.visualPlan.meshes.get('field'),bounds=['High','Medium','Low'].map(t=>levels[t].bounds)"
    if renderer.count(bounds)!=1:raise ValueError('BRIDGE_FIELD_BOUNDS_ANCHOR')
    renderer=renderer.replace(bounds,"const bounds=this.visualField.nativeLinked?[this.visualField.mainBounds]:['High','Medium','Low'].map(t=>this.sceneMaterials.visualPlan.meshes.get('field')[t].bounds)",1)
    text=text[:renderer_start]+renderer+text[renderer_end:]
    scene_start=text.index('<script id="scene-editor-script">')+len('<script id="scene-editor-script">');scene_end=text.index('</script>',scene_start);scene=text[scene_start:scene_end]
    scene_return='return Object.assign(state,{applyAgentTicket,'
    if scene.count(scene_return)!=1:raise ValueError('SCENE_RECOVERY_ANCHOR')
    scene=scene.replace(scene_return,"return Object.assign(state,{redrawLayout(){lastSceneDraw=null;bridgePreviewDraw=null;sceneLayoutDirty=true;return frame(0);},recoveryVisualRole(value){if(value!==undefined)visualDraft={role:value};return visualDraft?.role||'defaultStone';},applyAgentTicket,",1)
    cache="lastSceneDraw.context===renderer3D.contextGeneration&&!canvas3D.hidden"
    if scene.count(cache)!=1:raise ValueError('SCENE_OUTPUT_SEQUENCE_ANCHOR')
    scene=scene.replace(cache,"lastSceneDraw.context===renderer3D.contextGeneration&&lastSceneDraw.sequence===renderer3D.renderSequence&&lastSceneDraw.view===renderer3D.renderView&&!canvas3D.hidden",1)
    cache="lastSceneDraw={project,inputs,key,target,settings:renderer3D.settings,context:renderer3D.contextGeneration}"
    if scene.count(cache)!=1:raise ValueError('SCENE_OUTPUT_COMMIT_ANCHOR')
    scene=scene.replace(cache,"lastSceneDraw={project,inputs,key,target,settings:renderer3D.settings,context:renderer3D.contextGeneration,sequence:renderer3D.renderSequence,view:renderer3D.renderView}",1)
    text=text[:scene_start]+scene+text[scene_end:]
    text=text.replace(tag,'<script src="native-surface.js"></script><script src="native-scene-game.js"></script><script src="native-scene-start.js"></script><script src="native-pixels.js"></script><script src="native-capabilities.js"></script><script src="native-transfer.js"></script><script src="native-host.js"></script><script src="native-battle-visual.js"></script><script src="native-ui.js"></script>\n'+tag,1)
    from patch_scene_bindings import patch
    text=patch(text)
    from patch_runtime import patch as patch_runtime
    text=patch_runtime(text,source_sizes(data.decode("utf-8")))
    from patch_native_render import patch as patch_native_render
    text=patch_native_render(text)
    text=text.replace('</head>','<script>document.documentElement.classList.add("native-starting");</script><link rel="stylesheet" href="native-play.css">\n</head>',1)
    text=text.replace('</body>','<script src="native-play.js"></script><script src="native-tutorial.js"></script><script src="native-input.js"></script><script src="native-preview.js"></script><script src="native-assets.js"></script><script src="native-scene.js"></script><script src="native-render-cache.js"></script><script src="native-project.js"></script><script src="native-recovery.js"></script><script src="native-audio.js"></script><script src="native-board.js"></script><script src="native-atlas.js"></script><script src="native-export-source.js"></script><script src="native-view-transition.js"></script><script src="native-start-menu.js"></script><script src="native-reward.js"></script><script src="native-play-polish.js"></script><script src="native-startup.js"></script>\n</body>',1)
    output.parent.mkdir(parents=True,exist_ok=True)
    from patch_play_shell import patch as patch_play_shell
    text=patch_play_shell(text,output.parent)
    # HWND borderless fullscreen has no browser Escape exit. Keep the exported source JSON untouched.
    import re
    def fullscreen_script(match):
        if 'src=' in match[1] or 'application/json' in match[1]:return match[0]
        return match[1]+match[2].replace('document.fullscreenElement',"document.querySelector('.window-fullscreen')")+match[3]
    text=re.sub(r'(<script\b[^>]*>)(.*?)(</script>)',fullscreen_script,text,flags=re.S)
    text=re.sub(r'(<style[^>]*>)(.*?)(</style>)',lambda m:m[1]+m[2].replace(':fullscreen','.window-fullscreen')+m[3],text,flags=re.S)
    text=stone_materials(text,output.parent)
    encoded=text.encode('utf-8');output.write_bytes(encoded)
    startup=(Path(__file__).resolve().parents[1]/'resources/ui/native-startup.js').read_text(encoding='utf-8')
    split=startup.index('globalThis.runNativeProof=')
    (output.parent/'native-startup.js').write_text(startup[:split].rstrip()+'\n',encoding='utf-8')
    (output.parent/'native-proof.js').write_text(startup[split:],encoding='utf-8')
    (output.parent/'native-ui-manifest.json').write_text(json.dumps({'sourceSHA256':SOURCE_SHA,'nativeUISHA256':hashlib.sha256(encoded).hexdigest(),'defaultProjectSHA256':hashlib.sha256((output.parent/'native-default-project.js').read_bytes()).hexdigest(),'scope':'Play/settings/HUD/Scene/material/node UI','backend':'WebView2 UI; native battle rules and OpenGL view','runtimeRequiresPrototypeSource':False},indent=2)+'\n',encoding='utf-8')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--source',type=Path,required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args();build(a.source,a.output)
