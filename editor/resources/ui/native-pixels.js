'use strict';
const NativeFramePacer={
  time:null,
  now(){return this.time??performance.now();},
  frame(time,callback){this.time=time;NativeFrameStats.begin();try{return callback(time);}finally{this.time=null;}},
  take(state,now,urgent=false){
    if(state.frameClock===now&&!urgent)return false;
    const cost=Number.isFinite(state.costMs)?Math.max(0,state.costMs):0;
    state.averageCost=state.averageCost==null?cost:state.averageCost*.85+Math.min(cost,state.averageCost+8)*.15;
    const period=Math.max(1000/240,state.averageCost),deadline=state.nextBudgetAt??now;
    if(!urgent&&now+.25<deadline)return false;
    state.frameClock=now;state.nextBudgetAt=urgent||now-deadline>period?now+period:deadline+period;return true;
  }
};
const NativeFrameStats={
  begin(){this.current=null;},
  record(backend,rendered,submitted,age=0){
    const now=NativeFramePacer.now(),scope=backend+'|'+game?.nativeGeneration;
    if(this.scope!==scope){this.scope=scope;this.started=now;this.loops=this.frames=this.submissions=this.reused=0;this.gaps=[];this.lastFrame=null;}
    this.current={backend,rendered,submitted,age};this.age=age;
    if(rendered){this.frames++;if(this.lastFrame!=null){this.gaps.push(now-this.lastFrame);if(this.gaps.length>120)this.gaps.shift();}this.lastFrame=now;}
    this.submissions+=+submitted;this.reused+=+!rendered;
  },
  sample(time,drawn){
    if(activeTab!==3||document.hidden){this.scope=null;resetFPS();return;}
    if(!this.current&&drawn)this.record('Web',true,true);
    if(!this.scope){updateText('fps-readout','FPS —');return;}
    this.loops++;const elapsed=time-this.started;if(elapsed<500)return;
    const rate=n=>Math.round(n*1000/elapsed),sorted=[...this.gaps].sort((a,b)=>a-b),gap=p=>(sorted[Math.min(sorted.length-1,Math.floor(sorted.length*p))]??0).toFixed(1);
    const readout=$('fps-readout');updateText('fps-readout','FPS '+rate(this.frames));readout.dataset.renderFps=String(rate(this.frames));
    readout.title=this.scope.split('|')[0]+' · RAF '+rate(this.loops)+' FPS · 새 프레임 '+rate(this.frames)+' FPS · 제출 '+rate(this.submissions)+' FPS · 재사용 '+this.reused+'회 · 간격 p50/p95/max '+gap(.5)+'/'+gap(.95)+'/'+gap(1)+' ms · 표시 나이 '+this.age.toFixed(1)+' ms';
    this.started=time;this.loops=this.frames=this.submissions=this.reused=0;
  }
};
const NativePixels={
  id:0,buffer:null,
  read(frame,destination=null){
    const bytes=frame.width*frame.height*4;if(!Number.isSafeInteger(frame.width)||!Number.isSafeInteger(frame.height)||frame.width<=0||frame.height<=0||bytes>33177600)throw Error('NATIVE_PIXEL_SIZE');
    const shared=frame.pixelBuffer;
    if(shared){
      if(!this.buffer||shared.id!==this.id||shared.bytes!==bytes||this.buffer.byteLength<bytes)throw Error('NATIVE_PIXEL_BUFFER');
      // Cached battle frames and pending Preview results must survive the next Native request.
      const source=new Uint8ClampedArray(this.buffer,0,bytes);if(destination){if(destination.length!==bytes)throw Error("NATIVE_PIXEL_SIZE");destination.set(source);return destination;}return source.slice();
    }
    if(typeof frame.rgba!=='string')throw Error('NATIVE_PIXEL_MISSING');
    const binary=atob(frame.rgba);if(binary.length!==bytes)throw Error('NATIVE_PIXEL_SIZE');
    const pixels=destination||new Uint8ClampedArray(bytes);if(pixels.length!==bytes)throw Error("NATIVE_PIXEL_SIZE");for(let i=0;i<bytes;i++)pixels[i]=binary.charCodeAt(i);delete frame.rgba;return pixels;
  }
};
chrome.webview.addEventListener('sharedbufferreceived',event=>{
  const data=event.additionalData;if(data?.kind!=='altang-rgba-v1')return;
  const buffer=event.getBuffer();
  if(!Number.isSafeInteger(data.id)||data.id<1||buffer.byteLength!==data.bytes||data.bytes!==33177600){chrome.webview.releaseBuffer(buffer);return;}
  if(NativePixels.buffer)chrome.webview.releaseBuffer(NativePixels.buffer);NativePixels.buffer=buffer;NativePixels.id=data.id;
});
