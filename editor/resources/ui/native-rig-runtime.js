(function(root,factory){if(typeof module==='object'&&module.exports)module.exports=factory(require('../contracts/reference/core.js'),require('../contracts/rig/math.cjs'),require('../contracts/rig/deform.cjs'),require('./scene-project.js'),require('./scene-mesh.js'),require('../contracts/rig/reference.cjs'));else root.RigRuntime=factory(root.EditorContractCore,root.RigMath,root.RigDeform,root.SceneProject,root.SceneMesh,root.RigContract);})(typeof globalThis==='object'?globalThis:this,function(C,M,D,S,Mesh,Rig){
'use strict';
const cache=new WeakMap(),deformationCache=new WeakMap(),decodedCache=new WeakMap();
// Undo keeps source snapshots; only this bounded LRU owns reusable derived buffers.
const retained=new Map(),CACHE_BYTES=64*2**20,CACHE_ENTRIES=64;let retainedBytes=0;
function retain(value,bytes){const size=retained.get(value)??bytes;if(size===undefined)return;if(retained.delete(value))retainedBytes-=size;if(size<=CACHE_BYTES){retained.set(value,size);retainedBytes+=size;}while(retainedBytes>CACHE_BYTES||retained.size>CACHE_ENTRIES){const oldest=retained.keys().next().value;retainedBytes-=retained.get(oldest);retained.delete(oldest);}}
function cpuBytes(cpu){return (cpu.vertexBytes??cpu.data.byteLength)+cpu.indices.byteLength+cpu.wire.byteLength+cpu.drawBatches.length*128;}
const deformSources=new WeakMap();
function deform(cpu,asset,skin,palettes){
 let sources=deformSources.get(asset);if(!sources){sources=new WeakMap();deformSources.set(asset,sources);}
 const reusable=Object.isFrozen(asset)&&Object.isFrozen(skin);let source=reusable?sources.get(skin)?.deref():null;
 if(!source){
  if(!cpu.data.every(Number.isFinite))throw Error('RIG_RUNTIME_FLOAT32');
  const groups=[],byInfluence=new Map(),ids=new Uint32Array(asset.data.vertexCount);
  for(let v=0;v<ids.length;v++){
   const joints=skin.derivedJoints.slice(v*8,v*8+8),weights=skin.derivedWeights.slice(v*8,v*8+8),key=joints.join(',')+'|'+weights.join(',');
   if(weights.length!==8||weights.some(w=>!Number.isFinite(w)||w<0)||Math.abs(weights.reduce((a,b)=>a+b,0)-1)>1e-6)throw Error('RIG_DEFORM_WEIGHT');
   let id=byInfluence.get(key);if(id===undefined){id=groups.length;groups.push({joints,weights});byInfluence.set(key,id);}ids[v]=id;
  }
  for(const group of groups){group.normalMin=Infinity;group.tangentMin=Infinity;group.dotMax=0;}
  for(let v=0;v<ids.length;v++){const at=v*12,g=groups[ids[v]],nx=cpu.data[at+3],ny=cpu.data[at+4],nz=cpu.data[at+5],tx=cpu.data[at+8],ty=cpu.data[at+9],tz=cpu.data[at+10];g.normalMin=Math.min(g.normalMin,Math.hypot(nx,ny,nz));g.tangentMin=Math.min(g.tangentMin,Math.hypot(tx,ty,tz));g.dotMax=Math.max(g.dotMax,Math.abs(nx*tx+ny*ty+nz*tz));}
  source={groups,ids,cpu};if(reusable)sources.set(skin,new WeakRef(source));
 }
 if(reusable)retain(source,cpuBytes(cpu)+source.ids.byteLength+source.groups.length*256);
 const scratch=new Float64Array(32),checked=new Map();
 const frames=source.groups.map(({joints,weights})=>{
  const full=Array(16).fill(0),uploaded=Array(16).fill(0);
  for(let j=0;j<8;j++){const w=weights[j];if(!w)continue;let prepared=checked.get(joints[j]);if(!prepared){const matrix=palettes[joints[j]];if(!matrix)throw Error('RIG_DEFORM_JOINT');M.matrix(matrix);prepared={matrix,uploaded:matrix.map(Math.fround)};checked.set(joints[j],prepared);}for(let k=0;k<16;k++){full[k]+=prepared.matrix[k]*w;uploaded[k]=Math.fround(uploaded[k]+Math.fround(prepared.uploaded[k]*w));}}
  full[3]=full[7]=full[11]=0;full[15]=1;uploaded[3]=uploaded[7]=uploaded[11]=0;uploaded[15]=1;inverseAffine(uploaded,scratch);
  const det=full[0]*(full[5]*full[10]-full[9]*full[6])-full[4]*(full[1]*full[10]-full[9]*full[2])+full[8]*(full[1]*full[6]-full[5]*full[2]);
  return {full,inv:inverseAffine(full,scratch),parity:Math.sign(det)};
 });
 const bounds={min:[Infinity,Infinity,Infinity],max:[-Infinity,-Infinity,-Infinity]};
 const safety=source.groups.map((group,id)=>{
  const m=frames[id].full,inv=frames[id].inv,norm=Math.hypot(m[0],m[1],m[2],m[4],m[5],m[6],m[8],m[9],m[10]),inverseNorm=Math.hypot(inv[0],inv[1],inv[2],inv[4],inv[5],inv[6],inv[8],inv[9],inv[10]);
  const normalLower=group.normalMin/norm,tangentSquared=(group.tangentMin/inverseNorm)**2-(group.dotMax*norm/group.normalMin)**2;
  // Wide safety margin proves nondegenerate frames for ordinary inputs; extremes retain exact CPU validation.
  return norm<=1e10&&inverseNorm<=1e10&&norm*inverseNorm<=1e6&&normalLower>1e-8&&tangentSquared>1e-16;
 });
 const point=[0,0,0];
 const position=v=>{
  const group=source.groups[source.ids[v]],at=v*12,x=cpu.data[at],y=cpu.data[at+1],z=cpu.data[at+2];let px=0,py=0,pz=0;
  for(let j=0;j<8;j++){const w=group.weights[j];if(!w)continue;const m=palettes[group.joints[j]];px+=(m[0]*x+m[4]*y+m[8]*z+m[12])*w;py+=(m[1]*x+m[5]*y+m[9]*z+m[13])*w;pz+=(m[2]*x+m[6]*y+m[10]*z+m[14])*w;}
  if(!Number.isFinite(px)||!Number.isFinite(py)||!Number.isFinite(pz))throw Error('RIG_DEFORM_POSITION');
  if(!Number.isFinite(Math.fround(px))||!Number.isFinite(Math.fround(py))||!Number.isFinite(Math.fround(pz)))throw Error('RIG_RUNTIME_FLOAT32');
  point[0]=px;point[1]=py;point[2]=pz;return point;
 };
 const tangentFrame=v=>{
  const frame=frames[source.ids[v]],m=frame.full,inv=frame.inv,at=v*12,nx=cpu.data[at+3],ny=cpu.data[at+4],nz=cpu.data[at+5],tx=cpu.data[at+8],ty=cpu.data[at+9],tz=cpu.data[at+10];
  let a=inv[0]*nx+inv[1]*ny+inv[2]*nz,b=inv[4]*nx+inv[5]*ny+inv[6]*nz,c=inv[8]*nx+inv[9]*ny+inv[10]*nz;
  const nl=Math.hypot(a,b,c);if(!Number.isFinite(nl)||nl<1e-15)throw Error('RIG_DEFORM_FRAME');a/=nl;b/=nl;c/=nl;
  let u=m[0]*tx+m[4]*ty+m[8]*tz,w=m[1]*tx+m[5]*ty+m[9]*tz,q=m[2]*tx+m[6]*ty+m[10]*tz;const dot=u*a+w*b+q*c;u-=dot*a;w-=dot*b;q-=dot*c;
  const tl=Math.hypot(u,w,q);if(!Number.isFinite(tl)||tl<1e-15)throw Error('RIG_DEFORM_FRAME');return [a,b,c,u/tl,w/tl,q/tl,cpu.data[at+11]*frame.parity];
 };
 let exactFrameChecks=0;
 for(let v=0;v<source.ids.length;v++){
  const p=position(v);for(let k=0;k<3;k++){bounds.min[k]=Math.min(bounds.min[k],p[k]);bounds.max[k]=Math.max(bounds.max[k],p[k]);}
  if(!safety[source.ids[v]]){tangentFrame(v);exactFrameChecks++;}
 }
 let data=null;
 return {bounds,exactFrameChecks,get materialized(){return data!==null;},get data(){
  if(!data){const candidate=new Float32Array(cpu.data);for(let v=0;v<source.ids.length;v++){const p=position(v),f=tangentFrame(v),at=v*12;candidate.set(p,at);candidate.set(f.slice(0,3),at+3);candidate.set(f.slice(3),at+8);}if(!candidate.every(Number.isFinite))throw Error('RIG_RUNTIME_FLOAT32');data=candidate;}return data;
 }};
}
function inverseAffine(m,work){
 M.matrix(m);
 // Keep the reference's pivot/elimination order and condition guard; reuse its 4x8 workspace.
 for(let r=0;r<4;r++)for(let c=0;c<8;c++)work[r*8+c]=c<4?m[c*4+r]:+(c-4===r);
 const rows=[0,8,16,24];
 for(let c=0;c<4;c++){
  let pivot=c;for(let r=c+1;r<4;r++)if(Math.abs(work[rows[r]+c])>Math.abs(work[rows[pivot]+c]))pivot=r;
  if(work[rows[pivot]+c]===0)throw Error('RIG_SINGULAR');
  [rows[c],rows[pivot]]=[rows[pivot],rows[c]];const at=rows[c],d=work[at+c];
  for(let k=0;k<8;k++)work[at+k]/=d;
  for(let r=0;r<4;r++)if(r!==c){const atRow=rows[r],f=work[atRow+c];for(let k=0;k<8;k++)work[atRow+k]-=f*work[at+k];}
 }
 const out=Array(16);for(let i=0;i<16;i++)out[i]=work[rows[i%4]+4+Math.floor(i/4)];M.matrix(out);
 const norm=x=>Math.max(Math.abs(x[0])+Math.abs(x[4])+Math.abs(x[8]),Math.abs(x[1])+Math.abs(x[5])+Math.abs(x[9]),Math.abs(x[2])+Math.abs(x[6])+Math.abs(x[10]));
 const condition=norm(m)*norm(out);if(!Number.isFinite(condition)||condition>1e8)throw Error('RIG_CONDITION');return out;
}
function cacheStats(){return {entries:retained.size,bytes:retainedBytes,maxEntries:CACHE_ENTRIES,maxBytes:CACHE_BYTES};}
function relativeTransforms(objects,a,b){const path=id=>{const out=[];while(id){const o=objects.get(id);out.push(o);id=o.parentId;}return out;},left=path(a),right=path(b);while(left.length&&right.length&&left.at(-1).id===right.at(-1).id){left.pop();right.pop();}return [left.map(o=>o.transform),right.map(o=>o.transform)];}
function prepare(project,world=S.world(project)){
 const rig=project.extensions.alkkagiEditor.rig;if(!rig)return new Map();
 const geometry=new Map(project.assets.filter(a=>a.kind==='Mesh').map(a=>[a.id,a])),skins=new Map(rig.skinAssets.map(s=>[s.id,s])),skeletons=new Map(rig.skeletonAssets.map(s=>[s.id,s])),objects=new Map(project.sceneObjects.map(o=>[o.id,o])),result=new Map();
 let candidateBytes=0;for(const object of project.sceneObjects){const component=object.components.find(c=>c.type==='Skin');if(!component)continue;const candidateSkins=Object.values(component.lodBindings||{}).filter(Boolean).map(b=>skins.get(b.skinId));if(!candidateSkins.length)candidateSkins.push(skins.get(component.skinId));for(const skin of candidateSkins){const asset=skin&&geometry.get(skin.geometryId);if(!asset)throw Error('RIG_RUNTIME_BINDING');candidateBytes+=asset.data.vertexCount*144+asset.data.indexBuffer.count*16;if(candidateBytes>256*2**20)throw Error('RIG_RUNTIME_DECODED_BUDGET');}}const values=cache.get(project)||new Map();cache.set(project,values);const ownerPalettes=new Map();
 for(const object of project.sceneObjects){const component=object.components.find(c=>c.type==='Skin');if(!component)continue;
  const owner=objects.get(component.ownerObjectId),arm=owner?.components.find(c=>c.id===component.ownerArmatureComponentId&&c.type==='Armature'),skeleton=arm&&skeletons.get(arm.skeletonId);if(!arm||!skeleton)throw Error('RIG_RUNTIME_OWNER');
  const key=C.canonical([component,arm,skeleton.payloadSHA256,Array.from(world.get(owner.id).matrix),Array.from(world.get(object.id).matrix)]),previous=values.get(object.id)?.deref();if(previous?.key===key){result.set(object.id,previous);continue;}
  let globals=ownerPalettes.get(owner.id);if(!globals){const hierarchy=M.hierarchy(skeleton.bones,arm.poseDeltas),offset=M.multiply(Array.from(world.get(owner.id).matrix),M.inverse(arm.ownerBindGlobal));globals=skeleton.bones.map(b=>M.multiply(offset,hierarchy.get(b.id)));ownerPalettes.set(owner.id,globals);}
  const renderer=object.components.find(c=>c.type==='MeshRenderer'),meshWorld=Array.from(S.componentEntry(world.get(object.id),renderer).matrix),bindings=component.lodBindings||{High:{geometryId:renderer.meshId,skinId:component.skinId}},levels={},bounds={min:[Infinity,Infinity,Infinity],max:[-Infinity,-Infinity,-Infinity]};
  for(const [tier,binding]of Object.entries(bindings)){if(!binding)continue;const skin=skins.get(binding.skinId),asset=geometry.get(binding.geometryId);if(!skin||!asset)throw Error('RIG_RUNTIME_BINDING');
   let stored=deformationCache.get(asset);if(!stored){stored={instances:new WeakMap(),last:null};deformationCache.set(asset,stored);}const deformationKey=C.canonical([skin.payloadSHA256,skeleton.payloadSHA256,arm.ownerBindGlobal,arm.poseDeltas,relativeTransforms(objects,owner.id,object.id)]),instance=stored.instances.get(component)?.deref(),cached=instance?.key===deformationKey?instance:stored.last?.deref();
   if(cached?.key===deformationKey){retain(cached,cached.bytes);stored.instances.set(component,new WeakRef(cached));const worldBounds=S.bounds({matrix:meshWorld},cached.localBounds);for(let k=0;k<3;k++){bounds.min[k]=Math.min(bounds.min[k],worldBounds.min[k]);bounds.max[k]=Math.max(bounds.max[k],worldBounds.max[k]);}levels[tier]={...cached.level,tier,asset,skin,meshWorld,worldBounds};continue;}
   const palettes=skeleton.bones.map((b,i)=>M.palette(meshWorld,globals[i],b.bindGlobal,skin.meshBindGlobal));for(const palette of palettes)M.inverse(palette.map(Math.fround));let cpu=Object.isFrozen(asset)?decodedCache.get(asset)?.deref():null;if(!cpu){cpu=Mesh.decode(asset.data);if(Object.isFrozen(asset))decodedCache.set(asset,new WeakRef(cpu));}if(Object.isFrozen(asset))retain(cpu,cpuBytes(cpu));const deformed=deform(cpu,asset,skin,palettes),lazyCPU={...cpu,vertexBytes:cpu.data.byteLength};Object.defineProperty(lazyCPU,'data',{enumerable:true,get:()=>deformed.data});

   const worldBounds=S.bounds({matrix:meshWorld},deformed.bounds);for(let k=0;k<3;k++){bounds.min[k]=Math.min(bounds.min[k],worldBounds.min[k]);bounds.max[k]=Math.max(bounds.max[k],worldBounds.max[k]);}
   levels[tier]={tier,asset,skin,palettes,meshWorld,cpu:lazyCPU,localBounds:deformed.bounds,worldBounds};
   // A common ancestor's SRT changes world bounds, not the local skin deformation.
   const record={key:deformationKey,localBounds:deformed.bounds,level:{palettes,cpu:levels[tier].cpu,localBounds:deformed.bounds},bytes:cpuBytes(levels[tier].cpu)+deformationKey.length*2+palettes.length*16*8+256};retain(record,record.bytes);stored.last=new WeakRef(record);stored.instances.set(component,stored.last);
  }
  const value={objectId:object.id,ownerId:owner.id,key,levels,bounds,resolve(tier){return Rig.lod(levels,tier,()=>true).binding;}};values.set(object.id,new WeakRef(value));result.set(object.id,value);
 }
 for(const id of values.keys())if(!result.has(id))values.delete(id);return result;
}
return {prepare,cacheStats};
});

/* @export-end */
