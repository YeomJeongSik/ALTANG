'use strict';
// Optional Native Web document feature. Old Web readers reject the unknown schema member.
const NativeSceneGameBindings={
  cache:new WeakMap(),
  contents(project){
    const finder=project.extensions?.alkkagiEditor?.finder;
    return new Set([project,...(finder?.levels||[]).flatMap(level=>[level.savedContent,level.initialContent]),finder?.gamePin?.content].filter(Boolean));
  },
  hasBindings(project){return [...this.contents(project)].some(content=>content.gameSettings?.alkkagi?.sceneBindings);},
  validate(project){
    for(const content of this.contents(project))this.validateContent(project,content);
  },
  validateContent(project,content){
    const config=content.gameSettings?.alkkagi?.sceneBindings;if(!config)return;
    const fail=()=>{throw Error('NATIVE_SCENE_BINDINGS_REFERENCE');};
    if(project.schemaVersion<2||![1,2,3].includes(config.version)||!Object.hasOwn(config,'fieldObjectId')||Object.keys(config).some(k=>!['version','fieldObjectId',...(config.version===3?['stoneObjectIds']:[])].includes(k)))fail();
    if(config.version===3){
      if(!Array.isArray(config.stoneObjectIds)||new Set(config.stoneObjectIds).size!==config.stoneObjectIds.length||config.stoneObjectIds.some(id=>!(content.gameSettings.alkkagi.placements||[]).some(p=>p.objectId===id)))fail();
    }
    if(config.version===1&&config.fieldObjectId===null)fail();
    if(config.fieldObjectId!==null&&typeof config.fieldObjectId!=='string')fail();
    if(config.fieldObjectId!==null&&!content.sceneObjects.some(o=>o.id===config.fieldObjectId))fail();
    const contentProject={...project,sceneObjects:content.sceneObjects,gameSettings:content.gameSettings,extensions:{...project.extensions,alkkagiEditor:{...project.extensions.alkkagiEditor,enhanced:{...project.extensions.alkkagiEditor.enhanced,bridge:content.bridge||project.extensions.alkkagiEditor.enhanced?.bridge}}}};
    const world=SceneProject.world(contentProject),assets=new Map(project.assets.map(a=>[a.id,a])),lods=VisualBridge.backgroundLODs(contentProject,contentProject.extensions.alkkagiEditor.enhanced?.bridge||{});
    const d=content.gameSettings.alkkagi,models=new Set(this.modelIds(d));
    if(config.fieldObjectId&&(d.placements||[]).some(row=>row.objectId===config.fieldObjectId))throw Error('NATIVE_SCENE_BINDINGS_DUAL_ROLE · 전장과 돌은 서로 다른 객체를 사용하세요.');
    if(config.fieldObjectId!==null)this.model(contentProject,world,assets,lods,config.fieldObjectId,false);
    for(const row of d.placements||[])if(models.has(row.objectId))this.model(contentProject,world,assets,lods,row.objectId,true);
  },
  eligible(entry){return entry?.active&&entry.visible&&entry.object.components.filter(component=>component.type==='MeshRenderer').length===1&&!entry.object.components.some(component=>['Skin','Armature'].includes(component.type));},
  counts(d){const n=d.newGame;return n.startMode==='material'?{P:n.custom.startCounts.P,E:n.localTwoPlayer?n.custom.startCounts.E:2}:{P:3,E:n.startMode==='boss'&&!n.localTwoPlayer?0:3};},
  modelIds(d){return d.sceneBindings?.version===3?d.sceneBindings.stoneObjectIds.slice():d.sceneBindings?(d.placements||[]).map(p=>p.objectId):[];},
  reconcile(project,settings,confirm){
    if(settings.runtimeKind!=='alkkagi'||!settings.alkkagi)return settings;
    const d=settings.alkkagi,counts=this.counts(d),removed=(d.placements||[]).filter(p=>p.number>counts[p.side]);
    if(!removed.length)return settings;
    if(!confirm('새 모드에서 없는 돌 연결 '+removed.map(p=>p.side+p.number).join(', ')+'을 함께 해제합니다. 한 Undo로 복원할 수 있습니다. 계속할까요?'))return null;
    const next=EditorContractCore.clone(settings);next.alkkagi.placements=d.placements.filter(p=>!removed.includes(p));
    if(next.alkkagi.sceneBindings?.version===3)next.alkkagi.sceneBindings.stoneObjectIds=next.alkkagi.sceneBindings.stoneObjectIds.filter(id=>next.alkkagi.placements.some(p=>p.objectId===id));
    return next;
  },
  pending:[],
  links(definition, commands){
    let field=definition.sceneBindings?.fieldObjectId||null,placements=definition.placements?.slice();
    const models=new Set(this.modelIds(definition));
    for(const {operation,side,number,objectId} of commands){
      if(operation==='field-bind')field=objectId;
      else if(operation==='field-unbind')field=null;
      else if(operation==='clear'){field=null;placements=undefined;models.clear();}
      else{
        const bind=operation!=='stone-unbind';
        placements=(placements||[]).filter(row=>{
          if((row.side===side&&row.number===number)||(bind&&row.objectId===objectId)){models.delete(row.objectId);return false;}
          return true;
        });
        if(bind)placements.push({objectId,side,number});
        if(operation==='stone-bind')models.add(objectId);
      }
    }
    return {field,placements,models};
  },
  reset(){
    this.uiProject=null;this.uiLevel=null;this.uiSelection=null;this.uiRole='';this.uiStone=null;this.uiField=null;this.uiMode='';this.pending=[];this.pendingSource=null;this.batch=false;
  },
  controls(project,selected){
    const level=project.extensions.alkkagiEditor.finder?.activeLevelId;
    if(this.uiProject!==project.projectId||this.uiLevel!==level){
      this.uiProject=project.projectId;this.uiLevel=level;this.uiSelection=null;this.uiRole='';this.uiStone=null;this.uiField=null;this.uiMode='';this.pending=[];this.batch=false;
    }
    if(project.gameSettings.runtimeKind!=='alkkagi')return null;
    const stale=this.pending.length&&this.pendingSource!==project;
    const d=AlkkagiProject.definition(project),world=SceneProject.world(project),counts=this.counts(d);
    const {field,placements=[],models}=this.links(d,stale?[]:this.pending);
    const escape=value=>String(value).replace(/[&<>"']/g,char=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[char]));
    const name=id=>world.get(id)?.object.name||id||'연결 없음';
    const status=row=>{
      if(!row)return '연결 없음';
      const entry=world.get(row.objectId),model=models.has(row.objectId);
      return name(row.objectId)+' · '+(!entry?'객체 없음':!entry.active?'비활성':model&&!this.eligible(entry)?'숨김/모델 미지원':model?'모델+위치':'위치 전용')
        +(entry?' · ('+(480+100*entry.matrix[12]).toFixed(1)+', '+(300+100*entry.matrix[14]).toFixed(1)+')':'');
    };
    const selection=selected.length===1?selected[0]:'';
    if(this.uiSelection!==selection){
      this.uiSelection=selection;this.uiField=null;this.uiStone=null;this.uiMode='';
      const linked=placements.find(row=>row.objectId===selection);
      if(linked)this.uiRole=linked.side+':'+linked.number;
      if(selection&&selection!==field)this.uiStone=selection;
      if(this.eligible(world.get(selection))&&!linked)this.uiField=selection;
    }
    const keys=new Set(['P','E'].flatMap(side=>Array.from({length:counts[side]},(_,i)=>side+':'+(i+1))));
    const rows=new Map(placements.map(row=>[row.side+':'+row.number,row]));
    for(const key of rows.keys())keys.add(key);
    if(!keys.has(this.uiRole))this.uiRole=keys.values().next().value;
    const row=rows.get(this.uiRole),stoneId=this.uiStone??row?.objectId??'',fieldId=this.uiField??field??'';
    const mode=this.uiMode||(row&&!models.has(row.objectId)?'position':'model');
    const options=(id,objects)=>'<option value="">객체 선택</option>'+objects.map(o=>'<option value="'+escape(o.id)+'" '+(o.id===id?'selected':'')+'>'+escape(o.name)+'</option>').join('');
    const toggle=(kind,on,disabled)=>'<label>연결<input type="checkbox" id="scene-native-'+kind+'-toggle" aria-label="'+(kind==='field'?'전장':'돌')+' 연결" '+(on?'checked ':'')+(stale||disabled?'disabled':'')+'></label>';
    const fieldOn=!!field&&field===fieldId,stoneOn=!!row&&row.objectId===stoneId&&(mode==='model')===models.has(stoneId);
    const fieldPanel=toggle('field',fieldOn,!fieldOn&&!this.eligible(world.get(fieldId)))
      +'<label>전장 객체<select id="scene-native-field-object">'+options(fieldId,project.sceneObjects.filter(o=>o.id===field||this.eligible(world.get(o.id))))+'</select></label>'
      +'<p>연결된 전장 · <output id="scene-native-field-binding">'+escape(name(field))+'</output> · High 고정</p>';
    const roles=[...keys].map(key=>{const [side,number]=key.split(':');return '<option value="'+key+'" '+(key===this.uiRole?'selected':'')+'>'+(side==='P'?'아군 ':'적군 ')+number+(Number(number)>counts[side]?' [모드 밖]':'')+' · '+escape(status(rows.get(key)))+'</option>';}).join('');
    const stonePanel=toggle('stone',stoneOn,!stoneOn&&!(mode==='model'?this.eligible(world.get(stoneId)):world.get(stoneId)?.active))
      +'<label>돌 번호<select id="scene-native-stone-role">'+roles+'</select></label>'
      +'<label>돌 객체<select id="scene-native-stone-object">'+options(stoneId,project.sceneObjects.filter(o=>o.id===row?.objectId||world.get(o.id)?.active))+'</select></label>'
      +'<label>연결 방식<select id="scene-native-stone-mode"><option value="model">모델과 위치</option><option value="position" '+(mode==='position'?'selected':'')+'>위치만</option></select></label>'
      +'<label>여러 연결 모아 적용<input id="scene-native-binding-batch" type="checkbox" '+(this.batch?'checked':'')+'></label>'
      +'<button data-scene="native-alkkagi-clear" '+(field||placements.length?'':'disabled')+'>전체 연결 해제</button>'
      +'<p id="scene-native-binding-pending">'+(stale?'원본 변경 · 후보를 취소 후 다시 구성하세요. ':'')+'연결 후보 '+this.pending.length+'개 · '+escape(this.pending.map(p=>p.operation+' '+(p.side||'')+(p.number||'')+' '+(p.objectId?name(p.objectId):'')).join(' / '))+'</p>'
      +'<button data-scene="native-alkkagi-batch-apply" '+(this.pending.length&&!stale?'':'disabled')+'>연결 일괄 적용</button><button data-scene="native-alkkagi-batch-cancel" '+(this.pending.length?'':'disabled')+'>연결 후보 취소</button>';
    return {field:fieldPanel,stone:stonePanel};
  },
  edit(project,command){
    if(project.gameSettings?.runtimeKind!=='alkkagi')throw Error('게임 종류를 알까기로 선택하세요.');
    const commands=command.operation==='batch'?command.commands:[command];
    if(!Array.isArray(commands)||!commands.length||commands.length>128)throw Error('연결 후보는 1~128개를 사용하세요.');
    let next=project,checkModels=false;
    const settings=EditorContractCore.clone(project.gameSettings),d=EditorContractCore.clone(AlkkagiProject.definition(project));settings.alkkagi=d;
    for(const item of commands){
      if(!['stone-bind','stone-position-bind','stone-unbind','field-bind','field-unbind','clear'].includes(item.operation))throw Error('NATIVE_SCENE_BINDINGS_COMMAND');
      const binds=item.operation.endsWith('-bind'),positionOnly=item.operation==='stone-position-bind';
      if(binds){
        const entry=SceneProject.world(project).get(item.objectId);
        if(positionOnly?!entry?.active:!this.eligible(entry))throw Error((item.side||'전장')+(item.number||'')+' · '+(entry?.object.name||'객체 없음')+' · '+(positionOnly?'활성 객체':'표시된 정적 MeshRenderer 객체')+'를 선택하세요.');
        if(!positionOnly)checkModels=true;
      }
      if(item.operation.startsWith('stone-')&&(!['P','E'].includes(item.side)||!Number.isInteger(item.number)||item.number<1||item.number>10))throw Error('돌 진영과 번호를 선택하세요.');
    }
    const {field,models,placements}=this.links(d,commands);
    if(placements)d.placements=placements;else delete d.placements;
    if(field&&(d.placements||[]).some(row=>row.objectId===field))throw Error('전장과 돌은 서로 다른 Scene 객체를 선택하세요.');
    if(field||models.size){
      if(project.schemaVersion===1)next=EnhancedProject.migrate(project,EnhancedProject.schemas(EDITOR_DATA.schemas,EditorEnhancedSchema),{confirm:command.confirmMigration===true});
      d.sceneBindings={version:3,fieldObjectId:field,stoneObjectIds:[...models]};
    }else delete d.sceneBindings;
    next={...next,gameSettings:settings};
    try{AlkkagiProject.create(next,AlkkagiCore.Game,SceneProject.world(next));}catch(error){throw Error(error.message+' · 모드 밖 연결/위치 겹침을 확인하세요. 여러 역할은 모아 적용할 수 있습니다.');}
    if(checkModels)this.build(next);
    return next;
  },
  model(project,world,assets,manualLODs,id,stone){
      const entry=world.get(id),components=entry?.object.components.filter(c=>c.type==='MeshRenderer');
      if(!entry?.active||!entry.visible||components.length!==1)throw Error('NATIVE_SCENE_BINDINGS_TARGET · '+(entry?.object.name||id)+' · 활성/표시/MeshRenderer를 확인하거나 연결을 해제하세요.');
      if(entry.object.components.some(c=>['Skin','Armature'].includes(c.type)))throw Error('NATIVE_SCENE_BINDINGS_STATIC_ONLY');
      const component=components[0],model=Array.from(SceneProject.componentEntry(entry,component).matrix);
      if(stone){model[12]-=entry.matrix[12];model[14]-=entry.matrix[14];}
      Render3D.normalMatrix(model);
      const lods=manualLODs.get(id),high=assets.get(component.meshId),medium=stone?(lods?.Medium?.asset||high):high;
      if(high?.kind!=='Mesh'||medium?.kind!=='Mesh'||EditorContractCore.canonical(high.data.slots.map(s=>s.id))!==EditorContractCore.canonical(medium.data.slots.map(s=>s.id)))throw Error('NATIVE_SCENE_BINDINGS_MESH_LAYOUT');
      const bindings=high.data.slots.map(s=>{
        const value=EditorMaterials.material(project,component.materialAssignments[s.id]||project.engineSettings.defaultMaterialRef);
        if(!(value.bundle.sourceKind==='Graph'&&['MM_Unlit','MM_StandardPBR'].includes(value.masterId)&&!(value.masterId==='MM_Unlit'&&value.bundle.renderSettings.mode!=='Opaque'))&&!NativeSurface.supported(value))throw Error('NATIVE_SCENE_BINDINGS_MATERIAL_PROFILE · '+entry.object.name);
        return {slot:s.id,material:value};
      });
      return {high,medium,model,bindings};
  },
  build(project){
    if(!project?.gameSettings?.alkkagi?.sceneBindings)return null;
    const stable=EditorContractCore.deepImmutable(project);if(stable&&this.cache.has(project))return this.cache.get(project);this.validate(project);
    const world=SceneProject.world(project),assets=new Map(project.assets.map(a=>[a.id,a])),meshes=new Map(),manualLODs=VisualBridge.backgroundLODs(project,project.extensions.alkkagiEditor.enhanced?.bridge||{});
    const descriptor=(id,stone)=>{
      const {high,medium,model,bindings}=this.model(project,world,assets,manualLODs,id,stone);
      const levels={High:{asset:high,cpu:VisualDescriptor.mesh(high)},Medium:{asset:medium,cpu:VisualDescriptor.mesh(medium)}};meshes.set(id,levels);
      return {mainMesh:high,mainCPU:levels.High.cpu,mainModel:model,sceneModel:stone,medium:{mainMesh:medium,mainCPU:levels.Medium.cpu,mainModel:model,sceneModel:stone},bindings};
    };
    const stones=new Map();for(const p of (AlkkagiProject.definition(project).placements||[]).filter(p=>this.modelIds(AlkkagiProject.definition(project)).includes(p.objectId))){const value=descriptor(p.objectId,true);value.medium.bindings=value.bindings;stones.set(p.side+':'+p.number,value);}
    const fieldId=project.gameSettings.alkkagi.sceneBindings.fieldObjectId,field=fieldId===null?null:descriptor(fieldId,false);if(field)field.medium.bindings=field.bindings;
    const result={stones,field,meshes};if(stable)this.cache.set(project,result);return result;
  }
};
AlkkagiProject.definitionSchema.properties.sceneBindings={type:'object',properties:{version:{enum:[1,2,3]},stoneObjectIds:{type:'array',maxItems:20,items:{type:'string',minLength:1,maxLength:128}},fieldObjectId:{oneOf:[{type:'string',minLength:1,maxLength:128},{type:'null'}]}},required:['version','fieldObjectId'],additionalProperties:false};
const nativeOriginalSceneCommand=SceneProject.command;
SceneProject.command=function(project,command){
  if(command.action!=='native-alkkagi-binding')return nativeOriginalSceneCommand.apply(this,arguments);
  const binding=NativeSceneGameBindings.edit(project,command);
  return nativeOriginalSceneCommand.call(this,binding,{action:'settings',value:binding.gameSettings});
};
const nativeOriginalDatabaseValidate=EditorMaterials.Database.prototype.validate;
EditorMaterials.Database.prototype.validate=function(project){const result=nativeOriginalDatabaseValidate.call(this,project);NativeSceneGameBindings.validate(project);return result;};
// The original portable HTML scaffold has no Native binding renderer. Keep its rejection explicit.
if(typeof addEventListener==='function')addEventListener('DOMContentLoaded',()=>{
  const html=exportProjectHTML,portable=exportProjectPortability,asyncExport=exportProjectFile;
  const check=()=>{if(NativeSceneGameBindings.hasBindings(editorDB.snapshot))throw Error('Scene 연결이 있는 문서는 현재 HTML로 내보낼 수 없습니다.');};
  exportProjectHTML=function(...args){check();return html.apply(this,args);};
  exportProjectPortability=function(...args){check();return portable.apply(this,args);};
  exportProjectFile=async function(...args){try{check();}catch(error){projectStatus(error.message);return null;}return asyncExport.apply(this,args);};
});
