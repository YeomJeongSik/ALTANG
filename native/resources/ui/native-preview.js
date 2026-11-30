'use strict';
const NativePreview={
  owner:0,unsupported:new WeakSet(),encoded:new WeakMap(),
  initializeOutput(gl){
    // WebView's discarded default buffer must be initialized before a frame-boundary blit.
    const color=gl.getParameter(gl.COLOR_CLEAR_VALUE),mask=gl.getParameter(gl.COLOR_WRITEMASK);
    gl.colorMask(true,true,true,true);gl.clearColor(0,0,0,1);gl.clear(gl.COLOR_BUFFER_BIT);
    gl.clearColor(...color);gl.colorMask(...mask);
  },
  supported:material=>['MM_Unlit','MM_StandardPBR'].includes(material?.masterId)&&material.bundle.sourceKind==='Graph'&&!NativePreview.unsupported.has(material),
  timing(view,backend){
    if(view.nativeTimingBackend!==backend){view.resetGpuTiming();view.nativeTimings=null;view.nativeTimingBackend=backend;}
    if(backend==='Native OpenGL')view.gpuStatus='Native GPU 미측정';
  },
  encode(material){
    const key=JSON.stringify([editorDB.generation,editorDB.revision,material.values,material.bundle]),cached=this.encoded.get(material),assets=material.assets||editorDB.snapshot.assets;
    if(cached?.key===key&&cached.assets===assets)return cached.value;
    const value=NativeSceneStart.material(material);this.encoded.set(material,{key,assets,value});return value;
  },
  request(material,options={},validate=false){
    const encoded=this.encode(material),reply=NativeHost.call({op:validate?'validate-material':'preview-material',...encoded.row,images:encoded.images,...options});
    if(!validate)reply.pixels=NativePixels.read(reply);
    return reply;
  },
  blit(view,frame){
    const gl=view.gl,read=gl.getParameter(gl.READ_FRAMEBUFFER_BINDING),draw=gl.getParameter(gl.DRAW_FRAMEBUFFER_BINDING),active=gl.getParameter(gl.ACTIVE_TEXTURE);gl.activeTexture(gl.TEXTURE0);
    const texture=gl.getParameter(gl.TEXTURE_BINDING_2D),pbo=gl.getParameter(gl.PIXEL_UNPACK_BUFFER_BINDING),scissor=gl.isEnabled(gl.SCISSOR_TEST);
    const unpack=[gl.UNPACK_ALIGNMENT,gl.UNPACK_ROW_LENGTH,gl.UNPACK_SKIP_PIXELS,gl.UNPACK_SKIP_ROWS,gl.UNPACK_FLIP_Y_WEBGL,gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL,gl.UNPACK_COLORSPACE_CONVERSION_WEBGL].map(k=>[k,gl.getParameter(k)]);
    try{
      if(view.nativePreviewContext!==view.contextGeneration){view.nativePreviewTexture=view.nativePreviewBuffer=null;view.nativePreviewSize='';view.nativePreviewContext=view.contextGeneration;}
      view.nativePreviewTexture??=gl.createTexture();view.nativePreviewBuffer??=gl.createFramebuffer();gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER,null);gl.bindTexture(gl.TEXTURE_2D,view.nativePreviewTexture);gl.pixelStorei(gl.UNPACK_ALIGNMENT,4);
      for(const k of [gl.UNPACK_ROW_LENGTH,gl.UNPACK_SKIP_PIXELS,gl.UNPACK_SKIP_ROWS,gl.UNPACK_FLIP_Y_WEBGL,gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL])gl.pixelStorei(k,0);gl.pixelStorei(gl.UNPACK_COLORSPACE_CONVERSION_WEBGL,gl.NONE);
      gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR);
      const size=frame.width+'x'+frame.height;if(view.nativePreviewSize===size)gl.texSubImage2D(gl.TEXTURE_2D,0,0,0,frame.width,frame.height,gl.RGBA,gl.UNSIGNED_BYTE,frame.pixels);
      else gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,frame.width,frame.height,0,gl.RGBA,gl.UNSIGNED_BYTE,frame.pixels);
      gl.bindFramebuffer(gl.READ_FRAMEBUFFER,view.nativePreviewBuffer);gl.framebufferTexture2D(gl.READ_FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,view.nativePreviewTexture,0);if(gl.checkFramebufferStatus(gl.READ_FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE)throw Error('Native Preview target');
      gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,view.outputFramebuffer||null);gl.disable(gl.SCISSOR_TEST);if(!view.outputFramebuffer)this.initializeOutput(gl);gl.blitFramebuffer(0,frame.height,frame.width,0,0,0,view.target.w,view.target.h,gl.COLOR_BUFFER_BIT,gl.LINEAR);if(gl.getError()!==gl.NO_ERROR)throw Error('Native Preview blit');view.nativePreviewSize=size;
    }finally{gl.bindFramebuffer(gl.READ_FRAMEBUFFER,read);gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,draw);gl.bindTexture(gl.TEXTURE_2D,texture);gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER,pbo);for(const[k,v]of unpack)gl.pixelStorei(k,v);gl.activeTexture(active);if(scissor)gl.enable(gl.SCISSOR_TEST);}
  },
  release(view){if(view.nativePreviewTexture)view.gl.deleteTexture(view.nativePreviewTexture);if(view.nativePreviewBuffer)view.gl.deleteFramebuffer(view.nativePreviewBuffer);view.nativePreviewTexture=view.nativePreviewBuffer=view.nativePreviewFrame=null;view.nativePreviewSize='';}
};
const originalNativeDebugTiming=renderDebug;
renderDebug=function(){
  const before=debugPaintAt,result=originalNativeDebugTiming.apply(this,arguments),t=renderer3D?.nativeTimings;
  if(debugPaintAt!==before&&debugEnabled&&t&&rendererMode==='3d'&&rendererWanted==='3d'&&activeEditor==='none'&&!SceneWorkspace.enabled&&renderer3D.nativeTimingBackend==='Native OpenGL'){
    const ms=value=>Number.isFinite(value)?value.toFixed(2)+' ms':'측정 대기';
    updateText('debug-timing','CPU 주 프레임 '+ms(frameCpuMs)+' · Native GPU '+ms(t.gpuMs));
    $('debug-timing').title+=' Native: CPU 제출 '+ms(t.renderMs)+' / readback '+ms(t.readbackMs)+' / RPC 전체 '+ms(t.rpcMs)+' / 픽셀 복사 '+ms(t.copyMs)+' / 업로드 제출 '+ms(t.uploadMs)+' / 화면 복사 제출 '+ms(t.presentMs)+'. GPU 렌더 '+ms(t.gpuMs)+' (프레임 '+t.gpuSampleFrame+'/'+t.renderFrame+'). RPC는 CPU 제출·readback을 포함하며 합산하지 않습니다. 업로드·화면 복사는 GPU 완료 시간이 아닙니다.';
  }
  return result;
};
const originalNativePreviewDraw=Render3D.View.prototype.drawPreview,originalNativePreviewEnd=Render3D.View.prototype.endPreview,originalNativePreviewDispose=Render3D.View.prototype.dispose;
Render3D.View.prototype.drawPreview=function(options={}){
  if(!NativePreview.supported(options.material)){NativePreview.timing(this,'Source WebGL');return originalNativePreviewDraw.call(this,options);}
  if(!this.previewActive||!this.target||this.lost)return false;
  NativePreview.timing(this,'Native OpenGL');
  this.nativePreviewOwner??=++NativePreview.owner;
  const frame=NativePreview.request(options.material,{owner:this.nativePreviewOwner,width:this.target.w,height:this.target.h,shape:options.shape||'sphere',yaw:options.yaw??.6,elevation:options.elevation??.35,distance:options.distance??3.4,background:options.background||'#26382c',modelMatrix:options.modelMatrix?Array.from(options.modelMatrix):null});
  NativePreview.blit(this,frame);this.nativePreviewFrame=frame;this.nativePreviewBackend=frame.backend;this.frameStats={vertices:frame.vertices,polygons:frame.polygons,drawCalls:frame.drawCalls};return true;
};
Render3D.View.prototype.endPreview=function(){if(this.nativePreviewOwner){try{NativeHost.call({op:'preview-close',owner:this.nativePreviewOwner});}finally{this.nativePreviewOwner=null;NativePreview.release(this);}}return originalNativePreviewEnd.call(this);};
Render3D.View.prototype.dispose=function(){if(this.nativePreviewOwner)try{NativeHost.call({op:'preview-close',owner:this.nativePreviewOwner});}catch{}this.nativePreviewOwner=null;NativePreview.release(this);return originalNativePreviewDispose.call(this);};
const originalNativeFinderGPU=FinderPreview.createGPU;
FinderPreview.createGPU=function(main,description){
  if(description.kind!=='material'||description.effectKind||description.template||!NativePreview.supported(description.material))return originalNativeFinderGPU(main,description);
  const owner=++NativePreview.owner,context=main.contextGeneration;let pending=null,current=description;
  const api={native:true,closed:false,animated:false,view:{nativeCanvas2D:true},allocations:0,submissions:0,readbacks:0,bytes:0,cpuMs:0};
  const valid=()=>{if(api.closed||main.lost||main.contextGeneration!==context)throw Error('Stale Native Preview');};
  NativePreview.request(current.material,{},true);Object.defineProperty(api,'pending',{get:()=>!!pending});
  api.update=next=>{valid();if(!NativePreview.supported(next.material))return false;NativePreview.request(next.material,{},true);current=next;pending=null;return true;};
  api.draw=(width,height,{camera,shape='sphere',background='#c8c8c8'}={})=>{valid();if(pending)return false;const start=performance.now(),frame=NativePreview.request(current.material,{owner,width,height,shape:current.shape||shape,yaw:camera.yaw,elevation:camera.pitch,distance:camera.distance,background,modelMatrix:current.modelMatrix?Array.from(current.modelMatrix):null});pending={width,height,pixels:frame.pixels};api.cpuMs=performance.now()-start;api.timings={rpcAndCopy:api.cpuMs,gpuComplete:null};api.view.nativePreviewBackend=frame.backend;api.submissions++;api.readbacks++;return true;};
  api.poll=()=>{valid();const frame=pending;pending=null;return frame;};api.dispose=()=>{if(api.closed)return;api.closed=true;pending=null;NativeHost.call({op:'preview-close',owner});if(main.finderPreviewGPU===api)main.finderPreviewGPU=null;};main.finderPreviewGPU=api;return api;
};

const originalNativeMaterialPrepare=Render3D.View.prototype.prepareMaterials;
Render3D.View.prototype.prepareMaterials=function(materials,options){
  for(const material of materials)if(NativePreview.supported(material)){
    try{NativePreview.request(material,{},true);}catch{NativePreview.unsupported.add(material);}
  }
  return originalNativeMaterialPrepare.call(this,materials,options);
};
