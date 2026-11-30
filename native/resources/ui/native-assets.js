'use strict';
const NativeAssets={
  models:new Map(),jobs:new Set(),epoch:0,
  reset(){this.epoch++;for(const job of [...this.jobs])job.cancel();this.models.clear();this.previewError='';NativeHost.call({op:'asset-reset'});},
  scope:()=>({generation:String(editorDB.generation),revision:String(editorDB.revision)}),
  start(kind,bytes,name,options={}){
    const {flexibleRevision=false,...importOptions}=options,epoch=this.epoch;
    const scope=this.scope(),job=NativeHost.call({op:'asset-begin',kind,name,...(bytes?{bytes:EditorImages.base64(bytes)}:{}),scope,...importOptions});let done=false,timer,fail,handle;
    const finish=()=>{clearTimeout(timer);this.jobs.delete(handle);};
    const promise=new Promise((resolve,reject)=>{fail=error=>{if(done)return;done=true;clearTimeout(timer);reject(error);};
      const poll=()=>{if(done)return;try{const current=this.scope();if(epoch!==this.epoch||current.generation!==scope.generation||!flexibleRevision&&current.revision!==scope.revision){NativeHost.call({op:'asset-cancel',id:job.id});throw Error('ASSET_IMPORT_STALE');}
        const result=NativeHost.call({op:'asset-poll',id:job.id,scope});if(result.pending){timer=setTimeout(poll,20);return;}done=true;finish();if(result.model){this.models.clear();this.models.set(result.model.sourceSHA256,{id:job.id,model:result.model,epoch});}resolve(result);
      }catch(error){finish();fail(error);}};timer=setTimeout(poll,0);
    });handle={promise,cancel:()=>{if(done)return;try{NativeHost.call({op:'asset-cancel',id:job.id});}catch{}finally{finish();fail(Error('ASSET_IMPORT_CANCELLED'));}}};this.jobs.add(handle);return handle;
  },
  async warmEnvironment(project,check=()=>{}){
    let asset=null;
    for(const e of SceneProject.world(project).values())if(e.active&&e.visible&&e.collectionVisible!==false)for(const c of e.object.components)if(c.type==='Skybox')asset=project.assets.find(a=>a.id===c.environmentId);
    if(!asset)return;check();const hash=asset.metadata.sourceSHA256,epoch=this.epoch;
    if(NativeHost.call({op:'environment-ready',hash}).ready)return;
    for(const job of [...this.jobs])if(job.optional)job.cancel();
    for(let attempt=0;;attempt++){
      check();if(epoch!==this.epoch)throw Error('ASSET_IMPORT_STALE');
      try{const result=await this.start('environment',null,asset.metadata.sourceLabel,{asset,flexibleRevision:true}).promise;
        check();if(epoch!==this.epoch||result.asset.metadata.sourceSHA256!==hash)throw Error('ASSET_IMPORT_STALE');return;
      }catch(error){if(error.message!=='ASSET_IMPORT_BUSY'||attempt>=100)throw error;await new Promise(resolve=>setTimeout(resolve,20));}
    }
  },
  pixels(frame){return NativePixels.read(frame);}
};
const sourceNativeEnvironmentWarm=EditorHDRI.warm;
EditorHDRI.warm=async function(project,check=()=>{},options={}){await sourceNativeEnvironmentWarm(project,check,options);await NativeAssets.warmEnvironment(project,check);};
const sourceNativeEnvironmentImport=EditorHDRI.importAsync;
EditorHDRI.importAsync=async(bytes,name,check=()=>{})=>{
  check();const epoch=NativeAssets.epoch,optional=[...NativeAssets.jobs].filter(job=>job.optional),nativeBytes=optional.length?bytes.slice():bytes;for(const job of optional)job.cancel();
  const prepare=async()=>{
    for(let attempt=0;;attempt++){
      check();if(epoch!==NativeAssets.epoch)throw Error('ASSET_IMPORT_STALE');
      try{return await NativeAssets.start('environment',nativeBytes,name).promise;}
      catch(error){if(!optional.length||error.message!=='ASSET_IMPORT_BUSY'||attempt>=100)throw error;await new Promise(resolve=>setTimeout(resolve,20));}
    }
  };
  const [native,asset]=await Promise.all([prepare(),sourceNativeEnvironmentImport(bytes,name,check)]);check();if(epoch!==NativeAssets.epoch)throw Error('ASSET_IMPORT_STALE');
  if(native.asset.metadata.sourceSHA256!==asset.metadata.sourceSHA256||native.asset.metadata.width!==asset.metadata.width||native.asset.metadata.height!==asset.metadata.height)throw Error('ENVIRONMENT_DECODER_MISMATCH');return asset;
};
const sourceNativeFBXStart=FBXWorkerClient.start;
FBXWorkerClient.start=function(bytes,options={}){
  if(options.kind==='hdri')return sourceNativeFBXStart(bytes,options);
  const saved=bytes.slice(),epoch=NativeAssets.epoch,source=sourceNativeFBXStart(bytes,options);let native,cancelled=false;
  // Source owns import completion. Optional Native preparation must not delay or reject it.
  try{native=NativeAssets.start('model',saved,options.name||'model.fbx',{flexibleRevision:true});native.optional=true;}catch(error){NativeAssets.previewError=error.message;}
  const prepared=native?native.promise.catch(error=>{if(epoch===NativeAssets.epoch)NativeAssets.previewError=error.message;return null;}):Promise.resolve(null);
  return {promise:source.promise.then(record=>{
    prepared.then(result=>{
      if(!result||cancelled||epoch!==NativeAssets.epoch||result.model.sourceSHA256!==record.sourceSHA256)return;
      const candidate=NativeAssets.models.get(record.sourceSHA256);if(candidate?.id!==result.id)return;
      candidate.proof={skeletons:new Map((record.rig?.skeletonAssets||[]).map(s=>[s.id,s.payloadSHA256])),
        skins:new Map((record.rig?.skinAssets||[]).map(s=>[s.id,s.payloadSHA256])),
        meshes:new Map(record.assets.filter(a=>a.kind==='Mesh').map(a=>[a.id,a.metadata.payloadSHA256]))};
    }).catch(error=>{if(epoch===NativeAssets.epoch)NativeAssets.previewError=error.message;});return record;
  },error=>{native?.cancel();throw error;}),cancel(){cancelled=true;native?.cancel();source.cancel();}};
};
function nativeRigSelection(description){
  const project=description.project;if(description.kind!=='scene'||!project)return null;
  const owners=project.sceneObjects.filter(o=>o.components.some(c=>c.type==='Armature'));if(owners.length!==1)return null;
  if(project.sceneObjects.some(o=>o.components.some(c=>!['MeshRenderer','Skin','Armature'].includes(c.type))))return null;
  const owner=owners[0],arm=owner.components.find(c=>c.type==='Armature'),rig=project.extensions?.alkkagiEditor.rig;
  const skeleton=rig?.skeletonAssets.find(s=>s.id===arm.skeletonId),candidate=NativeAssets.models.get(skeleton?.sourceSHA256),proof=candidate?.proof;
  if(!proof||candidate.epoch!==NativeAssets.epoch||!candidate.model.rig||proof.skeletons.get(skeleton.id)!==skeleton.payloadSHA256)return null;
  // The Native import is one aggregate. A subset, edited geometry or additional scene items use Web Preview.
  const objects=project.sceneObjects.filter(o=>o.components.some(c=>c.type==='MeshRenderer'));
  if(objects.length!==1||proof.meshes.size!==1||objects.some(o=>o.components.some(c=>!['MeshRenderer','Skin','Armature'].includes(c.type))))return null;
  const object=objects[0],skinComponent=object.components.find(c=>c.type==='Skin'),skin=rig.skinAssets.find(s=>s.id===skinComponent?.skinId),mesh=object.components.find(c=>c.type==='MeshRenderer');
  const asset=project.assets.find(a=>a.id===mesh.meshId);
  if(!skin||skinComponent.ownerObjectId!==owner.id||skin.skeletonId!==skeleton.id||skinComponent.skinRevision!==skin.revision||
     proof.skins.get(skin.id)!==skin.payloadSHA256||skin.geometryId!==mesh.meshId||proof.meshes.get(mesh.meshId)!==asset?.metadata.payloadSHA256)return null;
  const close=(a,b)=>a?.length===b?.length&&a.every((v,i)=>Number.isFinite(v)&&Number.isFinite(b[i])&&Math.abs(v-b[i])<=1e-5+1e-6*Math.max(Math.abs(v),Math.abs(b[i])));
  const bones=candidate.model.rig.bones,byName=new Map(skeleton.bones.map(b=>[b.name,b]));
  if(bones.length!==skeleton.bones.length||byName.size!==bones.length||new Set(bones.map(b=>b.name)).size!==bones.length)return null;
  for(const bone of bones){const source=byName.get(bone.name),parent=bone.parent<0?null:byName.get(bones[bone.parent]?.name)?.id;
    if(!source||parent!==source.parentId||!close(bone.bindLocal,source.restLocal)||!close(Render3D.inverse(bone.inverseBind),source.bindGlobal))return null;}
  const world=SceneProject.world(project),entry=world.get(object.id),ownerEntry=world.get(owner.id);
  if(!entry?.active||!entry.visible||!ownerEntry?.active)return null;
  if(mesh.transform&&!close(SceneProject.componentEntry(entry,mesh).matrix,entry.matrix))return null;
  const model=Array.from(Render3D.multiply(ownerEntry.matrix,Render3D.inverse(arm.ownerBindGlobal)));
  const materials=asset.data.slots.map(slot=>EditorMaterials.material(project,mesh.materialAssignments[slot.id]||project.engineSettings.defaultMaterialRef));
  if(materials.length!==candidate.model.materials.length||materials.length>64||materials.some(m=>!NativePreview.supported(m)||m.masterId==='MM_Unlit'&&m.bundle.renderSettings.mode!=='Opaque'))return null;
  return {candidate,arm,skeleton,byName,model,materials};
}
const sourceNativeRigFinder=FinderPreview.createGPU;
FinderPreview.createGPU=function(main,description){
  let selection;try{selection=nativeRigSelection(description);}catch{}
  if(!selection)return sourceNativeRigFinder(main,description);
  const {candidate,arm,byName,model,materials}=selection,images=new Map();let encoded;
  try{encoded=materials.map(m=>{const value=NativeSceneStart.material(m,description.project.assets);for(const image of value.images)images.set(image.id,image);return value.row;});}catch{return sourceNativeRigFinder(main,description);}
  let pending=null,current=description,fallback=null;const context=main.contextGeneration,owner=++NativePreview.owner,api={native:true,closed:false,animated:false,view:{},submissions:0,readbacks:0,cpuMs:0};
  const release=()=>{try{NativeHost.call({op:'preview-close',owner});}catch{}};
  const web=()=>{pending=null;release();fallback??=sourceNativeRigFinder(main,current);api.native=false;api.view=fallback.view;main.finderPreviewGPU=api;return fallback;};
  const valid=()=>{if(api.closed||main.lost||main.contextGeneration!==context)throw Error('Stale Native Rig Preview');};
  Object.defineProperties(api,{pending:{get:()=>fallback?fallback.pending:!!pending},bytes:{get:()=>fallback?.bytes||0},animated:{get:()=>fallback?.animated||false}});
  api.update=next=>{valid();if(fallback)return fallback.update(next);if(next.project!==current.project)return false;current=next;return true;};
  api.draw=(width,height,options={})=>{valid();if(fallback)return fallback.draw(width,height,options);if(pending)return false;
    try{
      if(candidate.epoch!==NativeAssets.epoch)throw Error('Stale Native Rig asset');
      const deltas={};for(const bone of candidate.model.rig.bones){const source=byName.get(bone.name);if(arm.poseDeltas[source.id])deltas[bone.id]=Array.from(RigMath.trs(arm.poseDeltas[source.id]));}
      const camera=options.camera||current.camera||{};
      const start=performance.now(),frame=NativeHost.call({op:'rig-preview',id:candidate.id,owner,sourceSHA256:candidate.model.sourceSHA256,deltas,width,height,modelMatrix:model,
        yaw:camera.yaw??.65,pitch:camera.pitch??.35,distance:camera.distance,target:camera.target,near:camera.near,far:camera.far,fov:camera.fov,
        background:options.background||'#c8c8c8',materials:encoded,images:[...images.values()]});
      pending={width,height,pixels:NativeAssets.pixels(frame)};api.cpuMs=performance.now()-start;api.timings={rpcAndCopy:api.cpuMs,gpuComplete:null};api.view.nativePreviewBackend=frame.backend;api.submissions++;api.readbacks++;return true;
    }catch(error){api.view.nativePreviewError=error.message;return web().draw(width,height,options);}
  };
  api.poll=()=>{valid();if(fallback)return fallback.poll();const result=pending;pending=null;return result;};
  api.dispose=()=>{if(api.closed)return;api.closed=true;fallback?.dispose();release();pending=null;if(main.finderPreviewGPU===api)main.finderPreviewGPU=null;};main.finderPreviewGPU=api;return api;
};
