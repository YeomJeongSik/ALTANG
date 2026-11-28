"""Package the pinned play UI and connect only the current Native state/display service."""
from pathlib import Path
import argparse,hashlib,json

SOURCE_SHA='c8613f7c0af2a62b6a5f4863fc278013ab90da2e9319e2161773539016daef97'
def build(source,output):
    data=source.read_bytes()
    if hashlib.sha256(data).hexdigest()!=SOURCE_SHA:raise ValueError('PROTOTYPE_SOURCE_HASH')
    text=data.decode('utf-8');tag='<script id="engine-script">';start=text.index(tag)+len(tag);end=text.index('</script>',start)
    engine=text[start:end]
    old="projectEngine.registerRuntime('alkkagi',input=>input?.sceneObjects?AlkkagiProject.create(input,AlkkagiCore.Game,SceneProject.world(input)):new AlkkagiCore.Game(input));"
    if engine.count(old)!=1:raise ValueError('RUNTIME_ANCHOR')
    engine=engine.replace(old,"projectEngine.registerRuntime('alkkagi',input=>nativeBaselineGame(input));")
    engine=engine.replace('function canAim(){','function canAim(){return false;',1)
    engine=engine.replace('new Render3D.View(canvas3D,legacyResources())','new NativeBaselineView(canvas3D,legacyResources())')
    anchor='return {ok:true,errors:[]};'  # Do not alter unrelated source checks.
    engine=engine.replace("function setAimAngle(angle){if(!canAim()||!Number.isFinite(angle)||angle<0||angle>=360)return false;game.s.angle=angle;game.s.phase='aim';return true;}","function setAimAngle(angle){if(!canAim()||!Number.isFinite(angle)||angle<0||angle>=360)return false;if(game?.nativeBaseline)return game.queueNative('Aim',{angle});game.s.angle=angle;game.s.phase='aim';return true;}")
    engine=engine.replace("function cancelAim(){if(game?.s.phase==='aim')game.s.phase='prepare';}","function cancelAim(){if(game?.s.phase==='aim'){if(game.nativeBaseline)game.queueNative('CancelAim');else game.s.phase='prepare';}}")
    view='''
class NativeBaselineView extends Render3D.View {
 draw(game,visual){
  if(!game?.nativeBaseline)return super.draw(game,visual);
  const width=Math.max(64,Math.min(1920,this.canvas.width)),height=Math.max(64,Math.min(1080,this.canvas.height)),key=width+':'+height;
  if(this.nativeKey!==key){this.nativeFrame=nativeFrame(width,height,'3d');this.nativeKey=key;}
  const frame=this.nativeFrame,gl=this.gl,read=gl.getParameter(gl.READ_FRAMEBUFFER_BINDING),draw=gl.getParameter(gl.DRAW_FRAMEBUFFER_BINDING),active=gl.getParameter(gl.ACTIVE_TEXTURE),scissor=gl.isEnabled(gl.SCISSOR_TEST);
  gl.activeTexture(gl.TEXTURE0);const texture=gl.getParameter(gl.TEXTURE_BINDING_2D),pbo=gl.getParameter(gl.PIXEL_UNPACK_BUFFER_BINDING);
  const unpack=[gl.UNPACK_ALIGNMENT,gl.UNPACK_ROW_LENGTH,gl.UNPACK_SKIP_PIXELS,gl.UNPACK_SKIP_ROWS,gl.UNPACK_FLIP_Y_WEBGL,gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL,gl.UNPACK_COLORSPACE_CONVERSION_WEBGL].map(key=>[key,gl.getParameter(key)]);
  try{
   this.nativeTexture??=gl.createTexture();this.nativeBuffer??=gl.createFramebuffer();
   gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER,null);gl.bindTexture(gl.TEXTURE_2D,this.nativeTexture);gl.pixelStorei(gl.UNPACK_ALIGNMENT,4);
   for(const key of [gl.UNPACK_ROW_LENGTH,gl.UNPACK_SKIP_PIXELS,gl.UNPACK_SKIP_ROWS,gl.UNPACK_FLIP_Y_WEBGL,gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL])gl.pixelStorei(key,0);gl.pixelStorei(gl.UNPACK_COLORSPACE_CONVERSION_WEBGL,gl.NONE);
   gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR);
   gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,width,height,0,gl.RGBA,gl.UNSIGNED_BYTE,frame.pixels);
   gl.bindFramebuffer(gl.READ_FRAMEBUFFER,this.nativeBuffer);gl.framebufferTexture2D(gl.READ_FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,this.nativeTexture,0);
   if(gl.checkFramebufferStatus(gl.READ_FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE)throw Error('Native presentation target');
   gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,null);gl.disable(gl.SCISSOR_TEST);
   gl.blitFramebuffer(0,height,width,0,0,0,this.canvas.width,this.canvas.height,gl.COLOR_BUFFER_BIT,gl.LINEAR);
   if(gl.getError()!==gl.NO_ERROR)throw Error('Native presentation failed');this.nativeFrameCount=(this.nativeFrameCount||0)+1;this.cameraMoving=false;return true;
  }finally{
   gl.bindFramebuffer(gl.READ_FRAMEBUFFER,read);gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,draw);gl.bindTexture(gl.TEXTURE_2D,texture);gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER,pbo);for(const [key,value]of unpack)gl.pixelStorei(key,value);gl.activeTexture(active);if(scissor)gl.enable(gl.SCISSOR_TEST);
  }
 }
 dispose(){if(this.nativeTexture)this.gl.deleteTexture(this.nativeTexture);if(this.nativeBuffer)this.gl.deleteFramebuffer(this.nativeBuffer);this.nativeTexture=this.nativeBuffer=null;super.dispose();}
}
'''
    registration=engine.index("projectEngine.registerRuntime('alkkagi'")
    engine=engine[:registration]+view+engine[registration:]
    text=text[:start]+engine+text[end:]
    text=text.replace(tag,'<script src="native-host.js"></script>\n'+tag,1)
    text=text.replace('</head>','<script>document.documentElement.classList.add("native-starting");</script><link rel="stylesheet" href="native-play.css">\n</head>',1)
    text=text.replace('</body>','<script src="native-play.js"></script><script src="native-input.js"></script><script src="native-startup.js"></script>\n</body>',1)
    output.parent.mkdir(parents=True,exist_ok=True);encoded=text.encode('utf-8');output.write_bytes(encoded)
    (output.parent/'native-ui-manifest.json').write_text(json.dumps({'sourceSHA256':SOURCE_SHA,'nativeUISHA256':hashlib.sha256(encoded).hexdigest(),'scope':'Play/settings/HUD/Scene/material/node UI','backend':'WebView2 UI; Native initial state and baseline OpenGL view','runtimeRequiresPrototypeSource':False},indent=2)+'\n',encoding='utf-8')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--source',type=Path,required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args();build(a.source,a.output)
