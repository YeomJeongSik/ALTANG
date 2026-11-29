'use strict';
const NativeInput={
  composing:false,keys:new Map(),sequence:0,
  key(event){
    if(!event.altKey&&(event.ctrlKey||event.metaKey)){
      const key=event.key.toLowerCase();if(key==='s')return event.shiftKey?'SaveAs':'Save';if(key==='o')return 'Open';if(key==='z')return event.shiftKey?'Redo':'Undo';if(key==='y')return 'Redo';
    }
    return {Space:'Fire',Escape:'Cancel',KeyP:'Pause',Tab:'ToggleView',ArrowLeft:'Left',ArrowRight:'Right',F6:'FocusRuntime'}[event.code];
  },
  capture(event){
    const target=event.target||document.activeElement;
    return {modal:!!(focusedDialog||editorIO.busy||document.body.inert),
      text:editorTextTarget(target)||this.key(event)!=='Save'&&target!==$('fire')&&['BUTTON','A','SUMMARY'].includes(target?.tagName),
      ime:this.composing||event.isComposing||event.keyCode===229,
      gesture:!!(editorColumnDrag||editorPreview.drag||graphEditor.gesture||materialEditor.gesture),
      editor:showSetup||activeEditor!=='none'||!!window.SceneWorkspace?.enabled,
      runtimeFocused:activeTab===3&&!document.hidden};
  },
  focus(active){this.keys.clear();NativeHost.call({op:'input-focus',active});},
  submit(game,kind,payload={}){
    if(typeof NativeIO!=='undefined'&&NativeIO.pending)return false;
    if(!game?.nativeBaseline||game.nativeConnected===false)return false;
    if((kind==='Aim'||kind==='Fire')&&(!game.s.actorId||!canAim()))return false;
    const reply=NativeHost.call({op:'input-command',generation:game.nativeGeneration,id:++this.sequence,actor:game.s.actorId||0,kind,...payload});
    game.lastNativeInput=reply;return reply.queued;
  },
  point(event,mode){
    const surface=mode==='3d'?canvas3D:canvas,rect=surface.getBoundingClientRect();
    if(!(rect.width>0&&rect.height>0))return null;
    const width=Math.max(64,Math.min(1920,surface.width)),height=Math.max(64,Math.min(1080,surface.height));
    return NativeHost.call({op:'input-point',mode,x:(event.clientX-rect.left)*width/rect.width,y:(event.clientY-rect.top)*height/rect.height,width,height}).point;
  },
  handle(event,down){
    const code=event.code||event.key,key=down?this.key(event):this.keys.get(code)||this.key(event);if(!key)return;
    if(down)this.keys.set(code,key);else this.keys.delete(code);
    const capture=this.capture(event),intent=NativeHost.call({op:'input-key',key,down,repeat:!!event.repeat,capture}).intent;
    event.nativeInputIntent=intent;
    if(!down||capture.text||capture.modal||capture.ime||capture.gesture)return;
    if(capture.editor){return;}
    const runtime=['Fire','Cancel','Pause','Left','Right','FocusRuntime'].includes(key)||key==='ToggleView'&&event.target===canvas;
    if(!runtime)return;event.preventDefault();event.stopImmediatePropagation();if(!intent)return;
    if(intent==='ToggleView'){setRendererMode(rendererWanted==='3d'?'2d':'3d');return;}
    if(intent==='FocusRuntime'){canvas.focus({preventScroll:true});return;}
    if(!game?.nativeBaseline)return;
    if(intent==='AimLeft'||intent==='AimRight')this.submit(game,'Aim',{angle:((game.s.angle||0)+(intent==='AimLeft'?-1:1)+360)%360});
    else this.submit(game,{Fire:'Fire',Cancel:game.s.phase==='aim'?'CancelAim':'Pause',Pause:game.s.paused?'Resume':'Pause'}[intent]);
  }
};
addEventListener('keydown',event=>NativeInput.handle(event,true),true);
addEventListener('keyup',event=>NativeInput.handle(event,false),true);
addEventListener('blur',()=>NativeInput.focus(false));
addEventListener('focus',()=>NativeInput.focus(!document.hidden));
document.addEventListener('visibilitychange',()=>NativeInput.focus(!document.hidden&&document.hasFocus()));
document.addEventListener('compositionstart',()=>{NativeInput.composing=true;NativeInput.focus(false);});
document.addEventListener('compositionend',()=>{NativeInput.composing=false;NativeInput.focus(document.hasFocus());});
