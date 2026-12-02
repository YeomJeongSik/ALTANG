'use strict';
const NativeFramePacer={
  take(state,now,urgent=false){
    const interval=1000/60;
    if(urgent||state.nextFrameAt==null||now<(state.frameClock??-Infinity)){state.nextFrameAt=now+interval;state.frameClock=now;return true;}
    state.frameClock=now;if(now<state.nextFrameAt)return false;
    state.nextFrameAt+=(Math.floor((now-state.nextFrameAt)/interval)+1)*interval;return true;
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
