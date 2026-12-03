'use strict';
const NativeTransfer={
  images:new Set(),project:null,token:0,
  prepare(request){
    let value=request;
    const compact=rows=>rows?.map(row=>this.images.has(row.id)?{id:row.id}:row);
    if(request.images)value={...value,images:compact(request.images)};
    for(const key of ['definition','sceneBindings'])if(request[key]?.images)value={...value,[key]:{...request[key],images:compact(request[key].images)}};
    if(request.op==='file-begin'&&request.action!=='open'&&this.project&&this.token){
      const refs=[],project={...request.project};
      for(const key of Object.keys(project))if(project[key]===this.project[key]&&EditorContractCore.deepImmutable(project[key])){refs.push(key);delete project[key];}
      if(refs.length)value={...value,project,projectRefs:refs,projectBase:this.token};
    }
    return value;
  },
  accepted(request,reply){
    for(const rows of [request.images,request.definition?.images,request.sceneBindings?.images])for(const row of rows||[])this.images.add(row.id);
    if(reply.projectToken){this.token=reply.projectToken;this.project=request.project;}
    if(request.op==='asset-reset'){this.images.clear();this.project=null;this.token=0;}
  },
  reset(){this.images.clear();this.project=null;this.token=0;}
};
