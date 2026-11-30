(function(root,factory){if(typeof module==='object'&&module.exports)module.exports=factory(require('../reference/core.js'),require('./store.cjs'),require('./math.cjs'),require('../../src/finder-project.js'),require('../../src/scene-project.js'),require('./reference.cjs'));else root.RigProject=factory(root.EditorContractCore,root.RigStore,root.RigMath,root.FinderProject,root.SceneProject,root.RigContract);})(typeof globalThis==='object'?globalThis:this,function(CDependency,StoreDependency,MDependency,FinderDependency,S,instances){
'use strict';
const C=CDependency,Store=StoreDependency,M=MDependency,Finder=FinderDependency;
const PROFILE='alkkagi-editor-rig-v1',fail=code=>{throw new Error('RIG_PROJECT_'+code);};
function freezeCandidate(value){
 if(!value||typeof value!=='object'||C.deepImmutable(value))return value;
 for(const child of Object.values(value))freezeCandidate(child);
 return Object.freeze(value);
}
function copyRig(rig){
 return C.deepImmutable(rig)?{...rig,requiredCapabilities:rig.requiredCapabilities.slice(),skeletonAssets:rig.skeletonAssets.slice(),skinAssets:rig.skinAssets.slice()}:C.clone(rig);
}
function copyProject(p){
 if(C.deepImmutable(p))return {...p,assets:p.assets.slice(),masterMaterials:p.masterMaterials.slice(),materialInstances:p.materialInstances.slice(),sceneObjects:p.sceneObjects.slice(),extensions:{...p.extensions,alkkagiEditor:{...p.extensions.alkkagiEditor}}};
 const next=C.clone({...p,assets:[],masterMaterials:[],materialInstances:[]});
 for(const key of ['assets','masterMaterials','materialInstances'])next[key]=p[key].map(value=>C.deepImmutable(value)?value:C.clone(value));
 return next;
}
function contents(p){const f=p.extensions.alkkagiEditor.finder;return [p,...(f?.levels||[]).flatMap(l=>[l.savedContent,l.initialContent].filter(Boolean)),...(f?.gamePin?[f.gamePin.content]:[])];}
const staticCopies=new WeakMap();
function staticCopy(value,build){
 if(!C.deepImmutable(value))return build(value);
 if(staticCopies.has(value))return staticCopies.get(value);
 const result=build(value),freeze=v=>{if(v&&typeof v==='object'&&!Object.isFrozen(v)){for(const child of Object.values(v))freeze(child);Object.freeze(v);}return v;};
 staticCopies.set(value,freeze(result));return result;
}
function staticObjects(objects){return staticCopy(objects,items=>items.map(o=>staticCopy(o,v=>v.components.some(c=>['Armature','Skin'].includes(c.type))?{...v,components:v.components.filter(c=>!['Armature','Skin'].includes(c.type))}:v)));}
function staticContent(content){return content?staticCopy(content,c=>({...c,sceneObjects:staticObjects(c.sceneObjects)})):content;}
function staticProject(p){return staticCopy(p,value=>{
 const {rig:removedRig,...extension}=value.extensions.alkkagiEditor;
 const projected={...value,sceneObjects:staticObjects(value.sceneObjects),schemaVersion:2,extensions:{...value.extensions,alkkagiEditor:{...extension,version:2,profile:'alkkagi-editor-enhanced-v1'}}};
 if(extension.finder)projected.extensions.alkkagiEditor.finder=staticCopy(extension.finder,f=>({...f,
  levels:staticCopy(f.levels,levels=>levels.map(l=>staticCopy(l,v=>({...v,...(v.savedContent?{savedContent:staticContent(v.savedContent)}:{}),...(v.initialContent?{initialContent:staticContent(v.initialContent)}:{})})))),
  entries:staticCopy(f.entries,entries=>entries.map(e=>staticCopy(e,v=>({...v,models:v.models.map(m=>({...m,object:staticObjects([m.object])[0]}))})))),
  ...(f.gamePin?{gamePin:staticCopy(f.gamePin,v=>({...v,content:staticContent(v.content)}))}:{})
 }));return projected;
});}
function validate(p,baseValidate){
 if(p.schemaVersion!==3||p.extensions?.alkkagiEditor?.version!==3||p.extensions.alkkagiEditor.profile!==PROFILE)fail('VERSION');
 const rig=p.extensions.alkkagiEditor.rig,store=Store.validate(rig,p.assets),all=contents(p),f=p.extensions.alkkagiEditor.finder;
 const entries=[...(f?.entries||[]).map(e=>({id:e.id,models:e.models})),...all.map((c,i)=>({id:'content_'+i,models:c.sceneObjects.map(object=>({id:object.id,object}))}))];
 for(const entry of entries){if(!entry.models.length)continue;Store.components(entry,rig,store);
  const objects=new Map(entry.models.map(m=>[m.id,m.object])),armatures=entry.models.filter(m=>m.object.components.some(c=>c.type==='Armature'));if(armatures.length>256)fail('INSTANCE_LIMIT');
  for(const m of entry.models){if(!m.object.components.some(c=>c.type==='Skin'||c.type==='Armature'))continue;
   let at=m.object;while(at){if(at.components.some(c=>['BoxCollider','CapsuleCollider','StaticTriangleCollider','PlayerController','Collectible'].includes(c.type)))fail('GAMEPLAY_COMPONENT');at=objects.get(at.parentId);}
   const mesh=m.object.components.find(c=>c.type==='MeshRenderer');if(mesh?.transform)fail('MESH_COMPONENT_TRANSFORM');
   for(const ref of Object.values(mesh?.materialAssignments||{})){const material=C.resolveMaterial(p,ref),master=p.masterMaterials.find(x=>x.id===material.masterId);if(master?.committedBundle?.sourceKind==='Code'&&master.committedBundle.abiVersion!=='legacy-surface-1')fail('CUSTOM_VERTEX_UNSUPPORTED');}
  }
 }
 // Validate every original static field through the established v2 reader, without dropping unknown fields.
 baseValidate(staticProject(p));
 // Game pin/bridge cannot turn a Rig into static geometry by omitting its Skin component.
 const rigMeshes=new Set(rig.skinAssets.map(s=>s.geometryId));
 for(const c of all){const bridge=c.bridge||(c===p?p.extensions.alkkagiEditor.enhanced?.bridge:null),roots=bridge?.rootIds||[],objects=new Map(c.sceneObjects.map(o=>[o.id,o]));
  for(const o of c.sceneObjects){let at=o;while(at){if(roots.includes(at.id)&&o.components.some(v=>v.type==='Skin'||v.type==='Armature'||rigMeshes.has(v.meshId)))fail('GAME_BRIDGE_RIG');at=objects.get(at.parentId);}}
  for(const id of Object.values(bridge?.objectLODs||{}).flatMap(v=>Object.values(v)))if(rigMeshes.has(id))fail('GAME_LOD_RIG');
 }
 for(const visual of p.extensions.alkkagiEditor.enhanced?.visuals||[])if(Object.values(visual.lodMeshes||{}).some(id=>rigMeshes.has(id)))fail('GAME_VISUAL_RIG');
 if(f?.gamePin?.content.sceneObjects.some(o=>o.components.some(c=>['Armature','Skin'].includes(c.type))))fail('GAME_PIN_RIG');
 return store;
}
function migrate(p,{confirm=false}={}){
 if(p.schemaVersion===3)return C.clone(p);if(p.schemaVersion!==2)fail('MIGRATE_V2_FIRST');if(!confirm)fail('MIGRATION_CONFIRM');
 const next=copyProject(p);next.schemaVersion=3;Object.assign(next.extensions.alkkagiEditor,{profile:PROFILE,version:3,rig:{version:1,requiredCapabilities:['rig-v1'],skeletonAssets:[],skinAssets:[]}});return next;
}
function pose(p,{ownerId,componentId,boneId,delta},validateCandidate){
 const owner=p.sceneObjects.find(o=>o.id===ownerId),arm=owner?.components.find(c=>c.id===componentId&&c.type==='Armature');if(!arm)fail('POSE_OWNER');
 const skeleton=p.extensions.alkkagiEditor.rig.skeletonAssets.find(s=>s.id===arm.skeletonId);if(!skeleton?.bones.some(b=>b.id===boneId))fail('POSE_BONE');M.uniform(M.trs(delta));
 if(C.canonical(arm.poseDeltas[boneId]||{position:[0,0,0],rotation:[0,0,0],scale:[1,1,1]})===C.canonical(delta))return p;
 const poseRevision=arm.poseRevision+1;if(!Number.isSafeInteger(poseRevision))fail('POSE_REVISION');
 const changed={...arm,poseDeltas:{...C.clone(arm.poseDeltas),[boneId]:C.clone(delta)},poseRevision},object={...owner,components:owner.components.map(c=>c===arm?changed:c)},candidate={...p,sceneObjects:p.sceneObjects.map(o=>o===owner?object:o)};
 if(C.deepImmutable(p))freezeCandidate(candidate);
 validateCandidate(candidate);return candidate;
}
function importCandidate(p,command){
 const base=p.schemaVersion===3?copyProject(p):migrate(p,{confirm:command.confirmMigration===true});
 const candidate={...base,assets:base.assets.slice(),sceneObjects:base.sceneObjects.slice(),masterMaterials:base.masterMaterials.slice(),materialInstances:base.materialInstances.slice(),extensions:{...base.extensions,alkkagiEditor:{...base.extensions.alkkagiEditor,rig:copyRig(base.extensions.alkkagiEditor.rig)}}},rig=candidate.extensions.alkkagiEditor.rig;
 if(!command.rig||!Array.isArray(command.assets)||!Array.isArray(command.objects))fail('IMPORT_SHAPE');
 for(const key of ['skeletonAssets','skinAssets'])for(const row of command.rig[key]){
  const old=rig[key].find(r=>r.id===row.id);if(old&&C.canonical(old)!==C.canonical(row))fail('IMPORT_ASSET_COLLISION');if(!old)rig[key].push(C.clone(row));
 }
 for(const cap of command.rig.requiredCapabilities)if(!rig.requiredCapabilities.includes(cap))rig.requiredCapabilities.push(cap);
 for(const asset of command.assets){const old=candidate.assets.find(a=>a.id===asset.id);if(old&&C.canonical(old)!==C.canonical(asset))fail('IMPORT_GEOMETRY_COLLISION');if(!old)candidate.assets.push(C.clone(asset));}
 for(const [key,rows]of [['masterMaterials',command.masters||[]],['materialInstances',command.instances||[]]])for(const row of rows){if(candidate[key].some(v=>v.id===row.id))fail('IMPORT_MATERIAL_COLLISION');candidate[key].push(C.clone(row));}
 if(!Object.keys(candidate.gameSettings).length)candidate.gameSettings=S.settings();
 const ids=new Set(candidate.sceneObjects.map(o=>o.id));for(const object of command.objects){if(ids.has(object.id))fail('IMPORT_OBJECT_COLLISION');ids.add(object.id);candidate.sceneObjects.push(C.clone(object));}if(C.deepImmutable(p))freezeCandidate(candidate);
 return candidate;
}
function place(p,c){
 const entry=Finder.data(p)?.entries.find(e=>e.id===c.id);if(!entry)fail('ENTRY_REFERENCE');
 if(!Array.isArray(c.position)||c.position.length!==3||c.position.some(n=>!Number.isFinite(n)||Math.abs(n)>1e9))fail('DROP_POSITION');
 let selected=entry.models;
 const byId=new Map(entry.models.map(m=>[m.id,m.object]));
 if(c.modelId){const object=byId.get(c.modelId);if(!object)fail('MODEL_REFERENCE');const skin=object.components.find(v=>v.type==='Skin'),owner=skin?skin.ownerObjectId:object.components.some(v=>v.type==='Armature')?object.id:null;
  if(!owner)fail('WHOLE_RIG_REQUIRED');selected=entry.models.filter(m=>{let at=m.object;while(at){if(at.id===owner)return true;at=byId.get(at.parentId);}return false;});
  if(selected.filter(m=>m.object.components.some(v=>v.type==='Armature')).length!==1)fail('MULTIPLE_RIG_PARTIAL');
 }
 const templateWorld=S.world({...p,sceneObjects:entry.models.map(m=>m.object),extensions:{...p.extensions,alkkagiEditor:{...p.extensions.alkkagiEditor,sceneCollections:[]}}}),selectedIds=new Set(selected.map(m=>m.id));
 const models=selected.map(m=>{const object=C.clone(m.object);if(object.parentId&&!selectedIds.has(object.parentId)){object.transform=S.decompose(templateWorld.get(m.id).matrix);object.parentId=null;}return {id:m.id,object};});
 const bounds=[];for(const m of selected)for(const mesh of m.object.components.filter(v=>v.type==='MeshRenderer')){const asset=p.assets.find(a=>a.id===mesh.meshId);if(!asset)fail('GEOMETRY_REFERENCE');bounds.push(S.bounds(S.componentEntry(templateWorld.get(m.id),mesh),asset.data.bounds));}
 if(!bounds.length)fail('PLACEMENT_BOUNDS');const pivot=[0,1,2].map(k=>(Math.min(...bounds.map(b=>b.min[k]))+Math.max(...bounds.map(b=>b.max[k])))/2);
 const candidate=instances.instantiateReferences({id:entry.id,models},p.sceneObjects);
 for(const object of candidate.objects)if(object.parentId===null)object.transform.position=object.transform.position.map((n,k)=>n+c.position[k]-pivot[k]);
 const objects=S.nameNewObjects(candidate.objects,new Set(p.sceneObjects.map(o=>o.name))),next={...p,sceneObjects:[...p.sceneObjects,...objects],gameSettings:Object.keys(p.gameSettings).length?p.gameSettings:S.settings(),extensions:C.deepImmutable(p)?{...p.extensions,alkkagiEditor:{...p.extensions.alkkagiEditor,finder:{...p.extensions.alkkagiEditor.finder,placements:p.extensions.alkkagiEditor.finder.placements.slice()}}}:C.clone(p.extensions)};
 next.extensions.alkkagiEditor.finder.placements.push(...candidate.placements);return next;
}
function lod(p,{objectId,tier,skinId,remove=false},validateCandidate){
 if(!remove&&!['High','Medium','Low'].includes(tier))fail('LOD_TIER');const candidate=C.clone(p),object=candidate.sceneObjects.find(o=>o.id===objectId),component=object?.components.find(c=>c.type==='Skin'),renderer=object?.components.find(c=>c.type==='MeshRenderer'),rig=candidate.extensions.alkkagiEditor.rig;
 if(!component||!renderer)fail('LOD_OBJECT');if(remove){if(component.lodBindings?.Medium||component.lodBindings?.Low)fail('LOD_CLEAR_TIERS_FIRST');delete component.lodBindings;if(!contents(candidate).some(c=>c.sceneObjects.some(o=>o.components.some(v=>v.type==='Skin'&&v.lodBindings)))&&!candidate.extensions.alkkagiEditor.finder?.entries.some(e=>e.models.some(m=>m.object.components.some(v=>v.type==='Skin'&&v.lodBindings))))rig.requiredCapabilities=rig.requiredCapabilities.filter(c=>c!=='rig-lod-v1');validateCandidate(candidate);return candidate;}const current=rig.skinAssets.find(s=>s.id===component.skinId),toBinding=s=>({geometryId:s.geometryId,geometryPayloadSHA256:s.geometryPayloadSHA256,skinId:s.id,skinRevision:s.revision,skeletonId:s.skeletonId,skeletonRevision:s.skeletonRevision});
 component.lodBindings??={High:toBinding(current),Medium:null,Low:null};
 if(!skinId){if(tier==='High')fail('LOD_HIGH_REQUIRED');component.lodBindings[tier]=null;}else{const skin=rig.skinAssets.find(s=>s.id===skinId);if(!skin)fail('LOD_SKIN');component.lodBindings[tier]=toBinding(skin);if(tier==='High'){component.skinId=skin.id;component.skinRevision=skin.revision;renderer.meshId=skin.geometryId;}}
 if(!rig.requiredCapabilities.includes('rig-lod-v1'))rig.requiredCapabilities.push('rig-lod-v1');validateCandidate(candidate);return candidate;
}
function detach(p,{objectId,componentType,confirm=false},validateCandidate){
 if(!confirm)fail('DETACH_CONFIRM');if(!['Armature','Skin'].includes(componentType))fail('DETACH_TYPE');
 const candidate=C.clone(p),object=candidate.sceneObjects.find(o=>o.id===objectId);if(!object?.components.some(c=>c.type===componentType))fail('DETACH_OBJECT');
 if(componentType==='Armature'&&candidate.sceneObjects.some(o=>o.components.some(c=>c.type==='Skin'&&c.ownerObjectId===objectId)))fail('ARMATURE_IN_USE');
 object.components=object.components.filter(c=>c.type!==componentType);validateCandidate(candidate);return candidate;
}
function guardScene(p,c){
 if(c.action==='paste'&&Array.isArray(c.objects)){const selected=new Set(c.ids||[]),map=new Map(c.objects.map(o=>[o.id,o]));for(const id of selected){const object=map.get(id);if(!object?.components.some(v=>v.type==='Skin'||v.type==='Armature'))continue;const skin=object.components.find(v=>v.type==='Skin');if(skin&&!selected.has(skin.ownerObjectId))fail('WHOLE_RIG_REQUIRED');}}
 const owners=p.sceneObjects.filter(o=>o.components.some(v=>v.type==='Armature')),objects=new Map(p.sceneObjects.map(o=>[o.id,o]));
 if(!owners.length)return;
 const rigOwner=o=>{if(!o?.components.some(v=>v.type==='Skin'||v.type==='Armature'))return null;let at=o;while(at){if(at.components.some(v=>v.type==='Armature'))return at;at=objects.get(at.parentId);}return null;};
 const selected=new Set(c.ids||(c.id?[c.id]:[]));
 if(['duplicate','delete'].includes(c.action))for(const id of selected){const owner=rigOwner(objects.get(id));if(owner&&!selected.has(owner.id))fail('WHOLE_RIG_REQUIRED');}
 if(c.action==='component-copy'&&['Skin','Armature','MeshRenderer'].includes(c.componentType)&&rigOwner(objects.get(c.id)))fail('WHOLE_RIG_REQUIRED');
 if(c.action==='component-remove'&&['Skin','Armature','MeshRenderer'].includes(c.componentType))for(const id of selected)if(rigOwner(objects.get(id)))fail('RIG_COMPONENT_EXPLICIT_REQUIRED');
 if(c.action==='component-transform'&&c.componentType==='MeshRenderer'&&rigOwner(objects.get(c.id)))fail('SKIN_COMPONENT_TRANSFORM');
 const updates=c.action==='update-many'?c.updates:c.action==='update'?[{id:c.id,value:c.value}]:[];
 for(const u of updates){const object=objects.get(u.id),owner=rigOwner(object);if(!owner)continue;
  if(u.id!==owner.id&&(u.value?.transform||Object.hasOwn(u.value||{},'parentId')))fail('WHOLE_RIG_TRANSFORM');
  if(u.value?.components){const old=object.components.filter(v=>['Armature','Skin'].includes(v.type)),next=u.value.components.filter(v=>['Armature','Skin'].includes(v.type));if(C.canonical(old)!==C.canonical(next))fail('RIG_COMPONENT_COMMAND_REQUIRED');}
 }
}
return {PROFILE,contents,validate,migrate,pose,importCandidate,guardScene,place,lod,detach};

});
