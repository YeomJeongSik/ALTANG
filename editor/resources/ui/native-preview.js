'use strict';
const NativePreview={
  owner:0,unsupported:new WeakSet(),encoded:new WeakMap(),validated:new WeakSet(),states:new WeakMap(),
  capture(view){
    const gl=view.gl;let record=this.states.get(gl);
    if(!record){
      record={};this.states.set(gl,record);
      const track=(name,update)=>{const call=gl[name];gl[name]=function(...args){const result=call.apply(this,args);if(record.state)update(record.state,...args);return result;};};
      track('bindFramebuffer',(s,target,value)=>{if(target!==gl.DRAW_FRAMEBUFFER)s.read=value;if(target!==gl.READ_FRAMEBUFFER)s.draw=value;});
      track('activeTexture',(s,value)=>{s.active=value;});
      track('bindTexture',(s,target,value)=>{if(target===gl.TEXTURE_2D&&s.active===gl.TEXTURE0)s.texture=value;});
      track('bindBuffer',(s,target,value)=>{if(target===gl.PIXEL_UNPACK_BUFFER)s.pbo=value;});
      track('pixelStorei',(s,key,value)=>{if(s.unpack.has(key))s.unpack.set(key,value);});
      track('enable',(s,key)=>{if(key===gl.SCISSOR_TEST)s.scissor=true;});
      track('disable',(s,key)=>{if(key===gl.SCISSOR_TEST)s.scissor=false;});
      track('clearColor',(s,...value)=>{s.color=value;});
      track('colorMask',(s,...value)=>{s.mask=value;});
      track('deleteTexture',(s,value)=>{if(s.texture===value)s.texture=null;});
      track('deleteFramebuffer',(s,value)=>{if(s.read===value)s.read=null;if(s.draw===value)s.draw=null;});
      track('deleteBuffer',(s,value)=>{if(s.pbo===value)s.pbo=null;});
    }
    if(record.generation!==view.contextGeneration||!record.state){
      record.state=null;
      const active=gl.getParameter(gl.ACTIVE_TEXTURE);gl.activeTexture(gl.TEXTURE0);
      const texture=gl.getParameter(gl.TEXTURE_BINDING_2D);gl.activeTexture(active);
      record.state={active,texture,read:gl.getParameter(gl.READ_FRAMEBUFFER_BINDING),draw:gl.getParameter(gl.DRAW_FRAMEBUFFER_BINDING),pbo:gl.getParameter(gl.PIXEL_UNPACK_BUFFER_BINDING),scissor:gl.isEnabled(gl.SCISSOR_TEST),color:Array.from(gl.getParameter(gl.COLOR_CLEAR_VALUE)),mask:Array.from(gl.getParameter(gl.COLOR_WRITEMASK)),
        unpack:new Map([gl.UNPACK_ALIGNMENT,gl.UNPACK_ROW_LENGTH,gl.UNPACK_SKIP_PIXELS,gl.UNPACK_SKIP_ROWS,gl.UNPACK_FLIP_Y_WEBGL,gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL,gl.UNPACK_COLORSPACE_CONVERSION_WEBGL].map(key=>[key,gl.getParameter(key)]))};
      record.generation=view.contextGeneration;
    }
    // Track writes from Web and Native draws; reset the snapshot after context recovery.
    return {...record.state,unpack:[...record.state.unpack]};
  },
  checkError(view,changed,message){
    const now=performance.now();if(!changed&&now-(view.nativeOutputCheckAt??-Infinity)<1000)return;
    view.nativeOutputCheckAt=now;if(view.gl.getError()!==view.gl.NO_ERROR)throw Error(message);
  },
  initializeOutput(gl){
    // WebView's discarded default buffer must be initialized before a frame-boundary blit.
    const state=this.states.get(gl)?.state,color=state?.color||gl.getParameter(gl.COLOR_CLEAR_VALUE),mask=state?.mask||gl.getParameter(gl.COLOR_WRITEMASK);
    gl.colorMask(true,true,true,true);gl.clearColor(0,0,0,1);gl.clear(gl.COLOR_BUFFER_BIT);
    gl.clearColor(...color);gl.colorMask(...mask);
  },
  supported:material=>NativeSurface.supported(material)&&!NativePreview.unsupported.has(material),
  prepare(material){
    if(!this.supported(material))return false;
    try{const encoded=this.encode(material);if(this.validated.has(encoded))return true;this.request(material,{},true);this.validated.add(encoded);return true;}
    catch{this.unsupported.add(material);return false;}
  },
  timing(view,backend){
    if(view.nativeTimingBackend!==backend){view.resetGpuTiming();view.nativeTimings=null;view.nativeTimingBackend=backend;}
    if(backend==='Native OpenGL')view.gpuStatus='Native GPU 미측정';
  },
  encode(material){
    const key=JSON.stringify([material.values,material.switches]),cached=this.encoded.get(material),assets=material.assets||editorDB.snapshot.assets;
    if(cached?.key===key&&cached.assets===assets&&cached.bundle===material.bundle&&cached.registry===material.registry)return cached.value;
    const value=NativeSceneStart.material(material,assets);this.encoded.set(material,{key,assets,bundle:material.bundle,registry:material.registry,value});return value;
  },
  request(material,options={},validate=false,destination=null){
    const started=performance.now();
    const encoded=this.encode(material),reply=NativeHost.call({op:validate?'validate-material':'preview-material',...encoded.row,images:encoded.images,...options});
    const received=performance.now();
    if(!validate){const bytes=reply.width*reply.height*4;reply.pixels=NativePixels.read(reply,destination?.length===bytes?destination:null);reply.timings={rpcMs:received-started,copyMs:performance.now()-received,bytes};}
    return reply;
  },
  blit(view,frame){
    const gl=view.gl,{read,draw,active,texture,pbo,scissor,unpack}=this.capture(view);gl.activeTexture(gl.TEXTURE0);
    try{
      if(view.nativePreviewContext!==view.contextGeneration){view.nativePreviewTexture=view.nativePreviewBuffer=null;view.nativePreviewSize='';view.nativePreviewContext=view.contextGeneration;}
      view.nativePreviewTexture??=gl.createTexture();view.nativePreviewBuffer??=gl.createFramebuffer();gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER,null);gl.bindTexture(gl.TEXTURE_2D,view.nativePreviewTexture);gl.pixelStorei(gl.UNPACK_ALIGNMENT,4);
      for(const k of [gl.UNPACK_ROW_LENGTH,gl.UNPACK_SKIP_PIXELS,gl.UNPACK_SKIP_ROWS,gl.UNPACK_FLIP_Y_WEBGL,gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL])gl.pixelStorei(k,0);gl.pixelStorei(gl.UNPACK_COLORSPACE_CONVERSION_WEBGL,gl.NONE);
      gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR);
      const uploadStart=performance.now(),size=frame.width+'x'+frame.height,changed=view.nativePreviewSize!==size;if(!changed)gl.texSubImage2D(gl.TEXTURE_2D,0,0,0,frame.width,frame.height,gl.RGBA,gl.UNSIGNED_BYTE,frame.pixels);
      else gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,frame.width,frame.height,0,gl.RGBA,gl.UNSIGNED_BYTE,frame.pixels);
      const uploaded=performance.now();
      gl.bindFramebuffer(gl.READ_FRAMEBUFFER,view.nativePreviewBuffer);if(changed){gl.framebufferTexture2D(gl.READ_FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,view.nativePreviewTexture,0);if(gl.checkFramebufferStatus(gl.READ_FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE)throw Error('Native Preview target');}
      gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,view.outputFramebuffer||null);gl.disable(gl.SCISSOR_TEST);if(!view.outputFramebuffer)this.initializeOutput(gl);gl.blitFramebuffer(0,frame.height,frame.width,0,0,0,view.outputFramebuffer?view.target.w:view.canvas.width,view.outputFramebuffer?view.target.h:view.canvas.height,gl.COLOR_BUFFER_BIT,gl.LINEAR);this.checkError(view,changed,'Native Preview blit');view.nativePreviewSize=size;
      view.nativePreviewTimings={...frame.timings,uploadMs:uploaded-uploadStart,presentMs:performance.now()-uploaded};
    }finally{gl.bindFramebuffer(gl.READ_FRAMEBUFFER,read);gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,draw);gl.bindTexture(gl.TEXTURE_2D,texture);gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER,pbo);for(const[k,v]of unpack)gl.pixelStorei(k,v);gl.activeTexture(active);if(scissor)gl.enable(gl.SCISSOR_TEST);}
  },
  release(view){if(view.nativePreviewTexture)view.gl.deleteTexture(view.nativePreviewTexture);if(view.nativePreviewBuffer)view.gl.deleteFramebuffer(view.nativePreviewBuffer);view.nativePreviewTexture=view.nativePreviewBuffer=view.nativePreviewFrame=null;view.nativePreviewSize='';}
};

const originalNativeEditorSelection=syncEditorSelection,originalNativePreviewDescription=previewDescription;
syncEditorSelection=function(){
  const result=originalNativeEditorSelection.apply(this,arguments);
  if(activeEditor!=='instance'||globalThis.SceneEditorWorkspace?.active)return result;
  if(SceneWorkspace.editorReturn){materialEditor.nativeTargetKey=null;return result;}
  if(materialEditor.pending||materialEditor.gesture||imageEditor.busy)return result;
  try{
    const target=materialTarget(),material=targetMaterial(),entry=target.kind==='runtime'?editorRuntime.entry(target.ref):null;
    const ref=entry?.local?{kind:'Runtime',id:entry.id}:material.ref;
    const key=JSON.stringify([editorDB.generation,editorSelection.scope,editorSelection.asset,editorSelection.ref,ref]);
    if(materialEditor.nativeTargetKey!==key){materialEditor.nativeTargetKey=key;materialEditor.ref=ref;materialEditor.signature='';editorPreview.dirty=true;}
  }catch{}
  return result;
};
previewDescription=function(){
  const description=originalNativePreviewDescription.apply(this,arguments);
  if(activeEditor!=='node'||!description.material)return description;
  let material;try{material=selectedMaterial();}catch{}
  if(material?.masterId!==editorMasterId)try{material=targetMaterial();}catch{}
  return material?.masterId===editorMasterId?{...description,material}:description;
};
const originalNativeWorkspaceDescription=SceneEditorWorkspace.describe,originalNativeWorkspaceSelection=SceneEditorWorkspace.selection,originalNativeWorkspaceMaterial=SceneEditorWorkspace.selectMaterial;
SceneEditorWorkspace.describe=function(){
  const description=originalNativeWorkspaceDescription.apply(this,arguments);
  if(this.kind!=='node'||!description.material)return description;
  let material;try{material=selectedMaterial();}catch{}
  if(material?.masterId!==editorMasterId||material.ref.kind!=='Instance')return description;
  const instance=editorDB.snapshot.materialInstances.find(m=>m.id===material.ref.id);
  return {...description,material,name:description.name+' / '+(instance?.name||material.ref.id)};
};
SceneEditorWorkspace.selection=function(){const selection=originalNativeWorkspaceSelection.apply(this,arguments);return this.kind==='node'?{...selection,previewRef:materialEditor.ref}:selection;};
SceneEditorWorkspace.selectMaterial=function(selection){
  const result=originalNativeWorkspaceMaterial.apply(this,arguments);
  if(result&&this.kind==='node'){const row=FinderProject.index(editorDB.snapshot).material.find(r=>r.id===selection.id);if(row)materialEditor.ref=structuredClone(row.ref);}
  return result;
};
const originalNativeDebugTiming=renderDebug;
renderDebug=function(){
  const before=debugPaintAt,result=originalNativeDebugTiming.apply(this,arguments),t=renderer3D?.nativeTimings;
  if(debugPaintAt!==before&&debugEnabled&&renderer3D){
    const m=renderer3D.memory(),mib=n=>(n/1048576).toFixed(2);
    $('debug-render').textContent+=' · GPU 집계 '+mib(m.combinedGpu)+' MiB';
    $('debug-render').title='Web GPU '+mib(m.webGpu)+' MiB / Native GPU '+mib(m.nativeGpu)+' MiB / CPU 전송 버퍼 '+mib(m.cpuTransfer)+' MiB. Web·Native 예산은 개별 적용하며 합계는 별도 예산이 아닙니다. 프로그램·드라이버·기본 framebuffer 및 기타 CPU 메모리는 미측정입니다.';
  }
  if(debugPaintAt!==before&&debugEnabled&&t&&rendererMode==='3d'&&rendererWanted==='3d'&&activeEditor==='none'&&!SceneWorkspace.enabled&&renderer3D.nativeTimingBackend==='Native OpenGL'){
    const ms=value=>Number.isFinite(value)?value.toFixed(2)+' ms':'측정 대기';
    updateText('debug-timing','CPU 주 프레임 '+ms(frameCpuMs)+' · Native GPU '+ms(t.gpuMs));
    $('debug-timing').title+=' Native 마지막 렌더: CPU 제출 '+ms(t.renderMs)+' / readback '+ms(t.readbackMs)+' / RPC 전체 '+ms(t.rpcMs)+' / 픽셀 복사 '+ms(t.copyMs)+'. 현재 표시: '+(t.rendered?'새 렌더':t.deferred?'전송·프레임 예산 대기':'캐시 재사용')+' / 전송 '+t.transferredBytes+' B / 업로드 '+t.uploadedBytes+' B / 결과 나이 '+ms(t.frameAgeMs)+' / 상태 준비 '+ms(t.stateMs)+' / 업로드 제출 '+ms(t.uploadMs)+' / 화면 복사 제출 '+ms(t.presentMs)+' / HUD 생성 '+ms(t.hudBuildMs)+' / HUD 제출 '+ms(t.hudSubmitMs)+'. Native GPU 렌더 '+ms(t.gpuMs)+' (과거 프레임 '+t.gpuSampleFrame+'/'+t.renderFrame+'). RPC는 CPU 제출·readback을 포함하며 합산하지 않습니다. Web HUD·업로드·합성은 Native GPU 시간에 포함하지 않습니다.';
  }
  return result;
};
const previewPrototype=Render3D.View.prototype,originalNativePreviewDraw=previewPrototype.drawPreview,originalNativePreviewEnd=previewPrototype.endPreview,originalNativePreviewDispose=previewPrototype.dispose;
const originalNativePreviewResize=previewPrototype.resize,originalNativePreviewBegin=previewPrototype.beginPreview;
const originalNativeMemory=previewPrototype.memory;
previewPrototype.memory=function(){
  const base=originalNativeMemory.call(this),native=NativeHost.renderMemory||{},buffers=new Set();
  for(const pixels of [this.nativeFrame?.pixels,this.nativePreviewFrame?.pixels,this.nativeSceneFrame?.pixels,typeof NativeBoard!=='undefined'?NativeBoard.image?.data:null,typeof NativeSceneStart!=='undefined'?NativeSceneStart.frame?.pixels:null])if(pixels?.buffer)buffers.add(pixels.buffer);
  const gameTexture=this.nativeContext===this.contextGeneration?(this.nativeOutputSlots||[]).reduce((sum,slot)=>sum+(slot.bytes||0),0):0;
  const nativePreviewTexture=this.nativePreviewContext===this.contextGeneration&&this.nativePreviewTexture?(this.nativePreviewFrame?.pixels.byteLength||this.nativeSceneFrame?.pixels.byteLength||0):0;
  const webGpu=base.total+gameTexture+nativePreviewTexture,cpuTransfer=(NativePixels.buffer?.byteLength||0)+[...buffers].reduce((sum,b)=>sum+b.byteLength,0)+(this.finderPreviewGPU?.native?this.finderPreviewGPU.bytes||0:0);
  return {...base,gameUsed:base.gameUsed+gameTexture,editorUsed:base.editorUsed+nativePreviewTexture,total:webGpu,webGpu,nativeGpu:native.gpuBytes||0,nativeGame:native.gameBytes||0,nativeEditor:native.editorBytes||0,nativePreviewTexture,cpuTransfer,combinedGpu:webGpu+(native.gpuBytes||0)};
};
previewPrototype.beginPreview=function(){
  if(!this.previewActive)this.nativePreviewReturnSize=[this.canvas.width,this.canvas.height];
  return originalNativePreviewBegin.call(this);
};
previewPrototype.resize=function(width,height,dpr=1){
  if(!this.previewActive)return originalNativePreviewResize.call(this,width,height,dpr);
  if(!this.ready||this.lost||width<=0||height<=0)return false;
  this.lastDPR=dpr;this.nativePreviewResize=[width,height,dpr];
  const size=this.targetDimensions(width,height,dpr);
  if(this.targetSize===size.key)return true;
  this.releaseTarget(this.target);this.target={w:size.w,h:size.h,samples:1,nativeOnly:true};this.targetSize=size.key;this.msaaSamples=1;return true;
};
Render3D.View.prototype.drawPreview=function(options={}){
  if(!NativePreview.supported(options.material)){
    NativePreview.timing(this,'Source WebGL');
    if(this.target?.nativeOnly){this.target=null;this.targetSize='';originalNativePreviewResize.call(this,...this.nativePreviewResize);}
    return originalNativePreviewDraw.call(this,options);
  }
  if(!this.previewActive||!this.target||this.lost)return false;
  this.selectRenderView('Preview');
  NativePreview.timing(this,'Native OpenGL');
  this.nativePreviewOwner??=++NativePreview.owner;
  const frame=NativePreview.request(options.material,{owner:this.nativePreviewOwner,time:options.time??0,width:this.target.w,height:this.target.h,shape:options.shape||'sphere',yaw:options.yaw??.6,elevation:options.elevation??.35,distance:options.distance??3.4,background:options.background||'#26382c',modelMatrix:options.modelMatrix?Array.from(options.modelMatrix):null},false,this.nativePreviewFrame?.pixels);
  NativePreview.blit(this,frame);this.nativePreviewFrame=frame;this.nativePreviewBackend=frame.backend;this.frameStats={vertices:frame.vertices,polygons:frame.polygons,drawCalls:frame.drawCalls};return true;
};
Render3D.View.prototype.endPreview=function(){
  try{if(this.nativePreviewOwner)NativeHost.call({op:'preview-close',owner:this.nativePreviewOwner});}
  finally{
    this.nativePreviewOwner=null;NativePreview.release(this);originalNativePreviewEnd.call(this);
    const size=this.nativePreviewReturnSize;this.nativePreviewReturnSize=null;this.nativePreviewResize=null;
    if(size){if(this.canvas.width!==size[0])this.canvas.width=size[0];if(this.canvas.height!==size[1])this.canvas.height=size[1];}
  }
};
Render3D.View.prototype.dispose=function(){if(this.nativePreviewOwner)try{NativeHost.call({op:'preview-close',owner:this.nativePreviewOwner});}catch{}this.nativePreviewOwner=null;NativePreview.release(this);return originalNativePreviewDispose.call(this);};
const originalNativeFinderGPU=FinderPreview.createGPU;
FinderPreview.createGPU=function(main,description){
  if(description.kind!=='material'||!NativePreview.supported(description.material))return originalNativeFinderGPU(main,description);
  const owner=++NativePreview.owner,context=main.contextGeneration;let pending=null,pixels=null,current=description;
  const api={native:true,closed:false,animated:!!description.material.bundle.extensions.alkkagiEditor.shadow.dependencies.time,view:{nativeCanvas2D:true},allocations:0,submissions:0,readbacks:0,bytes:0,cpuMs:0};
  const valid=()=>{if(api.closed||main.lost||main.contextGeneration!==context)throw Error('Stale Native Preview');};
  NativePreview.request(current.material,{},true);Object.defineProperty(api,'pending',{get:()=>!!pending});
  api.update=next=>{valid();if(next.kind!=='material'||!NativePreview.supported(next.material))return false;NativePreview.request(next.material,{},true);current=next;api.animated=!!next.material.bundle.extensions.alkkagiEditor.shadow.dependencies.time;pending=null;return true;};
  api.draw=(width,height,{camera,shape='sphere',background='#c8c8c8',time=0}={})=>{valid();if(![width,height].every(v=>Number.isInteger(v)&&v>0&&v<=512))throw Error('Preview 크기 범위 1~512');if(pending)return false;const start=performance.now(),frame=NativePreview.request(current.material,{owner,time,width,height,shape:current.shape||shape,yaw:camera.yaw,elevation:camera.pitch,distance:camera.distance,background,modelMatrix:current.modelMatrix?Array.from(current.modelMatrix):null},false,pixels);pixels=frame.pixels;pending={width,height,pixels};api.bytes=pixels.byteLength;api.cpuMs=performance.now()-start;api.timings={...frame.timings,gpuComplete:null};api.view.nativePreviewBackend=frame.backend;api.submissions++;api.readbacks++;return true;};
  api.poll=()=>{valid();const frame=pending;pending=null;return frame;};api.dispose=()=>{if(api.closed)return;api.closed=true;pending=pixels=null;api.bytes=0;NativeHost.call({op:'preview-close',owner});if(main.finderPreviewGPU===api)main.finderPreviewGPU=null;};main.finderPreviewGPU=api;return api;
};

const originalNativeMaterialPrepare=Render3D.View.prototype.prepareMaterials;
Render3D.View.prototype.prepareMaterials=function(materials,options){
  if(options?.nativeBattle&&game?.nativeBaseline&&NativeBattleVisual.lightingSupported(game)){
    const visual=sceneMaterials();
    if(!visual.customEffects&&!VisualBridge.build(editorDB.snapshot)){
      const data=NativeBattleVisual.prepare(game,{materials:visual});
      if(!data.error)return originalNativeMaterialPrepare.call(this,[],options);
    }
  }
  for(const material of materials)NativePreview.prepare(material);
  return originalNativeMaterialPrepare.call(this,materials,options);
};
