'use strict';
const NativeAssets={
  models:new Map(),
  scope:()=>({generation:String(editorDB.generation),revision:String(editorDB.revision)}),
  start(kind,bytes,name,options={}){
    const scope=this.scope(),job=NativeHost.call({op:'asset-begin',kind,name,bytes:EditorImages.base64(bytes),scope,...options});let done=false,timer,fail;
    const promise=new Promise((resolve,reject)=>{fail=error=>{if(done)return;done=true;clearTimeout(timer);reject(error);};
      const poll=()=>{if(done)return;try{const current=this.scope();if(current.generation!==scope.generation||current.revision!==scope.revision){NativeHost.call({op:'asset-cancel',id:job.id});throw Error('ASSET_IMPORT_STALE');}
        const result=NativeHost.call({op:'asset-poll',id:job.id,scope:current});if(result.pending){timer=setTimeout(poll,20);return;}done=true;if(result.model){this.models.clear();this.models.set(result.model.sourceSHA256,{id:job.id,model:result.model});}resolve(result);
      }catch(error){fail(error);}};timer=setTimeout(poll,0);
    });return {promise,cancel:()=>{if(done)return;NativeHost.call({op:'asset-cancel',id:job.id});fail(Error('ASSET_IMPORT_CANCELLED'));}};
  },
  pixels(frame){const binary=atob(frame.rgba),pixels=new Uint8ClampedArray(binary.length);for(let i=0;i<binary.length;i++)pixels[i]=binary.charCodeAt(i);return pixels;}
};
const sourceNativeEnvironmentImport=EditorHDRI.importAsync;
EditorHDRI.importAsync=async(bytes,name,check=()=>{})=>{check();const [native,asset]=await Promise.all([NativeAssets.start('environment',bytes,name).promise,sourceNativeEnvironmentImport(bytes,name,check)]);check();if(native.asset.metadata.sourceSHA256!==asset.metadata.sourceSHA256||native.asset.metadata.width!==asset.metadata.width||native.asset.metadata.height!==asset.metadata.height)throw Error('ENVIRONMENT_DECODER_MISMATCH');return asset;};
const sourceNativeFBXStart=FBXWorkerClient.start;
FBXWorkerClient.start=function(bytes,options={}){
  if(options.kind==='hdri')return sourceNativeFBXStart(bytes,options);
  const saved=bytes.slice(),native=NativeAssets.start('model',saved,options.name||'model.fbx'),source=sourceNativeFBXStart(bytes,options);
  // Source keeps the canonical Skin/Armature document; Native validates the same bytes and supplies GPU Preview.
  return {promise:Promise.all([source.promise,native.promise.catch(error=>({nativePreviewError:error.message}))]).then(([record])=>record),cancel(){native.cancel();source.cancel();}};
};
const sourceNativeRigFinder=FinderPreview.createGPU;
FinderPreview.createGPU=function(main,description){
  const project=description.project,owner=project?.sceneObjects.find(o=>o.components.some(c=>c.type==='Armature')),arm=owner?.components.find(c=>c.type==='Armature'),skeleton=project?.extensions.alkkagiEditor.rig?.skeletonAssets.find(s=>s.id===arm?.skeletonId);
  const candidate=skeleton?[...NativeAssets.models.values()].find(c=>c.model.rig&&c.model.rig.bones.length===skeleton.bones.length&&c.model.rig.bones.every(b=>skeleton.bones.filter(s=>s.name===b.name).length===1)):null;
  if(!candidate)return sourceNativeRigFinder(main,description);
  let pending=null,current=description;const context=main.contextGeneration,api={native:true,closed:false,animated:false,view:{},submissions:0,readbacks:0,bytes:0,cpuMs:0};
  const valid=()=>{if(api.closed||main.lost||main.contextGeneration!==context)throw Error('Stale Native Rig Preview');};
  Object.defineProperty(api,'pending',{get:()=>!!pending});api.update=next=>{valid();if(next.project!==current.project)return false;current=next;return true;};
  api.draw=(width,height,{camera}={})=>{valid();if(pending)return false;const deltas={};for(const bone of candidate.model.rig.bones){const source=skeleton.bones.find(s=>s.name===bone.name);if(arm.poseDeltas[source.id])deltas[bone.id]=arm.poseDeltas[source.id];}
    const frame=NativeHost.call({op:'rig-preview',id:candidate.id,deltas,width,height,yaw:camera?.yaw??.65,pitch:camera?.pitch??.35});pending={width,height,pixels:NativeAssets.pixels(frame)};api.view.nativePreviewBackend=frame.backend;api.submissions++;api.readbacks++;return true;};
  api.poll=()=>{valid();const result=pending;pending=null;return result;};api.dispose=()=>{api.closed=true;pending=null;if(main.finderPreviewGPU===api)main.finderPreviewGPU=null;};main.finderPreviewGPU=api;return api;
};
