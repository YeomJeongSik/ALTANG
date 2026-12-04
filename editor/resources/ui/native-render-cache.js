'use strict';
// Reuse verified programs across view switches; retain only a bounded inactive set.
(()=>{
  const P=Render3D.WebGL2RenderDevice.prototype;
  const prune=P.pruneMaterials,reset=P.resetProjectView,init=P.init,lost=P.markLost,dispose=P.dispose;
  P.pruneMaterials=function(extra=[]){
    const generation=editorDB.generation,changed=this.nativeProgramGeneration!==generation;
    this.nativeProgramGeneration=generation;
    const retained=this.nativeProgramCache??=new Map(),keep=new Set([...(this.materialKeys||[]),...extra]);
    for(const key of retained.keys())if(!this.programs[key])retained.delete(key);
    for(const key of Object.keys(this.programs))if(key.startsWith('material:')){
      if(keep.has(key)){retained.delete(key);retained.set(key,true);}
      else if(!retained.has(key))retained.set(key,true);
    }
    const inactive=[...retained.keys()].filter(key=>!keep.has(key));let bytes=inactive.reduce((n,key)=>n+key.length*2,0),count=inactive.length;
    for(const key of inactive){
      if(changed||count>32||bytes>8*2**20){retained.delete(key);count--;bytes-=key.length*2;}
      else keep.add(key);
    }
    return prune.call(this,[...keep]);
  };
  P.resetProjectView=function({preserveMaterials=true,...options}={}){
    if(!preserveMaterials)this.nativeProgramGeneration=null;
    const result=reset.call(this,{...options,preserveMaterials});
    if(this.nativeProgramGeneration!==editorDB.generation)this.pruneMaterials();
    return result;
  };
  P.init=function(){this.nativeProgramCache=new Map();this.nativeProgramGeneration=editorDB.generation;return init.call(this);};
  P.markLost=function(){this.nativeProgramCache?.clear();return lost.call(this);};
  P.dispose=function(){this.nativeProgramCache?.clear();return dispose.call(this);};

  // Rig programs and streams must be ready before publishing a Scene candidate.
  const prepare=P.prepareMaterials,check=P.checkMaterials,cancel=P.cancelMaterials,commit=P.commitMaterials;
  P.prepareMaterials=function(materials,options={}){
    const ticket=prepare.call(this,materials,options);
    try{
      if(options.visualProject?.sceneObjects.some(o=>o.components.some(c=>c.type==='Skin')))
        ticket.nativeRigScene=this.prepareScene(options.visualProject);
      return ticket;
    }catch(error){this.cancelMaterials(ticket);throw error;}
  };
  P.checkMaterials=function(ticket){check.call(this,ticket);if(ticket.nativeRigScene)this.checkScene(ticket.nativeRigScene);};
  P.cancelMaterials=function(ticket){if(ticket?.nativeRigScene)this.cancelScene(ticket.nativeRigScene);return cancel.call(this,ticket);};
  P.commitMaterials=function(ticket){this.checkMaterials(ticket);commit.call(this,ticket);if(ticket.nativeRigScene)this.commitScene(ticket.nativeRigScene,{prune:false});};
})();

// Native battle uploads its own images. Warm only default templates used by the current view.
(()=>{
 const usage=EditorMaterials.usage;
 EditorMaterials.usage=function(project,entries=[]){
  const rows=usage(project,entries);if(typeof NativeStoneMaterialRefs==='undefined')return rows;
  const required=new Set(),collect=value=>{
   if(!value||typeof value!=='object')return;
   if(value.kind==='Instance'){required.add(value.id);return;}
   for(const item of Object.values(value))if(item&&typeof item==='object')collect(item);
  };
  collect(project.sceneObjects);collect(FinderProject.data(project)?.gamePin?.content.sceneObjects);
  collect(project.gameSettings?.codeGame?.resources);collect(project.extensions.alkkagiEditor.enhanced?.visuals);collect(entries);
  for(const template of project.extensions.alkkagiEditor.visualTemplates)if(template.materialRef.id!==NativeStoneMaterialRefs[template.id])collect(template.materialRef);
  if(!SceneWorkspace.enabled&&game){
   required.add(NativeStoneMaterialRefs.field);
   for(const unit of game.s.units){const ref=EditorMaterials.defaultUnitMaterial(project,unit).ref;if(ref.kind==='Instance')required.add(ref.id);}
  }
  const defaults=new Set([...Object.values(NativeStoneMaterialRefs),...EditorMaterials.teamMaterialRefs(project).filter(ref=>ref.kind==='Instance').map(ref=>ref.id)]);
  return rows.filter(m=>m.ref?.kind!=='Instance'||!defaults.has(m.ref.id)||required.has(m.ref.id));
 };
})();
