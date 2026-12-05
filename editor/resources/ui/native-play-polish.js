'use strict';
// LOD diagnostics (debug key 1) fall back to the Web renderer; there, stones with a PBR material (the default
// white/black Porcelain stones) bound the generic program, which ignores the LOD color. Draw them with the
// legacy surface program in LOD mode so every stone shows its LOD tier.
const nativeOriginalSurface=Render3D.View.prototype.surface;
Render3D.View.prototype.surface=function(mesh,m,color,options={},shadow=false){
  if(!shadow&&this.debugMode==='lod'&&(mesh===this.stone||mesh===this.stoneLow)&&options?.material&&this.materialProgram(options.material)!=='surface'){
    if(this.activeProgram!==this.programs.surface){this.use('surface');this.bindSurface();}
    return nativeOriginalSurface.call(this,mesh,m,color,{...options,material:null},shadow);
  }
  return nativeOriginalSurface.apply(this,arguments);
};
// TAB toggles 2D/3D only while the canvas itself has focus. After clicking the pause button or another HUD
// control, focus sits elsewhere and TAB just moved focus; on the free play screen, refocus the canvas and toggle.
addEventListener('keydown',e=>{
  if(e.key!=='Tab'||e.defaultPrevented||e.shiftKey||e.ctrlKey||e.altKey||e.metaKey||e.isComposing||document.activeElement===canvas)return;
  if(!game||activeTab!==3||showSetup||focusedDialog||activeEditor!=='none'||window.SceneWorkspace?.enabled||editorIO.busy||!$('rewards').hidden||editorTextTarget(e.target))return;
  e.preventDefault();canvas.focus({preventScroll:true});if(e.repeat)return;
  setRendererMode(rendererWanted==='3d'?'2d':'3d').then(ready=>{if(ready&&rendererWanted==='3d'){flushBoard(0);requestAimPointer();}});
});
