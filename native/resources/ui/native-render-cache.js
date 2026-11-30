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
