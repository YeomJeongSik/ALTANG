'use strict';
const NativeBattleVisual={
  identities:new WeakMap(),serial:0,encoded:new WeakMap(),encoded2D:new WeakMap(),pickCache:new WeakMap(),skyboxes:new WeakMap(),baseBounds:new WeakMap(),key:'',current:null,
  identity(value){if(!value)return 0;if(!this.identities.has(value))this.identities.set(value,++this.serial);return this.identities.get(value);},
  material(material,unit={mat:'field'},native2D=false){
    if(material.masterId==='legacy'){
      const field=unit.mat==='field',color=Render3D.rgb(field?'#d3bc9c':COLORS[unit.mat||'none'][1]);
      return {masterId:'legacy',color,wood:field,specular:field ? .08 : unit.mat==='rock' ? .06 : unit.mat==='glass' ? .55 : .32,
        shininess:field?12:unit.mat==='rock'?10:unit.mat==='glass'?110:72,reflection:field ? .03 : unit.mat==='rock' ? .04 : unit.mat==='glass' ? .32 : .18,
        emission:unit.mat==='fire'?color.slice(0,3).map(v=>v*.05):[0,0,0]};
    }
    if(native2D||!NativeSurface.builtin(material)){const value=NativeSurface.encode(material);(native2D?this.encoded2D:this.encoded).set(material,value);return {...value.row,castShadow:!native2D&&material.bundle.extensions.alkkagiEditor.shadow.castShadow};}
    if(!NativePreview.supported(material))throw Error('BATTLE_MATERIAL_WEB_PROFILE');
    let value=this.encoded.get(material);if(!value){value=NativeSceneStart.material(material);this.encoded.set(material,value);}
    return {...value.row,castShadow:material.bundle.extensions.alkkagiEditor.shadow.castShadow};
  },
  lightingSupported(game){
    const source=game?.nativeVisualSource;if(!source)return true;
    if(NativeAssets.environment(source)&&!NativeAssets.nativeEnvironment(NativeAssets.environment(source)))return false;
    return ![...SceneProject.world(source).values()].some(e=>e.active&&e.collectionVisible!==false&&e.object.components.some(c=>c.type==='PointLight'&&c.lightThrough===false&&c.intensity>0&&c.color.some(v=>v>0)));
  },
  linked(game,materials){
    const source=game.nativeVisualSource;if(!source)return null;
    const bindings=NativeSceneGameBindings.build(source);if(!bindings)return null;
    const refresh=(value,override=null)=>({...value,bindings:value.bindings.map((binding,i)=>{
      let material=binding.material;try{material=EditorMaterials.material(editorDB.snapshot,material.ref);}catch{}
      return {...binding,material:i===0&&override?override:material};
    })});
    return {field:bindings.field?refresh(bindings.field):null,stone:unit=>{
      const value=!unit.boss&&bindings.stones.get(unit.side+':'+unit.number);return value?refresh(value,materials.overrideUnit?.(unit)):null;
    }};
  },
  views:new Map(),
  prepare(game,visual={},overlay=false){
    const materials=visual.materials||sceneMaterials(),key=[game.nativeGeneration,editorDB.generation,editorDB.revision,editorRuntime.revision,
      this.identity(materials),overlay,!!visual.native2D,game.s.units.map(u=>[u.id,u.mat,u.boss,u.side,u.number].join(':')).join(';')].join('|');
    if(this.key===key)return this.current;
    const backend=visual.native2D?'2d':overlay?'overlay':'3d',cached=this.views.get(backend);
    if(cached?.key===key&&!cached.error){if(!NativeHost.call({op:'battle-visual-use',generation:game.nativeGeneration,key}).used)NativeHost.call({op:'battle-visual',generation:game.nativeGeneration,key,definition:cached.definition});this.key=key;this.current=cached;return cached;}
    const linked=this.linked(game,materials),plan=materials.visualPlan,meshes=new Map(),images=new Map(),descriptors=new Map();
    const encode=(descriptor,material,unit,medium=false)=>{
      const model=Array.from(descriptor?descriptor.mainModel:Render3D.identity());
      if(!descriptor&&unit.mat==='field'){model[0]=4.32;model[5]=.18;model[10]=2.52;}
      const bindings=descriptor?.bindings||[{slot:'Surface',material}],rows=bindings.map(binding=>{
        const row=this.material(binding.material,unit,visual.native2D),encoded=(visual.native2D?this.encoded2D:this.encoded).get(binding.material);for(const image of encoded?.images||[])images.set(image.id,image);return row;
      });
      if(descriptor)meshes.set(descriptor.mainMesh.metadata.payloadSHA256,descriptor.mainMesh);
      return {...(descriptor?{mesh:descriptor.mainMesh.metadata.payloadSHA256}:{geometry:unit.mat==='field'?'field':medium?'stoneMedium':'stone'}),model,
        sceneModel:!!descriptor?.sceneModel,colors:rows.map(row=>(row.color||[1,1,1]).slice(0,3)),materials:rows};
    };
    const data={key,descriptors,linked,materials,field:null,definition:null,error:null};
    try{
      const stones=[];
      for(const unit of game.s.units){
        const authored=linked?.stone(unit);if(overlay&&!authored)continue;
        const high=authored||(plan?VisualDescriptor.resolve(plan,unit,Render3D.identity(),'High',{baseMaterial:materials.baseUnit(unit),overrideMaterial:materials.overrideUnit(unit)}):null);
        const medium=authored?{...authored.medium,bindings:authored.bindings}:(plan?VisualDescriptor.resolve(plan,unit,Render3D.identity(),'Medium',{baseMaterial:materials.baseUnit(unit),overrideMaterial:materials.overrideUnit(unit)}):null);
        descriptors.set(unit.id,{high,medium});
        stones.push({id:unit.id,...encode(high,materials.unit(unit),unit),medium:encode(medium,materials.unit(unit),unit,true)});
      }
      data.field=linked?.field||(plan?VisualDescriptor.resolve(plan,{mat:'field'},Render3D.identity(),'High',{baseMaterial:materials.field}):null);
      const field=overlay&&!linked?.field?null:encode(data.field,materials.field,{mat:'field'});
      data.definition={meshes:[...meshes.values()],images:[...images.values()],stones,field};
      NativeHost.call({op:'battle-visual',generation:game.nativeGeneration,key,definition:data.definition});
    }catch(error){data.error=error;}
    this.views.set(backend,data);this.key=key;this.current=data;return data;
  },
  install(view,game,frame,data,display=game){
    if(frame.generation!==game.nativeGeneration||game.s.units.some(u=>frame.models[String(u.id)]?.length!==16))return false;
    view.nativeVisualState=data;view.visualField=data.field;view.units=display.s.units;view.currentGame=game;view.sceneMaterials=data.materials;view.materialFallback=null;view.bridgeStatus='disabled';view.tagEffects=false;view.materialTime=display.s.clock;
    view.unitModels.clear();view.displayMeshes.clear();view.visualDescriptors??=new Map();view.visualDescriptors.clear();
    for(const unit of game.s.units){
      const matrix=new Float32Array(frame.models[String(unit.id)]),descriptor=data.descriptors.get(unit.id)?.[frame.lods[String(unit.id)]?'medium':'high'];
      view.unitModels.set(unit,matrix);view.displayMeshes.set(unit.id,descriptor?.mainCPU||(frame.lods[String(unit.id)]?view.stoneLowCPU:view.stoneCPU));
      const shown=display.s.units.find(u=>u.id===unit.id);if(shown)view.unitModels.set(shown,matrix);
      if(descriptor)view.visualDescriptors.set(unit.id,{...descriptor,mainLOD:frame.lods[String(unit.id)]?'Medium':'High',mainModel:matrix,mainBounds:SceneProject.bounds({matrix},descriptor.mainMesh.data.bounds)});
    }
    return true;
  },
  webLinked(view,game){
    if(!game?.nativeBaseline)return;
    const lights=game.nativeVisualSource?NativeSceneStart.lights(game.nativeVisualSource):null;
    view.pbrLights=lights?{direction:lights.direction,color:lights.directionColor,points:lights.points}:null;view.scenePointSampling=false;
    const linked=this.linked(game,view.sceneMaterials);if(!linked)return;
    for(const unit of game.s.units){const source=linked.stone(unit);if(!source)continue;
      const move=Render3D.identity();move[12]=(unit.x-480)*.01;move[14]=(unit.y-300)*.01;
      const deformation=Render3D.stoneModel({...unit,x:480,y:300},!!view.nativeReduced);for(let i=0;i<12;i++)deformation[i]/=unit.r*.01;
      const model=Render3D.multiply(Render3D.multiply(move,deformation),source.mainModel);
      const descriptor={...source,mainModel:model,shadowModel:model,shadowMesh:source.mainMesh,mainLOD:'High',normalMatrix:Render3D.normalMatrix(model),
        mainBounds:SceneProject.bounds({matrix:model},source.mainMesh.data.bounds),shadowBounds:SceneProject.bounds({matrix:model},source.mainMesh.data.bounds)};
      view.visualDescriptors.set(unit.id,descriptor);view.displayMeshes.set(unit.id,source.mainCPU);view.unitModels.set(unit,model);
    }
    if(linked.field){const source=linked.field;view.visualField={...source,nativeLinked:true,mainLOD:'High',shadowModel:source.mainModel,shadowMesh:source.mainMesh,normalMatrix:Render3D.normalMatrix(source.mainModel),
      mainBounds:SceneProject.bounds({matrix:source.mainModel},source.mainMesh.data.bounds),shadowBounds:SceneProject.bounds({matrix:source.mainModel},source.mainMesh.data.bounds)};}
    view.visualShadowKey+='|'+editorDB.revision+'|'+game.nativeRevision;
  },
  webShadows(view,game){
    if(!game?.nativeVisualSource||!view.pbrLights)return;
    const R=Render3D,draws=[];
    const append=(descriptor,mesh,cpu,model,material,key)=>{
      if(descriptor){mesh=view.sceneMesh(descriptor.shadowMesh);model=descriptor.shadowModel;cpu=mesh.cpu;}
      let local=cpu&&this.baseBounds.get(cpu);if(!local){local={min:[Infinity,Infinity,Infinity],max:[-Infinity,-Infinity,-Infinity]};if(cpu)for(let i=0;i<cpu.data.length;i+=12)for(let j=0;j<3;j++){local.min[j]=Math.min(local.min[j],cpu.data[i+j]);local.max[j]=Math.max(local.max[j],cpu.data[i+j]);}else local={min:[-1,-1,-1],max:[1,1,1]};if(cpu)this.baseBounds.set(cpu,local);}
      const bounds=descriptor?.shadowBounds||SceneProject.bounds({matrix:model},local);
      const batches=cpu?.drawBatches||[{slotId:'Surface',indexCount:mesh.count,indexOffset:0,hasUV0:true,hasTangentFrame:true}];
      for(const batch of batches){const m=descriptor?descriptor.bindings.find(b=>b.slot===batch.slotId).material:material;
        draws.push({mesh:{...mesh,indexType:mesh.indexType||view.gl.UNSIGNED_SHORT,indexSize:mesh.indexSize||2},e:{matrix:model},batch,material:m,bounds,meshKey:descriptor?descriptor.shadowMesh.metadata.payloadSHA256:key});}
    };
    const field=R.identity();field[0]=4.32;field[5]=.18;field[10]=2.52;
    append(view.visualField,view.field,view.resources.meshes?.field,field,view.sceneMaterials.field,'field');
    for(const unit of game.s.units)append(view.visualDescriptors.get(unit.id),view.stone,view.stoneCPU,view.unitModels.get(unit),view.sceneMaterials.unit(unit),'stone:'+unit.id);
    // Refit the directional projection too; a Web fallback must keep the authored light direction.
    if(view.shadow&&(!view.debugMode||view.debugMode==='lit')){
      const direction=view.pbrLights.direction,light=R.lookAt(direction,[0,0,0],Math.abs(direction[1])>.999?[0,0,1]:[0,1,0]);
      const boxes=draws.map(d=>SceneProject.bounds({matrix:light},d.bounds)),lo=[0,1,2].map(i=>Math.min(...boxes.map(b=>b.min[i]))),hi=[0,1,2].map(i=>Math.max(...boxes.map(b=>b.max[i])));
      light[14]=-hi[2]-1;view.lightVP=R.multiply(R.ortho(lo[0]-.01,hi[0]+.01,lo[1]-.01,hi[1]+.01,.01,Math.max(hi[2]-lo[2]+2,Math.hypot(hi[0]-lo[0],hi[1]-lo[1])*2+20)),light);
      const key=JSON.stringify([view.contextGeneration,view.shadow.size,Array.from(view.lightVP),draws.map(d=>[d.meshKey,Array.from(d.e.matrix),view.shadowSignature(d.material)])]);
      if(view.nativeWebShadowKey!==key){const gl=view.gl;gl.bindFramebuffer(gl.FRAMEBUFFER,view.shadow.frame);gl.viewport(0,0,view.shadow.size,view.shadow.size);gl.enable(gl.DEPTH_TEST);gl.depthMask(true);gl.disable(gl.BLEND);gl.clear(gl.DEPTH_BUFFER_BIT);for(const d of draws)if(d.material.bundle.extensions.alkkagiEditor.shadow.castShadow)view.drawSceneBatch(d,true);view.nativeWebShadowKey=key;}
      view.shadowKey=key;
    }
    view.prepareScenePointShadows(draws,!!view.debugMode&&view.debugMode!=='lit');
  },
  fieldSelection(view){
    const d=view.visualField,cpu=d.mainCPU,data=[],tagged=view.tagEffects;view.tagEffects=false;
    try{for(let i=0;i<cpu.indices.length;i+=3){const points=[0,1,2].map(c=>Render3D.transform(d.mainModel,[...cpu.data.slice(cpu.indices[i+c]*12,cpu.indices[i+c]*12+3),1]).slice(0,3));
      const [a,b,c]=points;if((b[2]-a[2])*(c[0]-a[0])-(b[0]-a[0])*(c[2]-a[2])>1e-8)view.triangle(data,...points,[.2,.9,.65,.35]);}
      view.batch(data);
    }finally{view.tagEffects=tagged;}
  },
  skybox(view,game){
    view.nativeOpticalEnvironment=null;
    let source=game?.nativeVisualSource;if(!view.drawSkybox)return;
    if(!NativeAssets.environment(source)){
      if(this.defaultSkyboxAsset&&!view.environmentTextures?.has(this.defaultSkyboxAsset.metadata.sourceSHA256)){
        try{EditorHDRI.decoded(this.defaultSkyboxAsset);}catch{this.defaultSkyboxAsset=null;this.defaultSkyboxJob=null;}
      }
      if(!this.defaultSkyboxJob)this.defaultSkyboxJob=fetch('environments/autumn_field_puresky_2k.exr').then(r=>{if(!r.ok)throw Error('DEFAULT_SKYBOX_FILE');return r.arrayBuffer();}).then(bytes=>sourceNativeEnvironmentImport(new Uint8Array(bytes),'autumn_field_puresky_2k.exr',()=>{})).then(asset=>{
        const object=SceneProject.object('default_battle_skybox');object.components=[{id:'skybox',type:'Skybox',environmentId:asset.id,yaw:0,intensity:1,rotation:[0,0,0]}];
        this.defaultSkyboxAsset=asset;this.defaultSkyboxObject=object;boardDirty=true;
      }).catch(error=>renderNotice('기본 Skybox 준비 실패 · '+error.message,true));
      if(!this.defaultSkyboxAsset)return;
      const project=editorDB.snapshot;source={...project,assets:[...project.assets.filter(a=>a.id!==this.defaultSkyboxAsset.id),this.defaultSkyboxAsset],sceneObjects:[this.defaultSkyboxObject]};
    }
    let project=this.skyboxes.get(source);
    if(!project){
      const objects=[...SceneProject.world(source).values()].filter(e=>e.active&&e.visible&&e.collectionVisible!==false)
        .filter(e=>e.object.components.some(c=>c.type==='Skybox')).map(e=>({...e.object,parentId:null,active:true,visible:true,components:e.object.components.filter(c=>c.type==='Skybox')}));
      project={...source,sceneObjects:objects,extensions:{...source.extensions,alkkagiEditor:{...source.extensions.alkkagiEditor,sceneCollections:[]}}};this.skyboxes.set(source,project);
    }
    if(!project.sceneObjects.length)return;
    for(const object of project.sceneObjects)for(const component of object.components){const asset=project.assets.find(a=>a.id===component.environmentId);if(asset)view.environmentTexture(asset);}
    view.drawSkybox(project);
  },
  hit(ray,cpu,matrix,asset=null){
    if(!ray||!cpu||!matrix)return null;const inverse=Render3D.inverse(matrix);if(!inverse)return null;
    const origin=Render3D.transform(inverse,[...ray.origin,1]).slice(0,3),direction=Render3D.transform(inverse,[...ray.direction,0]).slice(0,3),length=Math.hypot(...direction);
    if(!length)return null;const local={origin,direction:direction.map(v=>v/length)};
    if(asset){let geometry=this.pickCache.get(asset);if(geometry===undefined){try{geometry=SceneCollision.fromMesh(asset.data);}catch{geometry=null;}this.pickCache.set(asset,geometry);}
      if(geometry){const hit=SceneCollision.ray(geometry,local,true);return hit?hit.distance/length:null;}}
    let distance=Infinity;for(let i=0;i<cpu.indices.length;i+=3){const points=[0,1,2].map(c=>cpu.data.slice(cpu.indices[i+c]*12,cpu.indices[i+c]*12+3)),hit=Render3D.triangleHit(local,...points);if(hit!==null)distance=Math.min(distance,hit/length);}
    return Number.isFinite(distance)?distance:null;
  },
  pick(view,x,y){
    const ray=Render3D.ray(view.invVP,view.canvas.getBoundingClientRect(),x,y);if(!ray)return null;let best=Infinity,id=null;
    for(const unit of view.units){const descriptor=view.visualDescriptors?.get(unit.id),hit=this.hit(ray,view.displayMeshes.get(unit.id),view.unitModels.get(unit),descriptor?.mainMesh);if(hit!==null&&hit<best){best=hit;id=unit.id;}}
    const field=view.nativeVisualState?.field||view.visualField;
    const floor=field?this.hit(ray,field.mainCPU,field.mainModel,field.mainMesh):null;
    if(floor!==null&&floor<best-1e-5)return null;
    if(!field){const point=Render3D.planePoint(ray);if(point&&point.x>=48&&point.x<=912&&point.y>=48&&point.y<=552&&-ray.origin[1]/ray.direction[1]<best-1e-5)return null;}
    return id;
  },
  pick2D(game,point){
    const frame=NativeSceneStart.frame,data=NativeSceneStart.visual;
    if(!frame||frame.generation!==game.nativeGeneration)return [...game.s.units].reverse().find(u=>Math.hypot(point.x-u.x,point.y-u.y)<=u.r)||null;
    if(frame.surfaceCount!==undefined){const top=[...game.s.units].reverse().find(u=>!frame.models[String(u.id)]&&Math.hypot(point.x-u.x,point.y-u.y)<=u.r);if(top)return top;}
    const ray={origin:[(point.x-480)*.01,1000,(point.y-300)*.01],direction:[0,-1,0]};let best=Infinity,selected=null;
    for(const unit of game.s.units){
      const matrix=frame.models[String(unit.id)],descriptor=data.descriptors.get(unit.id)?.[frame.lods[String(unit.id)]?'medium':'high'];
      if(matrix&&descriptor){const distance=this.hit(ray,descriptor.mainCPU,matrix,descriptor.mainMesh);if(distance!==null&&distance<best){best=distance;selected=unit;}}
      else if(Math.hypot(point.x-unit.x,point.y-unit.y)<=unit.r&&best===Infinity)selected=unit;
    }
    if(selected&&frame.models[String(selected.id)]&&data.field){const floor=this.hit(ray,data.field.mainCPU,data.field.mainModel,data.field.mainMesh);if(floor!==null&&floor<best-1e-5)return null;}
    return selected;
  }
};
