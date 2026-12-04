/* CPU project data and commands. No DOM, Game mutation, GPU handles, or shader execution. */
(function(root,factory){if(typeof module==='object'&&module.exports)module.exports=factory(require('../contracts/reference/core.js'),require('./scene-project.js'),require('./enhanced-project.js'),require('../contracts/enhanced/Enhanced.schema.json'),require('./visual-bridge.js'),require('./visual-descriptor.js'),require('./edit-mesh.js'),require('./scene-collision.js'),require('./finder-project.js'),require('../contracts/rig/project.cjs'));else root.EditorMaterials=factory(root.EditorContractCore,root.SceneProject,root.EnhancedProject,root.EditorEnhancedSchema,root.VisualBridge,root.VisualDescriptor,root.EditMesh,root.SceneCollision,root.FinderProject,root.RigProject);})(typeof globalThis==='object'?globalThis:this,function(C,S,Enhanced,enhancedSchema,Bridge,Visual,MeshEdit,Collision,Finder,Rig){
'use strict';
const freeze=value=>{if(value&&typeof value==='object'&&!Object.isFrozen(value)){for(const item of Object.values(value))freeze(item);Object.freeze(value);}return value;};
function same(a,b){if(a===b)return true;if(!a||!b||typeof a!=='object'||typeof b!=='object'||Array.isArray(a)!==Array.isArray(b))return false;const keys=Object.keys(a);return keys.length===Object.keys(b).length&&keys.every(k=>Object.hasOwn(b,k)&&same(a[k],b[k]));}
function managedBlocks(value,objects=new Set(),strings=new Set(),live=null){
 if(typeof value==='string'){strings.add(value);return;}
 if(!value||typeof value!=='object'||objects.has(value)||live?.has(value))return;
 objects.add(value);for(const item of Object.values(value))managedBlocks(item,objects,strings,live);
}
let historyLive=null;
function historyBytes(project,commands){
 const reusable=C.deepImmutable(project),previous=reusable&&historyLive?.project===project?historyLive:null;
 const live=previous?.live||new Set(),liveStrings=previous?.strings||new Set(),old=new Set(),strings=new Set();
 if(!previous){managedBlocks(project,live,liveStrings);if(reusable)historyLive={project,live,strings:liveStrings};}
 for(const command of commands){managedBlocks(command.before,old,strings,live);managedBlocks(command.after,old,strings,live);managedBlocks(command.runtimeBefore,old,strings,live);managedBlocks(command.runtimeAfter,old,strings,live);}
 let bytes=0;for(const object of old)if(!live.has(object))bytes+=32+Object.keys(object).reduce((n,key)=>n+key.length*2+8,0);
 for(const text of strings)if(!liveStrings.has(text))bytes+=text.length*2;return bytes;
}
class Database{
 #publications=new WeakMap();#historyGroup=null;#project;#schemas;#history=[];#cursor=0;#revision=0;#generation=1;#mode=1;#tickets=new WeakSet();#editing=false;#storageCheck;#legacyBaseline;
 constructor(seed,schemas,storageCheck=null){this.#schemas=freeze(C.clone(Enhanced.schemas(schemas,enhancedSchema)));this.#storageCheck=storageCheck;const initial=freeze(C.clone(seed));this.validate(initial);this.#project=freeze(initial);this.#legacyBaseline=Finder.capture(initial);}
 groupHistory(run){if(this.#historyGroup)return run();this.#historyGroup={last:null};try{return run();}finally{this.#historyGroup=null;}}
 appendHistory(history,entry){const group=this.#historyGroup,previous=history.at(-1);if(group?.last===previous&&previous&&same(previous.scope,entry.scope)){history.pop();entry={...entry,before:previous.before,runtimeBefore:previous.runtimeBefore,uiChanges:[...(previous.uiChanges||[]),...(entry.uiChanges||[])]};}history.push(entry);if(historyBytes(entry.after,[entry])>67108864)C.fail('HISTORY_BUDGET');if(group)group.last=entry;}
 recordUIChange(before,after,apply){if(!this.editing)C.fail('EDITOR_NOT_PAUSED');if(same(before,after))return;const history=this.#history.slice(0,this.#cursor);this.appendHistory(history,{scope:{kind:'project'},before:this.#project,after:this.#project,serial:++commandSerial,runtimeBefore:this.runtime?.entries,runtimeAfter:this.runtime?.entries,uiChanges:[{before:C.clone(before),after:C.clone(after),apply}]});while(history.length>64||historyBytes(this.#project,history)>67108864)history.shift();this.#history=history;this.#cursor=history.length;this.#revision++;}
 get historyEntries(){return this.#history;}
 get oldestHistory(){return this.#history[0]?.serial??Infinity;}
 dropHistory(){if(this.#history.length){this.#history.shift();this.#cursor=Math.max(0,this.#cursor-1);}}
 get editing(){return this.#editing;}
 get snapshot(){return this.#project;}
 get finderDirty(){return Finder.dirty(this.#project,this.#legacyBaseline);}
 get revision(){return this.#revision;}
 get generation(){return this.#generation;}
 get modeRevision(){return this.#mode;}
 get initialSettings(){return this.#project.extensions.alkkagiEditor.initialSettings;}
 get history(){const project=this.#project,entries=this.#history.slice();let bytes;return {undo:this.#cursor,redo:this.#history.length-this.#cursor,commands:this.#history.length,get bytes(){return bytes??=historyBytes(project,entries);}};}
 setEditing(editing){if(this.editing!==!!editing){this.#editing=!!editing;this.#mode++;}}
 validate(project,{preserveLegacy=false}={}){Enhanced.validate(project,this.#schemas);teamMaterialRefs(project);if(preserveLegacy&&!Finder.data(project)&&this.#legacyBaseline?.sceneObjects.length&&[
   project.assets!==this.#project.assets,project.masterMaterials!==this.#project.masterMaterials,project.materialInstances!==this.#project.materialInstances,project.schemaVersion!==this.#project.schemaVersion,project.extensions.alkkagiEditor.enhanced?.collisionAssets!==this.#project.extensions.alkkagiEditor.enhanced?.collisionAssets
  ].some(Boolean)){try{Enhanced.validate(Finder.project(project,this.#legacyBaseline),this.#schemas);}catch(error){C.fail('FINDER_SAVE_LEVEL_FIRST','이전 저장 레벨의 참조를 유지해야 합니다. 현재 레벨을 저장한 뒤 공유 리소스를 변경하세요. '+error.message);}}this.#storageCheck?.(project);return true;}
 resolve(ref){return C.resolveMaterial(this.#project,ref);}
 candidate(command,p=this.#project){
  C.canonical(command);if(['game-code','code-game'].includes(command.type)){const Code=typeof module==='object'&&module.exports?require('./game-code-project.js'):globalThis.GameCodeProject;return Code.command(p,command);}if(command.type==='material-function'){const Functions=typeof module==='object'&&module.exports?require('./material-functions.js'):globalThis.MaterialFunctions;return Functions.command(p,command);}if(command.type==='finder-place-image'){if(command.inner?.type!=='mtl-import')C.fail('FINDER_IMAGE_COMMAND');return Finder.init(this.candidate(command.inner,p),this.#legacyBaseline);}if(command.type==='finder-environment'){const H=typeof module==='object'&&module.exports?require('./editor-hdri.js'):globalThis.EditorHDRI;H.validate(command.asset);const old=p.assets.find(a=>a.id===command.asset.id);if(old&&(old.kind!=='Environment'||old.data!==command.asset.data))C.fail('ENVIRONMENT_COLLISION');return Finder.init(old?p:{...p,assets:[...p.assets,C.deepImmutable(command.asset)?command.asset:C.clone(command.asset)]},this.#legacyBaseline);}if(command.type==='finder-audio'){const old=p.assets.find(a=>a.id===command.asset.id);if(old&&(old.kind!=='Audio'||old.data!==command.asset.data||old.metadata.sourceSHA256!==command.asset.metadata.sourceSHA256||old.metadata.mime!==command.asset.metadata.mime))C.fail('AUDIO_COLLISION');return Finder.init(old?p:{...p,assets:[...p.assets,C.clone(command.asset)]},this.#legacyBaseline);}if(command.type==='finder-image')return Finder.importImage(p,command.asset,command.sourceName,this.#legacyBaseline);if(command.type==='finder-import')return Finder.registerImport(p,this.candidate(command.inner,p),command,this.#legacyBaseline);if(command.type==='finder'){if(command.action==='place'&&p.schemaVersion===3&&Finder.data(p)?.entries.find(e=>e.id===command.id)?.models.some(m=>m.object.components.some(c=>c.type==='Armature'||c.type==='Skin')))return Rig.place(p,command);return Finder.command(p,command,this.#legacyBaseline);}if(command.type==='scene'){if(p.schemaVersion===3)Rig.guardScene(p,command);return S.command(p,command);}
   if(command.type==='rig-import'){const base=p.schemaVersion===1?Enhanced.migrate(p,this.#schemas,{confirm:command.confirmMigration===true}):p;return Rig.importCandidate(base,command);}
   if(command.type==='rig-pose')return Rig.pose(p,command,next=>this.validate(next));
   if(command.type==='rig-lod')return Rig.lod(p,command,next=>this.validate(next));
   if(command.type==='rig-detach')return Rig.detach(p,command,next=>this.validate(next));
   if(command.type==='enhanced-collision-build'){const next=p.schemaVersion===2?p:Enhanced.migrate(p,this.#schemas,{confirm:command.confirmMigration===true});return Collision.apply(next,command);}
   if(command.type==='enhanced-mesh-edit'){const next=p.schemaVersion===2?p:Enhanced.migrate(p,this.#schemas,{confirm:command.confirmMigration===true});return MeshEdit.apply(next,command,{preview:true}).project;}
   if(command.type==='enhanced-visual'){const next=p.schemaVersion===2?p:Enhanced.migrate(p,this.#schemas,{confirm:command.confirmMigration===true}),e=next.extensions.alkkagiEditor,v=e.enhanced.visuals.filter(v=>v.role!==command.role);if(command.value)v.push(C.clone(command.value));return {...next,extensions:{...next.extensions,alkkagiEditor:{...e,enhanced:{...e.enhanced,visuals:v}}}};}
   if(command.type==='enhanced-inspector'){let next=p.schemaVersion===2?p:Enhanced.migrate(p,this.#schemas,{confirm:command.confirmMigration===true});if(command.updates.length)next=S.command(next,{action:'update-many',updates:command.updates});const e=next.extensions.alkkagiEditor,bridge=C.clone(e.enhanced.bridge);bridge.objectLODs??={};for(const row of command.lodUpdates)bridge.objectLODs[row.id]=C.clone(row.value);return {...next,extensions:{...next.extensions,alkkagiEditor:{...e,enhanced:{...e.enhanced,bridge}}}};}
   if(command.type==='enhanced-bridge'){const next=p.schemaVersion===2?p:Enhanced.migrate(p,this.#schemas,{confirm:command.confirmMigration===true}),e=next.extensions.alkkagiEditor,candidate={...next,extensions:{...next.extensions,alkkagiEditor:{...e,enhanced:{...e.enhanced,bridge:C.clone(command.value)}}}};return Finder.data(p)?Finder.command(candidate,{action:command.value.enabled?'pin':'unpin'},this.#legacyBaseline):candidate;}
   if(command.type==='mtl-import'){
    const assets=p.assets.slice(),masters=p.masterMaterials.slice(),instances=p.materialInstances.slice();
    for(const asset of command.assets){const index=assets.findIndex(a=>a.id===asset.id),old=assets[index];if(old){if(old.kind!=='Image'||asset.kind!=='Image'||old.data!==asset.data||old.metadata.sourceSHA256!==asset.metadata.sourceSHA256||old.metadata.imageRevision!==asset.metadata.imageRevision||old.metadata.mime!==asset.metadata.mime||old.metadata.views.some(v=>!asset.metadata.views.some(n=>same(v,n))))C.fail('MTL_ASSET_COLLISION');assets[index]=C.clone(asset);}else assets.push(C.clone(asset));}
    for(const master of command.masters){if(masters.some(m=>m.id===master.id))C.fail('MTL_MASTER_COLLISION');masters.push(C.clone(master));}
    for(const instance of command.instances){if(instances.some(m=>m.id===instance.id))C.fail('MTL_INSTANCE_COLLISION');instances.push(C.clone(instance));}
    const next={...p,assets,masterMaterials:masters,materialInstances:instances};return S.command(next,{action:'create',object:command.object});
   }
   if(command.type==='enhanced-import'){
    const next=p.schemaVersion===2?p:Enhanced.migrate(p,this.#schemas,{confirm:command.confirmMigration===true}),assets=next.assets.slice(),objects=next.sceneObjects.slice(),masters=next.masterMaterials.slice(),instances=next.materialInstances.slice();
    for(const asset of command.assets){const old=assets.find(a=>a.id===asset.id);if(old){if(old.kind!==asset.kind||!same(old.data,asset.data)||asset.kind==='Image'&&(old.metadata.sourceSHA256!==asset.metadata.sourceSHA256||old.metadata.views.some(v=>!asset.metadata.views.some(n=>same(v,n))))||asset.kind!=='Image'&&old.metadata.payloadSHA256!==asset.metadata.payloadSHA256)C.fail('ENHANCED_ASSET_COLLISION');if(asset.kind==='Image')assets[assets.indexOf(old)]=C.clone(asset);}else assets.push(C.clone(asset));}
    const used=new Set(objects.map(o=>o.id));for(const object of command.objects){if(used.has(object.id))C.fail('ENHANCED_OBJECT_COLLISION');used.add(object.id);objects.push(...S.nameNewObjects([C.clone(object)],new Set(objects.map(o=>o.name))));}
    for(const master of command.masters||[]){if(masters.some(m=>m.id===master.id))C.fail('ENHANCED_MASTER_COLLISION');masters.push(C.clone(master));}for(const instance of command.instances||[]){if(instances.some(m=>m.id===instance.id))C.fail('ENHANCED_INSTANCE_COLLISION');instances.push(C.clone(instance));}return {...next,assets,masterMaterials:masters,materialInstances:instances,sceneObjects:objects,gameSettings:Object.keys(next.gameSettings).length?next.gameSettings:S.settings()};
   }

  if(command.type==='finder-material-parent'){
   const old=p.materialInstances.find(v=>v.id===command.id);if(!old)C.fail('MATERIAL_REFERENCE');if(old.draftBinding)C.fail('BINDING_PENDING','부모 초안을 적용/취소한 뒤 이동하세요.');
   const from=material(p,{kind:'Instance',id:old.id}),to=material(p,command.parentRef);if(from.masterId!==to.masterId)C.fail('MIGRATION_REQUIRED','다른 Master로의 이동은 머티리얼 편집의 마이그레이션 검증을 사용하세요.');if(same(old.parentRef,command.parentRef))return p;
   const master=p.masterMaterials.find(v=>v.id===from.masterId),draft={parentRef:C.clone(command.parentRef),baseMasterId:master.id,baseSchemaHash:C.schemaHash(master,master.committedBundle.schemaRevision),baseSemanticRevision:master.committedBundle.semanticRevision,staticSwitchOverrides:C.clone(old.staticSwitchOverrides),migrationMapId:null},candidate={...p,materialInstances:p.materialInstances.map(v=>v===old?{...old,draftBinding:draft}:v)};
   return editProject(candidate,{type:'commitBinding',id:old.id});
  }
  if(command.type==='sources'){const replacements=new Map(command.masters.map(m=>[m.id,m]));if(replacements.size!==command.masters.length||command.masters.some(m=>!p.masterMaterials.some(old=>old.id===m.id)))C.fail('SOURCE_OWNER');return {...p,masterMaterials:p.masterMaterials.map(m=>replacements.has(m.id)?C.clone(replacements.get(m.id)):m)};}if(command.type==='settings')return {...p,extensions:{...p.extensions,alkkagiEditor:{...p.extensions.alkkagiEditor,initialSettings:C.clone(command.value)}}};
  if(['slot','create','delete','commitBinding'].includes(command.type))return editProject(p,command);
  if(command.type==='asset-upsert'){const index=p.assets.findIndex(a=>a.id===command.asset.id),assets=p.assets.slice();if(index<0)assets.push(C.clone(command.asset));else assets[index]=C.clone(command.asset);return {...p,assets};}
  if(command.type==='master-create'){if(p.masterMaterials.some(m=>m.id===command.master.id))C.fail('MASTER_EXISTS');return {...p,masterMaterials:[...p.masterMaterials,C.clone(command.master)],materialMigrationMaps:[...p.materialMigrationMaps,...C.clone(command.maps||[])]};}
  const table=command.kind==='Master'?'masterMaterials':command.kind==='Instance'?'materialInstances':null;
  if(!table)C.fail('COMMAND_KIND');const index=p[table].findIndex(item=>item.id===command.id);if(index<0)C.fail('MATERIAL_REFERENCE');const old=p[table][index];let item;
  switch(command.type){
   case 'source':if(command.kind!=='Master'||!['Graph','Code'].includes(old.draftBundle.sourceKind))C.fail('SOURCE_OWNER');item=C.clone(command.master);if(item.id!==old.id)C.fail('SOURCE_OWNER');break;
   case 'rename':item={...old,name:command.value};break;
   case 'layout':if(command.kind!=='Master'||old.draftBundle.sourceKind!=='Graph')C.fail('LAYOUT_TARGET');item={...old,draftBundle:{...old.draftBundle,graph:{...old.draftBundle.graph,layout:C.clone(command.value)}}};break;
   case 'value':{
    if(command.kind!=='Master')C.fail('VALUE_OWNER');const revision=command.schemaRevision,registry=old.registries[revision],parameter=registry?.find(v=>v.id===command.parameterId);if(!parameter||parameter.type==='StaticSwitch')C.fail('PARAMETER_REFERENCE');
    const value=C.parameterValue(parameter,command.value);item={...old,parameterValues:{...old.parameterValues,[revision]:{...old.parameterValues[revision],[parameter.id]:value}}};break;
   }
   case 'override':{
    if(command.kind!=='Instance')C.fail('OVERRIDE_OWNER');const values={...old.parameterOverrides};if(command.reset===true)delete values[command.parameterId];else {const parameter=C.resolveMaterial(p,{kind:'Instance',id:old.id}).registry.find(v=>v.id===command.parameterId);if(!parameter)C.fail('PARAMETER_REFERENCE');values[command.parameterId]=C.parameterValue(parameter,command.value);}item={...old,parameterOverrides:values};break;
   }
   case 'draft':{
    if(command.kind!=='Master')C.fail('DRAFT_OWNER');const bundle=C.clone(command.bundle),registries={...old.registries,[bundle.schemaRevision]:C.clone(command.registry)},parameterValues={...old.parameterValues,[bundle.schemaRevision]:C.clone(command.values)};
    for(const rev of Object.keys(registries))if(rev!==bundle.schemaRevision&&rev!==old.committedBundle?.schemaRevision){delete registries[rev];delete parameterValues[rev];}
    item={...old,draftBundle:bundle,registries,parameterValues,lastDraftAttempt:null};break;
   }
   case 'binding':if(command.kind!=='Instance')C.fail('BINDING_OWNER');item={...old,draftBinding:C.clone(command.value)};break;
   default:C.fail('COMMAND_TYPE');
  }
  const next=p[table].slice();next[index]=item;return {...p,[table]:next};
 }
 prepare(command){
  if(command.type!=='settings'&&!this.editing)C.fail('EDITOR_NOT_PAUSED');
  const next=freeze(Finder.normalize(this.candidate(command)));Finder.protect(this.#project,next);this.validate(next,{preserveLegacy:true});const runtimeAfter=this.runtime?.projectCandidate(next,command);this.runtime?.validate(next,runtimeAfter);if(historyBytes(next,[{before:this.#project,after:next}])>67108864)C.fail('HISTORY_BUDGET');const ticket=freeze({type:'command',projectGeneration:this.#generation,revision:this.#revision,modeRevision:this.#mode,command:C.clone(command),scope:Finder.scope(this.#project,command),runtimeRevision:this.runtime?.revision,runtimeBefore:this.runtime?.entries,runtimeAfter,before:this.#project,after:freeze(next)});if(ticket.type==='command'||ticket.type==='history')globalThis.AltangNativePreflight?.(this,ticket.after,true);this.#tickets.add(ticket);if(ticket.type==='command'||ticket.type==='history')this.preparePublication(ticket);return ticket;
 }
 preparePublication(ticket){
  if(ticket?.type==='history')this.checkHistory(ticket);
  else{
   if(!this.#tickets.has(ticket)||ticket.type!=='command')C.fail('COMMAND_TICKET');
   if(ticket.projectGeneration!==this.#generation||ticket.revision!==this.#revision||ticket.modeRevision!==this.#mode||ticket.before!==this.#project)C.fail('STALE_COMMAND');
   if(ticket.runtimeRevision!==this.runtime?.revision)C.fail('STALE_RUNTIME');
  }
  const cached=this.#publications.get(ticket);if(cached&&cached.cursor===this.#cursor&&cached.historyLength===this.#history.length){globalThis.AltangNativePreparePublication?.(this,ticket,cached);return cached;}
  const result={cursor:this.#cursor,historyLength:this.#history.length};
  if(ticket.type==='history'){
   const changes=this.#history[ticket.index].uiChanges||[];
   result.changes=(ticket.direction==='undo'?[...changes].reverse():changes).map(c=>({apply:c.apply,value:C.clone(ticket.direction==='undo'?c.before:c.after)}));
  }else if(ticket.command.type!=='enhanced-mesh-edit'&&same(ticket.before,ticket.after))result.noop=true;
  else if(ticket.scope.kind!=='navigation'){
   const history=this.#history.slice(0,this.#cursor),group=this.#historyGroup,last=group?.last;
   try{this.appendHistory(history,{scope:ticket.scope,before:ticket.before,after:ticket.after,serial:++commandSerial,runtimeBefore:ticket.runtimeBefore,runtimeAfter:ticket.runtimeAfter});}finally{if(group)group.last=last;}
   if(historyBytes(ticket.after,[history.at(-1)])>67108864)C.fail('HISTORY_BUDGET');
   while(history.length>64||historyBytes(ticket.after,history)>67108864)history.shift();
   result.history=history;result.group=group;result.last=history.at(-1);
  }
  this.#publications.set(ticket,result);globalThis.AltangNativePreparePublication?.(this,ticket,result);return result;
 }
 commit(ticket){
  const prepared=this.preparePublication(ticket);this.#tickets.delete(ticket);this.#publications.delete(ticket);if(prepared.noop)return false;
  globalThis.AltangNativePublishPublication?.(this,prepared);this.#project=ticket.after;
  if(prepared.history){this.#history=prepared.history;this.#cursor=prepared.history.length;if(this.#historyGroup===prepared.group&&prepared.group)prepared.group.last=prepared.last;}
  this.#revision++;this.runtime?.acceptProject(ticket.runtimeAfter);if(prepared.history)this.runtime?.trim();return true;
 }
 prepareBatch(commands,{generation=this.#generation,revision=this.#revision}={}){
  if(!this.editing)C.fail('EDITOR_NOT_PAUSED');
  if(generation!==this.#generation||revision!==this.#revision)C.fail('STALE_COMMAND');
  if(!Array.isArray(commands)||!commands.length||commands.length>128)C.fail('BATCH_SIZE');
  C.canonical(commands);
  let next=this.#project,entries=this.runtime?.entries;const scopes=[];
  const Code=typeof module==='object'&&module.exports?require('./game-code-project.js'):globalThis.GameCodeProject,creates=commands.every(c=>Code.plainCreate(c));
  if(creates){next=freeze(Finder.normalize(Code.createBatch(next,commands)));Finder.protect(this.#project,next);this.validate(next,{preserveLegacy:true});this.runtime?.validate(next,entries);scopes.push({kind:'project'});}
  else for(const [index,command] of commands.entries()){
   try{
    if(!command||command.type==='batch'||command.type==='finder'&&['open','init','new'].includes(command.action))C.fail('BATCH_NAVIGATION');
    const before=next;scopes.push(Finder.scope(before,command));
    next=freeze(Finder.normalize(this.candidate(command,before)));
    Finder.protect(before,next);this.validate(next,{preserveLegacy:true});
    entries=this.runtime?.projectCandidate(next,command,before,entries);this.runtime?.validate(next,entries);
   }catch(error){throw Error('BATCH_COMMAND_'+index+': '+error.message);}
  }
  if(historyBytes(next,[{before:this.#project,after:next}])>67108864)C.fail('HISTORY_BUDGET');
  const levelIds=[...new Set(scopes.map(s=>s.levelId).filter(Boolean))];if(levelIds.length>1)C.fail('BATCH_LEVEL_SCOPE');
  const scope={kind:scopes.every(s=>s.kind==='level')?'level':'project',...(levelIds.length?{levelId:levelIds[0]}:{})};
  const ticket=freeze({type:'command',command:{type:'batch',commands:C.clone(commands)},scope,projectGeneration:this.#generation,revision:this.#revision,modeRevision:this.#mode,runtimeRevision:this.runtime?.revision,runtimeBefore:this.runtime?.entries,runtimeAfter:entries,before:this.#project,after:next});
  if(ticket.type==='command'||ticket.type==='history')globalThis.AltangNativePreflight?.(this,ticket.after,true);this.#tickets.add(ticket);if(ticket.type==='command'||ticket.type==='history')this.preparePublication(ticket);return ticket;
 }
 execute(command){return this.commit(this.prepare(command));}
 setGraphView(id,layout){
  if(!this.editing)C.fail('EDITOR_NOT_PAUSED');const old=this.#project.masterMaterials.find(m=>m.id===id);if(old?.draftBundle.sourceKind!=='Graph')C.fail('LAYOUT_TARGET');
  const view={zoom:layout.zoom,pan:C.clone(layout.pan)},rules=this.#schemas['Graph.schema.json'].properties.layout.properties;
  C.validateSchema(view,{type:'object',properties:{zoom:rules.zoom,pan:rules.pan},required:['zoom','pan'],additionalProperties:false},this.#schemas);
  const previous=old.draftBundle.graph.layout;if(same([previous.zoom??1,previous.pan??[0,0]],[view.zoom,view.pan]))return false;
  // Reuse validated immutable data; pan/zoom cannot change assets, shaders or graph meaning.
  const graph={...old.draftBundle.graph,layout:{...previous,...view}},master={...old,draftBundle:{...old.draftBundle,graph}},next={...this.#project,masterMaterials:this.#project.masterMaterials.map(m=>m===old?master:m)};
  freeze(next);this.#storageCheck?.(next);this.#project=next;this.#revision++;return true;
 }
 prepareHistory(direction,options={}){
  if(!this.editing)C.fail('EDITOR_NOT_PAUSED');if(!['undo','redo'].includes(direction))C.fail('HISTORY_DIRECTION');const index=direction==='undo'?this.#cursor-1:this.#cursor,command=this.#history[index];if(!command)return null;
  const stored=Finder.restoreHistory(this.#project,command,direction,options);Finder.protect(this.#project,stored);const masters=stored.masterMaterials.map(m=>{const live=this.#project.masterMaterials.find(v=>v.id===m.id);if(m.draftBundle.sourceKind!=='Graph'||live?.draftBundle.sourceKind!=='Graph')return m;const view=live.draftBundle.graph.layout,layout=m.draftBundle.graph.layout;if(same([view.zoom??1,view.pan??[0,0]],[layout.zoom??1,layout.pan??[0,0]]))return m;return {...m,draftBundle:{...m.draftBundle,graph:{...m.draftBundle.graph,layout:{...layout,zoom:view.zoom??1,pan:view.pan??[0,0]}}}};}),after=masters.every((m,i)=>m===stored.masterMaterials[i])?stored:{...stored,masterMaterials:masters};this.validate(after);const runtimeAfter=this.runtime?.historyCandidate(command,direction);this.runtime?.validate(after,runtimeAfter);const ticket=freeze({runtimeRevision:this.runtime?.revision,runtimeAfter,type:'history',before:this.#project,after,index,direction,revision:this.#revision,modeRevision:this.#mode});if(ticket.type==='command'||ticket.type==='history')globalThis.AltangNativePreflight?.(this,ticket.after,true);this.#tickets.add(ticket);if(ticket.type==='command'||ticket.type==='history')this.preparePublication(ticket);return ticket;
 }
 checkHistory(ticket){
  if(!ticket||!this.#tickets.has(ticket)||ticket.type!=='history')C.fail('HISTORY_TICKET');
  if(ticket.before!==this.#project||ticket.revision!==this.#revision||ticket.modeRevision!==this.#mode)C.fail('STALE_HISTORY');
  if(ticket.runtimeRevision!==this.runtime?.revision)C.fail('STALE_RUNTIME');
 }
 commitHistory(ticket){
  const prepared=this.preparePublication(ticket);this.#tickets.delete(ticket);this.#publications.delete(ticket);
  globalThis.AltangNativePublishPublication?.(this,prepared);this.#project=ticket.after;this.runtime?.acceptProject(ticket.runtimeAfter);this.#cursor+=ticket.direction==='undo'?-1:1;this.#revision++;for(const c of prepared.changes)c.apply(c.value);return true;
 }
 recordAttempt(id,attempt){const index=this.#project.masterMaterials.findIndex(m=>m.id===id);if(index<0)C.fail('MATERIAL_REFERENCE');const masters=this.#project.masterMaterials.slice();masters[index]={...masters[index],lastDraftAttempt:C.clone(attempt)};const candidate={...this.#project,masterMaterials:masters};this.validate(candidate);freeze(candidate);globalThis.AltangNativePublishProject?.(this,candidate);this.#project=candidate;this.#revision++;}
 prepareReplace(project){const candidate=freeze(C.clone(project));this.validate(candidate);const ticket=freeze({type:'replace',after:freeze(candidate),revision:this.#revision,generation:this.#generation,mode:this.#mode});if(ticket.type==='command'||ticket.type==='history')globalThis.AltangNativePreflight?.(this,ticket.after,true);this.#tickets.add(ticket);if(ticket.type==='command'||ticket.type==='history')this.preparePublication(ticket);return ticket;}
 checkReplace(ticket){if(!this.#tickets.has(ticket)||ticket.type!=='replace')C.fail('REPLACE_TICKET');if(ticket.revision!==this.#revision||ticket.generation!==this.#generation||ticket.mode!==this.#mode)C.fail('STALE_REPLACE');}
 commitReplace(ticket){this.checkReplace(ticket);this.#tickets.delete(ticket);this.#project=ticket.after;this.#legacyBaseline=Finder.capture(ticket.after);this.#history=[];this.#cursor=0;this.#revision++;this.#generation++;this.#mode++;}
 replace(project){this.commitReplace(this.prepareReplace(project));}
}
// Runtime identity and session history are intentionally outside Project snapshots.
class IdentityState{
 constructor(database=null){this.database=database;this.projectGeneration=database?.generation||1;this.game=null;this.state=null;this.units=null;this.stage=null;this.gameGeneration=0;this.stageGeneration=0;this.battleEpoch=0;this.serial=0;this.incarnations=new WeakMap();this.session=[];}
 sync(game){
  const generation=this.database?.generation||1;if(generation!==this.projectGeneration){this.projectGeneration=generation;this.game=null;this.state=null;this.session=[];}
  if(this.game!==game){this.game=game;this.gameGeneration++;this.stageGeneration=0;this.stage=null;this.state=null;}
  if(this.stage!==game?.s.stage){this.stage=game?.s.stage;this.stageGeneration++;this.state=null;}
  if(this.state!==game?.s){this.state=game?.s;this.battleEpoch++;this.session=[];}
  const alive=new Set(game?.s.units||[]);this.session=this.session.filter(command=>alive.has(command.unit));this.units=alive;
  for(const unit of alive)if(!this.incarnations.has(unit))this.incarnations.set(unit,++this.serial);
 }
 ref(unit){if(!this.units?.has(unit))return null;return {projectGeneration:this.projectGeneration,gameGeneration:this.gameGeneration,stageGeneration:this.stageGeneration,battleEpoch:this.battleEpoch,unitId:unit.id,unitIncarnation:this.incarnations.get(unit)};}
 valid(ref,unit){return !!ref&&same(ref,this.ref(unit));}
 resume(){this.session=[];}
}
// E3 application data and transactions.
let commandSerial=0;
const refKey=ref=>C.canonical(ref);
function slot(project,target){
 const e=project.extensions.alkkagiEditor;
 if(target.kind==='effect'){if(!Object.hasOwn(e.effectMaterialBinding,target.id))C.fail('SLOT_REFERENCE');return e.effectMaterialBinding[target.id];}
 const entry=e.visualTemplates.find(t=>t.id===target.id);if(target.kind!=='template'||!entry||target.slotId!==entry.slotId)C.fail('SLOT_REFERENCE');return entry;
}
function material(project,ref){
 const resolved=C.resolveMaterial(project,ref),master=project.masterMaterials.find(m=>m.id===resolved.masterId),bundle=master.committedBundle;
 if(!bundle)C.fail('NO_COMMITTED_BUNDLE');return {...resolved,ref:C.clone(ref),bundle,assets:project.assets};
}
function teamMaterialRefs(project){
 const defaults=project.nonExecutableExtensions?.['altang.teamDefaultMaterials'];
 if(defaults===undefined)return [];
 if(defaults?.version!==1||!defaults.templateRef||!defaults.materials)C.fail('TEAM_MATERIAL_DEFAULTS');
 const refs=[defaults.templateRef,defaults.materials.P,defaults.materials.E];
 for(const ref of refs){
  if(!ref||!['Master','Instance'].includes(ref.kind)||material(project,ref).bundle.extensions.alkkagiEditor.pass!=='Surface')C.fail('TEAM_MATERIAL_REFERENCE');
 }
 return refs;
}
function defaultUnitMaterial(project,unit){
 const template=project.extensions.alkkagiEditor.visualTemplates.find(t=>t.id===(unit.boss?'boss':unit.mat));
 if(!template)C.fail('SLOT_REFERENCE');
 const defaults=project.nonExecutableExtensions?.['altang.teamDefaultMaterials'];
 const useTeam=!unit.boss&&unit.mat==='none'&&defaults?.version===1&&same(template.materialRef,defaults.templateRef);
 return material(project,useTeam?defaults.materials[unit.side]||template.materialRef:template.materialRef);
}
// Compare render dependencies, not the project's unrelated binary payloads.
function sameMaterial(a,b){
 if(!a||!b||a.bundle!==b.bundle||a.masterId!==b.masterId||a.schemaRevision!==b.schemaRevision||!same(a.values,b.values)||!same(a.switches,b.switches)||!same(a.registry,b.registry))return false;
 for(const parameter of b.registry)if(['Texture2D','Normal'].includes(parameter.type)){const value=b.values[parameter.id];if(value&&a.assets.find(v=>v.id===value.imageAssetId)!==b.assets.find(v=>v.id===value.imageAssetId))return false;}
 return true;
}
function remapOverrides(instance,mapping){
 const remap=(values,records,fixed={})=>Object.fromEntries(Object.entries(values).filter(([id])=>!Object.hasOwn(fixed,id)).map(([id,value])=>{const record=records.find(r=>r.sourceId===id);if(!record)C.fail('MIGRATION_UNMAPPED');return [record.targetId,value];}));
 return {...instance,parameterOverrides:remap(instance.parameterOverrides,mapping.parameters),staticSwitchOverrides:remap(instance.staticSwitchOverrides,mapping.switches,mapping.fixedSwitchValues)};
}
function descends(project,ref,id){let cursor=ref;for(let i=0;i<32&&cursor.kind==='Instance';i++){if(cursor.id===id)return true;const entry=project.materialInstances.find(v=>v.id===cursor.id);if(!entry)C.fail('PARENT_MISSING');cursor=entry.parentRef;}return false;}
function editProject(project,command){
 const p=project,e=p.extensions.alkkagiEditor;
 if(command.type==='slot'){
  const old=slot(p,command.target),m=material(p,command.materialRef),pass=command.target.kind==='effect'?'WE-FX1':'Surface';if(m.bundle.extensions.alkkagiEditor.pass!==pass)C.fail('SLOT_PASS');
  const extension=command.target.kind==='effect'?{...e,effectMaterialBinding:{...e.effectMaterialBinding,[command.target.id]:{...old,materialRef:C.clone(command.materialRef)}}}:{...e,visualTemplates:e.visualTemplates.map(t=>t===old?{...t,materialRef:C.clone(command.materialRef)}:t)};
  return {...p,extensions:{...p.extensions,alkkagiEditor:extension}};
 }
 if(command.type==='create'){
  material(p,command.parentRef);if(p.materialInstances.some(v=>v.id===command.id))C.fail('INSTANCE_EXISTS');
  return {...p,materialInstances:[...p.materialInstances,{id:command.id,name:command.name,parentRef:C.clone(command.parentRef),parameterOverrides:C.clone(command.overrides||{}),staticSwitchOverrides:C.clone(command.switches||{}),draftBinding:null,inactiveOverrides:[]}]};
 }
 if(command.type==='delete'){
  if(command.kind!=='Instance')C.fail('DELETE_OWNER');
  return {...p,materialInstances:p.materialInstances.filter(v=>v.id!==command.id)};
 }
 if(command.type==='commitBinding'){
  const ready=C.bindingStatus(p,command.id);if(!ready.ready)C.fail('BINDING_NOT_READY',ready.reason);
  const old=p.materialInstances.find(v=>v.id===command.id),draft=old.draftBinding,from=material(p,{kind:'Instance',id:old.id}),to=material(p,draft.parentRef),mapping=from.masterId===to.masterId?null:p.materialMigrationMaps.find(m=>m.mapId===draft.migrationMapId);
  const instances=p.materialInstances.map(v=>{let next=mapping&&descends(p,{kind:'Instance',id:v.id},old.id)?remapOverrides(v,mapping):v;if(v===old)next={...next,parentRef:draft.parentRef,staticSwitchOverrides:C.clone(draft.staticSwitchOverrides),draftBinding:null};return next;});
  return {...p,materialInstances:instances};
 }
 C.fail('COMMAND_TYPE');
}
function usage(project,entries=[]){
 const pinned=Finder.data(project)?.gamePin?.content.sceneObjects||[],e=project.extensions.alkkagiEditor;for(const target of e.visualTemplates)if(material(project,target.materialRef).bundle.extensions.alkkagiEditor.pass!=='Surface')C.fail('SLOT_PASS');const codeRefs=project.gameSettings?.runtimeKind==='script'?Object.values(project.gameSettings.codeGame?.resources||{}).filter(ref=>ref&&['Master','Instance'].includes(ref.kind)):[];const refs=[...codeRefs,...[...project.sceneObjects,...pinned].flatMap(o=>o.components.filter(c=>c.type==='MeshRenderer').flatMap(c=>Object.values(c.materialAssignments))),...(e.enhanced?.visuals||[]).flatMap(v=>Object.values(v.slotMaterialMap)),...e.visualTemplates.map(v=>v.materialRef),...Object.values(e.effectMaterialBinding).map(v=>v.materialRef),...entries.filter(v=>!v.local).map(v=>v.parentRef)];
 const virtual={...project,materialInstances:[...project.materialInstances,...entries.filter(v=>v.local).map(v=>({id:v.id,name:v.id,parentRef:v.parentRef,parameterOverrides:v.parameterOverrides,staticSwitchOverrides:v.staticSwitchOverrides,draftBinding:null,inactiveOverrides:[]}))]};
 const unique=new Map();for(const ref of [...refs,...teamMaterialRefs(project),...entries.filter(v=>v.local).map(v=>({kind:'Instance',id:v.id}))]){const m=material(virtual,ref),key=C.canonical([m.masterId,m.bundle.semanticRevision,m.schemaRevision,m.switches,m.registry.filter(p=>['Texture2D','Normal'].includes(p.type)).map(p=>m.values[p.id])]);unique.set(key,m);}
 const counts=new Map();for(const m of unique.values()){const set=counts.get(m.masterId)||new Set();set.add(C.canonical(m.switches));if(set.size>32)C.fail('VARIANT_BUDGET');counts.set(m.masterId,set);}return [...unique.values()];
}
class RuntimeState extends IdentityState{
 constructor(database=null){super(database);this.entries=freeze([]);this.commands=[];this.cursor=0;this.revision=0;this.tickets=new WeakSet();if(database)database.runtime=this;}
 sync(game){const old=this.state,generation=this.projectGeneration;super.sync(game);const alive=game?.s.units||[];if(old!==this.state||generation!==this.projectGeneration){this.entries=freeze([]);this.commands=[];this.cursor=0;this.revision++;}
  const next=this.entries.filter(e=>alive.some(u=>this.valid(e.ref,u)&&u.hp>0));if(next.length!==this.entries.length){this.entries=freeze(next);const undo=this.commands.slice(0,this.cursor),redo=this.commands.slice(this.cursor),valid=c=>alive.some(u=>this.valid(c.ref,u)&&u.hp>0);this.commands=[...undo.filter(valid),...redo.filter(valid)];this.cursor=undo.filter(valid).length;this.revision++;}
 }
 get history(){return {undo:this.cursor,redo:this.commands.length-this.cursor,commands:this.commands.length,bytes:historyBytes(this.entries,this.commands)};}
 virtual(project=this.database.snapshot,entries=this.entries){if(!entries.some(e=>e.local))return project;return {...project,materialInstances:[...project.materialInstances,...entries.filter(e=>e.local).map(e=>({id:e.id,name:e.id,parentRef:e.parentRef,parameterOverrides:e.parameterOverrides,staticSwitchOverrides:e.staticSwitchOverrides,draftBinding:null,inactiveOverrides:[]}))]};}
 entry(ref){return this.entries.find(e=>refKey(e.ref)===refKey(ref));}
 resolved(unit,project=this.database.snapshot,entries=this.entries){const ref=this.ref(unit),entry=entries.find(e=>refKey(e.ref)===refKey(ref));return entry?material(this.virtual(project,entries),entry.local?{kind:'Instance',id:entry.id}:entry.parentRef):defaultUnitMaterial(project,unit);}
 validate(project,entries=this.entries){
  for(const e of entries){if(![...(this.units||[])].some(u=>u.hp>0&&this.valid(e.ref,u)))C.fail('STALE_RUNTIME');C.resolveParent(project,e.parentRef);if(e.parentRef.kind==='Instance'&&!project.materialInstances.some(v=>v.id===e.parentRef.id))C.fail('RUNTIME_PARENT');}
  C.validateProject(this.virtual(project,entries));for(const e of entries){const m=material(this.virtual(project,entries),e.local?{kind:'Instance',id:e.id}:e.parentRef);if(m.bundle.extensions.alkkagiEditor.pass!=='Surface')C.fail('RUNTIME_PASS');if(project.extensions.alkkagiEditor.enhanced?.bridge.enabled)Bridge.vertex(m.bundle);if(Visual.build(project)?.source(Visual.role([...(this.units||[])].find(u=>this.valid(e.ref,u))))){Bridge.vertex(m.bundle);if(m.bundle.renderSettings.mode==='Blend')C.fail('VISUAL_BLEND_UNSUPPORTED');}}usage(project,entries);return true;
 }
 projectCandidate(project,command,old=this.database.snapshot,entries=this.entries){
  if(command.type!=='commitBinding')return entries;const instance=old.materialInstances.find(v=>v.id===command.id),from=material(old,{kind:'Instance',id:instance.id}),to=material(old,instance.draftBinding.parentRef);if(from.masterId===to.masterId)return entries;
  const map=old.materialMigrationMaps.find(m=>m.mapId===instance.draftBinding.migrationMapId);return freeze(entries.map(e=>e.local&&descends(old,e.parentRef,instance.id)?remapOverrides(e,map):e));
 }
 historyCandidate(command,direction){const from=direction==='undo'?command.runtimeAfter:command.runtimeBefore,to=direction==='undo'?command.runtimeBefore:command.runtimeAfter;if(!from||same(from,to))return this.entries;const result=this.entries.slice(),keys=new Set([...from,...to].map(e=>refKey(e.ref)));for(const key of keys){const a=from.find(e=>refKey(e.ref)===key),b=to.find(e=>refKey(e.ref)===key);if(same(a??null,b??null))continue;const current=result.find(e=>refKey(e.ref)===key);if(![...(this.units||[])].some(u=>this.valid((b||a).ref,u)&&u.hp>0))continue;if(!same(current??null,a??null))C.fail('RUNTIME_HISTORY_CONFLICT');const index=result.indexOf(current);if(index>=0)result.splice(index,1);if(b)result.push(b);}return freeze(result);}
 acceptProject(entries){if(entries&&!same(entries,this.entries)){const changed=new Set([...this.entries,...entries].filter(e=>!same(this.entries.find(v=>refKey(v.ref)===refKey(e.ref))??null,entries.find(v=>refKey(v.ref)===refKey(e.ref))??null)).map(e=>refKey(e.ref)));const undo=this.commands.slice(0,this.cursor).filter(c=>!changed.has(refKey(c.ref))),redo=this.commands.slice(this.cursor).filter(c=>!changed.has(refKey(c.ref)));this.commands=[...undo,...redo];this.cursor=undo.length;this.entries=freeze(entries);this.revision++;}this.trim();}
 prepare(ref,command){
  if(!this.database.editing)C.fail('EDITOR_NOT_PAUSED');const unit=[...(this.units||[])].find(u=>u.hp>0&&this.valid(ref,u));if(!unit)C.fail('STALE_RUNTIME');
  let entry=this.entry(ref),next=this.entries.filter(e=>e!==entry);
  if(command.type==='assign')entry={ref:C.clone(ref),local:false,parentRef:C.clone(command.materialRef)};
  else if(command.type==='clear')entry=null;
  else if(command.type==='create'){
   const parentRef=C.clone(command.parentRef||this.resolved(unit).ref);material(this.database.snapshot,parentRef);let id='runtime_'+ref.unitIncarnation;while(this.database.snapshot.materialInstances.some(v=>v.id===id)||next.some(v=>v.id===id))id+='_';entry={ref:C.clone(ref),id,local:true,parentRef,parameterOverrides:C.clone(command.overrides||{}),staticSwitchOverrides:C.clone(command.switches||{}),draftBinding:null};
  }else{
   if(!entry?.local)C.fail('RUNTIME_INSTANCE_REQUIRED');entry=C.clone(entry);
   if(command.type==='override'){if(command.reset)delete entry.parameterOverrides[command.parameterId];else {const parameter=this.resolved(unit).registry.find(p=>p.id===command.parameterId);if(!parameter)C.fail('PARAMETER_REFERENCE');entry.parameterOverrides[command.parameterId]=C.parameterValue(parameter,command.value);}}
   else if(command.type==='binding')entry.draftBinding=C.clone(command.value);
   else if(command.type==='commitBinding'){
    const candidate=entry.draftBinding;if(!candidate)C.fail('NO_BINDING_CANDIDATE');const old=this.resolved(unit),target=material(this.database.snapshot,candidate.parentRef);if(candidate.baseMasterId!==old.masterId||candidate.baseSchemaHash!==C.schemaHash(this.database.snapshot.masterMaterials.find(m=>m.id===old.masterId),old.schemaRevision)||candidate.baseSemanticRevision!==old.bundle.semanticRevision)C.fail('STALE_BINDING');
    if(target.masterId!==old.masterId){const map=this.database.snapshot.materialMigrationMaps.find(m=>m.mapId===candidate.migrationMapId);if(!map||map.sourceMasterId!==old.masterId||map.targetMasterId!==target.masterId||map.sourceSchemaHash!==candidate.baseSchemaHash||map.targetSchemaHash!==C.schemaHash(this.database.snapshot.masterMaterials.find(m=>m.id===target.masterId),target.schemaRevision))C.fail('MIGRATION_REQUIRED');for(const [id,value]of Object.entries(map.fixedSwitchValues))if(old.switches[id]!==value)C.fail('MIGRATION_FIXED');entry=remapOverrides(entry,map);}
    entry.parentRef=candidate.parentRef;entry.staticSwitchOverrides=candidate.staticSwitchOverrides;entry.draftBinding=null;
   }else C.fail('SESSION_COMMAND');
  }
  if(entry)next.push(entry);this.validate(this.database.snapshot,next);const ticket=freeze({type:'command',ref:C.clone(ref),before:this.entries,after:freeze(next),revision:this.revision,projectRevision:this.database.revision,mode:this.database.modeRevision});if(historyBytes(next,[ticket])>67108864)C.fail('HISTORY_BUDGET');this.tickets.add(ticket);return ticket;
 }
 check(ticket){if(!this.tickets.has(ticket)||ticket.before!==this.entries||ticket.revision!==this.revision||ticket.projectRevision!==this.database.revision||ticket.mode!==this.database.modeRevision||!this.database.editing)C.fail('STALE_SESSION');this.validate(this.database.snapshot,ticket.after);}
 commit(ticket){if(ticket?.type!=='command')C.fail('SESSION_TICKET');this.check(ticket);this.tickets.delete(ticket);
  if(same(ticket.before,ticket.after))return false;this.commands=this.commands.slice(0,this.cursor);this.commands.push({before:ticket.before,after:ticket.after,ref:ticket.ref,serial:++commandSerial});this.entries=ticket.after;this.cursor=this.commands.length;this.revision++;this.trim();return true;}
 execute(ref,command){return this.commit(this.prepare(ref,command));}
 prepareHistory(direction){if(!['undo','redo'].includes(direction))C.fail('HISTORY_DIRECTION');if(!this.database.editing)C.fail('EDITOR_NOT_PAUSED');const index=direction==='undo'?this.cursor-1:this.cursor,command=this.commands[index];if(!command)return null;
  // Only this stone changes; other live stones may have been removed since the command.
  const snapshot=direction==='undo'?command.before:command.after,key=refKey(command.ref),entry=snapshot.find(e=>refKey(e.ref)===key),next=this.entries.filter(e=>refKey(e.ref)!==key);if(entry)next.push(entry);this.validate(this.database.snapshot,next);const ticket=freeze({type:'history',ref:command.ref,before:this.entries,after:freeze(next),revision:this.revision,projectRevision:this.database.revision,mode:this.database.modeRevision,direction});this.tickets.add(ticket);return ticket;}
 commitHistory(ticket){if(ticket?.type!=='history')C.fail('SESSION_TICKET');this.check(ticket);this.tickets.delete(ticket);this.entries=ticket.after;this.cursor+=ticket.direction==='undo'?-1:1;this.revision++;return true;}
 trim(){const db=this.database;if(!db)return;while(db.history.commands+this.commands.length>64||historyBytes([db.snapshot,this.entries],[...db.historyEntries,...this.commands])>67108864){if(db.oldestHistory< (this.commands[0]?.serial??Infinity))db.dropHistory();else if(this.commands.length){this.commands.shift();this.cursor=Math.max(0,this.cursor-1);}else break;}}
 resume(){super.resume();this.commands=[];this.cursor=0;}
}

return {Database,RuntimeState,freeze,historyBytes,editProject,material,defaultUnitMaterial,teamMaterialRefs,sameMaterial,usage,slot,commandClock:()=>commandSerial};
});
