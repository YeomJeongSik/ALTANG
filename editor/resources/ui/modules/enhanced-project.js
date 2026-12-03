/* Opt-in enhanced schema adapter. Reading a v1 project does not migrate it. */
(function(root,factory){if(typeof module==='object'&&module.exports)module.exports=factory(require('../contracts/reference/core.js'),require('./scene-project.js'),require('./visual-bridge.js'),require('./visual-descriptor.js'),require('./edit-mesh.js'),require('./finder-project.js'),require('../contracts/rig/project.cjs'));else root.EnhancedProject=factory(root.EditorContractCore,root.SceneProject,root.VisualBridge,root.VisualDescriptor,root.EditMesh,root.FinderProject,root.RigProject);})(typeof globalThis==='object'?globalThis:this,function(C,S,Bridge,Visual,MeshEdit,Finder,Rig){
'use strict';
const PROFILE='alkkagi-editor-enhanced-v1',fail=code=>C.fail('ENHANCED_'+code),copy=C.clone;
function collisionBody(payload){return {version:payload.version,id:payload.id,kind:payload.kind,algorithmRevision:payload.algorithmRevision,coordinateSpace:payload.coordinateSpace,vertices:payload.vertices,indices:payload.indices,primitiveIds:payload.primitiveIds};}
function collision(payload){
 if(payload.version!==1||payload.kind!=='StaticTriangles'||payload.algorithmRevision!=='static-triangle/1'||payload.coordinateSpace!=='local')fail('COLLISION_VERSION');
 if(typeof payload.id!=='string'||!/^[-A-Za-z0-9_:.]{1,128}$/.test(payload.id)||!/^([0-9a-f]{64})$/.test(payload.sourceGeometrySHA256))fail('COLLISION_ID');
 const {vertices,indices,primitiveIds}=payload;
 if(!Array.isArray(vertices)||!vertices.length||vertices.length%3||vertices.length>3000000||!Array.isArray(indices)||!indices.length||indices.length%3||indices.length>1500000||!Array.isArray(primitiveIds)||primitiveIds.length!==indices.length/3||new Set(primitiveIds).size!==primitiveIds.length)fail('COLLISION_SHAPE');
 vertices.forEach(C.float32);
 if(primitiveIds.some(id=>typeof id!=='string'||!/^[-A-Za-z0-9_:.]{1,128}$/.test(id)))fail('PRIMITIVE_ID');
 if(indices.some(n=>!Number.isInteger(n)||n<0||n>=vertices.length/3||n===0xffffffff))fail('COLLISION_INDEX');
 for(let i=0;i<indices.length;i+=3){const [a,b,c]=indices.slice(i,i+3).map(n=>vertices.slice(n*3,n*3+3));const u=b.map((n,j)=>n-a[j]),v=c.map((n,j)=>n-a[j]),cross=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]];if(Math.hypot(...cross)<=1e-12)fail('COLLISION_DEGENERATE');}
 const body=collisionBody(payload),sha=C.contentHash('collision','1',body);if(payload.payloadSHA256!==sha)fail('COLLISION_HASH');
 return sha;
}
function makeCollision({id,vertices,indices,primitiveIds,sourceGeometrySHA256}){const payload={version:1,id,kind:'StaticTriangles',algorithmRevision:'static-triangle/1',coordinateSpace:'local',vertices:copy(vertices),indices:copy(indices),primitiveIds:copy(primitiveIds),sourceGeometrySHA256};payload.payloadSHA256=C.contentHash('collision','1',collisionBody(payload));collision(payload);return payload;}

function defaults(){return {version:1,bridge:{bridgeVersion:1,enabled:false,selection:'selectedRoots',rootIds:[],bAnchor:[0,0,0],offset:[0,0,0],yawDegrees:0,scale:1},visuals:[],collisionAssets:[]};}
function importMetadataBytes(value,limit=64*2**20){
 const seen=new Set(),queue=[value];let bytes=0;
 const account=v=>{if(typeof v==='string')bytes+=32+v.length*2;else if(v&&typeof v==='object')queue.push(v);else bytes+=8;if(bytes>limit)C.fail('ENHANCED_ASSET_BUDGET');};
 while(queue.length){const v=queue.pop();if(!v||typeof v!=='object'){account(v);continue;}if(seen.has(v))continue;seen.add(v);if(Array.isArray(v)){bytes+=32+v.length*8;for(const item of v)account(item);}else{bytes+=32;for(const key of Object.keys(v)){bytes+=8+key.length*2;account(v[key]);}}if(bytes>limit)C.fail('ENHANCED_ASSET_BUDGET');}
 return bytes;
}
function schemas(base,enhancedSchema){
 const registry=S.schemas(base),project=C.clone(registry['Project.schema.json']);registry['Project.schema.json']=C.clone(registry['Project.schema.json']);registry['Project.schema.json'].properties.extensions.properties.alkkagiEditor.properties.finder=Finder.schema;project.properties.extensions.properties.alkkagiEditor.properties.finder=Finder.schema;
 project.$id='EnhancedProject.schema.json';project.title='Enhanced opt-in Project schema 2';project.properties.schemaVersion={const:2};
 const extension=project.properties.extensions.properties.alkkagiEditor;
 extension.properties.profile={const:PROFILE};extension.properties.version={const:2};extension.properties.enhanced={$ref:'Enhanced.schema.json'};extension.required.push('enhanced');
 return {...registry,'Enhanced.schema.json':enhancedSchema,'EnhancedProject.schema.json':project};
}
// Names are checked on the live project; stored scene validity depends on the remaining shared data.
const projectionContexts=new WeakMap();
function projectionContext(project,registry){
 if(!C.deepImmutable(project)||!C.deepImmutable(registry))return null;
 const extension=project.extensions.alkkagiEditor,inputs=[registry];
 const add=(value,omit=[])=>{for(const key of Object.keys(value).sort())if(!omit.includes(key))inputs.push(key,value[key]);};
 add(project,['sceneObjects','gameSettings','extensions','masterMaterials','materialInstances']);
 for(const master of project.masterMaterials){inputs.push('master');add(master,['name']);}
 for(const instance of project.materialInstances){inputs.push('instance');add(instance,['name']);}
 add(project.extensions,['alkkagiEditor']);add(extension,['finder','sceneCollections','sceneTreeOrder','enhanced']);
 if(extension.enhanced)add(extension.enhanced,['bridge']);
 const old=projectionContexts.get(registry);if(old&&old.inputs.length===inputs.length&&inputs.every((v,i)=>v===old.inputs[i]))return old.token;
 const token={};projectionContexts.set(registry,{inputs,token});return token;
}
const validatedProjects=new WeakMap();
function validate(project,registry){
 const stable=C.deepImmutable(project)&&C.deepImmutable(registry);
 let registries=stable?validatedProjects.get(project):null;
 if(registries?.has(registry))return true;
 const result=validateUncached(project,registry);
 if(stable){if(!registries)validatedProjects.set(project,registries=new WeakSet());registries.add(registry);}
 return result;
}
function validateUncached(project,registry){
 const version=project.schemaVersion;
 if(version===3){Rig.validate(project,p=>validate(p,registry));return true;}
 if(version!==1&&version!==2)C.fail('ENHANCED_PROJECT_VERSION');
 C.validateSchema(project,registry[version===2?'EnhancedProject.schema.json':'Project.schema.json'],registry);C.validateProject(project);S.validate(project);for(const asset of project.assets)if(asset.kind==='Mesh'){if(asset.metadata.import?.editMesh&&version!==2)C.fail('ENHANCED_EDIT_VERSION');MeshEdit.validateAsset(asset);}
 Finder.validate(project,projection=>validate(projection,registry),projectionContext(project,registry));
 if(version===1)return true;
 let assetBytes=0;for(const asset of project.assets){assetBytes+=asset.kind==='Mesh'?asset.data.vertexBuffers.reduce((n,v)=>n+v.payload.byteLength,0)+asset.data.indexBuffer.byteLength+asset.data.faceFlags.byteLength:asset.data.length/4*3-(asset.data.endsWith('==')?2:asset.data.endsWith('=')?1:0);if(asset.metadata.import)assetBytes+=importMetadataBytes(asset.metadata.import);if(assetBytes>64*2**20)C.fail('ENHANCED_ASSET_BUDGET');}
 for(const asset of project.assets)if(asset.metadata.import?.sourceFormat==='FBX'){const bindings=asset.metadata.import.sourceBindings;if(!Array.isArray(bindings)||!bindings.length)C.fail('ENHANCED_SOURCE_BINDING');for(const binding of bindings)C.validateSchema(binding,{$ref:'Enhanced.schema.json#/$defs/Source'},registry);}
 const config=project.extensions.alkkagiEditor.enhanced,objects=new Set(project.sceneObjects.map(o=>o.id)),assets=new Map(project.assets.map(a=>[a.id,a]));
 if(config.visuals.length)Visual.build(project);
 const roots=new Set();for(const id of config.bridge.rootIds){if(roots.has(id)||!objects.has(id))C.fail('ENHANCED_BRIDGE_REFERENCE');roots.add(id);}
 if(config.bridge.enabled||Finder.data(project)?.gamePin)Bridge.build(project);else Bridge.backgroundLODs(project,config.bridge);
 const roles=new Set();for(const visual of config.visuals){if(roles.has(visual.role))C.fail('ENHANCED_VISUAL_ROLE');roles.add(visual.role);
  for(const id of Object.values(visual.lodMeshes))if(id!==null&&assets.get(id)?.kind!=='Mesh')C.fail('ENHANCED_VISUAL_MESH');
  if(visual.role!=='field'&&visual.lodMeshes.High&&!visual.lodMeshes.Medium)C.fail('ENHANCED_STONE_MEDIUM');
  for(const ref of Object.values(visual.slotMaterialMap))C.resolveMaterial(project,ref);
 }
 const collisions=new Set();let collisionCPU=0;for(const payload of config.collisionAssets){collision(payload);assetBytes+=payload.vertices.length*4+payload.indices.length*4+C.utf8(C.canonical(payload.primitiveIds)).length;collisionCPU+=payload.vertices.length*8+payload.indices.length*8+payload.primitiveIds.length*384;if(assetBytes>64*2**20)C.fail('ENHANCED_COLLISION_ASSET_BUDGET');if(collisionCPU>512*2**20)C.fail('ENHANCED_COLLISION_CPU_BUDGET');if(collisions.has(payload.id))C.fail('ENHANCED_COLLISION_ID');collisions.add(payload.id);}
 return true;
}
function migrate(project,registry,{confirm=false}={}){
 validate(project,registry);if(project.schemaVersion===2||project.schemaVersion===3)return C.clone(project);
 if(!confirm)C.fail('ENHANCED_MIGRATION_CONFIRM');
 const candidate=C.deepImmutable(project)?{...project,extensions:{...project.extensions,alkkagiEditor:{...project.extensions.alkkagiEditor}}}:C.clone(project);candidate.schemaVersion=2;const extension=candidate.extensions.alkkagiEditor;extension.profile=PROFILE;extension.version=2;extension.enhanced=defaults();validate(candidate,registry);return candidate;
}
return {PROFILE,defaults,schemas,validate,migrate,collision,makeCollision,importMetadataBytes};
});
