'use strict';
const NativeSceneStart={
  material(material,assets=editorDB.snapshot.assets){
    if(!["MM_Unlit","MM_StandardPBR"].includes(material.masterId)||material.bundle.sourceKind!=="Graph")return NativeSurface.encode(material,assets);
    const values=structuredClone(material.values),images=[];
    if(material.masterId==='MM_StandardPBR')for(const name of ['base_map','metallic_map','roughness_map','ao_map','emissive_map','normal_map','height_map']){
      const key='MM_StandardPBR_'+name,b=values[key];if(!b)continue;
      const d=EditorImages.descriptor(material.assets||assets,b),id=EditorContractCore.sha256(EditorContractCore.canonical([d.view.canonical,d.view.policy,b.sampler]));
      images.push({id,view:d.view,sampler:b.sampler,pixelsBase64:EditorImages.base64(d.decoded.pixels)});values[key]=id;
    }
    return {row:{masterId:material.masterId,values,settings:material.bundle.renderSettings,graph:{...material.bundle.graph,layout:undefined}},images};
  },
  lights(project){
    const world=SceneProject.world(project);
    const lights={ambient:[.18,.18,.18],direction:[4,9,6],directionColor:[2,1.88,1.66],points:[]};
    let directional=false;
    for(const entry of world.values())if(entry.active&&entry.collectionVisible!==false)for(const component of entry.object.components){
      if(!['DirectionalLight','PointLight'].includes(component.type))continue;
      const matrix=SceneProject.componentEntry(entry,component).matrix,color=component.color.map(c=>c*component.intensity);
      if(component.type==='DirectionalLight'){if(!directional){const length=Math.hypot(matrix[4],matrix[5],matrix[6]);if(!length)throw Error('SCENE_LIGHT_DIRECTION');lights.direction=[matrix[4],matrix[5],matrix[6]].map(v=>v/length);lights.directionColor=color;directional=true;}}
      else if(lights.points.length<4)lights.points.push({position:[matrix[12],matrix[13],matrix[14]],color,range:SceneProject.pointLightRange(entry,component),lightThrough:component.lightThrough!==false});
    }
    return lights;
  },
  request(input){
    const project=Array.isArray(input?.sceneObjects),options=project?AlkkagiProject.options(input):input;
    if(project)AlkkagiProject.validate(AlkkagiProject.definition(input),input);
    const settings={mode:options.mode||'normal',difficulty:options.difficulty||'medium',randomPlacement:!!options.randomPlacement,customPriority:!!options.customPriority};
    if(settings.mode==='material')Object.assign(settings,{material:options.material,level:options.level,playerCount:options.startCounts?.P,noise:options.noise,hp:options.hp,resistance:options.resistance,push:options.push,maxSpeed:options.config?.vmax,damping:options.config?.damping,restitution:options.config?.restitution});
    const world=project?SceneProject.world(input):null;
    const placements=project?(AlkkagiProject.definition(input).placements||[]).map(row=>{
      const entry=world.get(row.objectId);if(!entry?.active)throw Error('ALKKAGI_PLACEMENT_TARGET');
      return {side:row.side,number:row.number,x:480+100*entry.matrix[12],y:300+100*entry.matrix[14]};
    }):[];
    return {options,settings,placements,seed:options.seed};
  },
  validate(input){const request=this.request(input);NativeModes.validate(request.options);return NativeHost.call({...request,options:undefined,op:'validate-battle'});},
  build(input){
    const {options,settings,placements}=this.request(input);
    if(!Array.isArray(input?.sceneObjects))return {options,settings,placements,sceneBindings:{meshes:[],stones:[],field:null}};
    const world=SceneProject.world(input);
    const bindings=NativeSceneGameBindings.build(input),meshes=new Map(),images=new Map();
    const surface=value=>{
      const asset=value.mainMesh,hash=asset.metadata.payloadSHA256;meshes.set(hash,asset);
      const colors=value.bindings.map(binding=>{
        const m=binding.material,color=m.masterId==='MM_Unlit'?m.values.MM_Unlit_color:m.values.MM_StandardPBR_color||[1,1,1,1];
        if(!Array.isArray(color)||color.length!==4||color.some(c=>!Number.isFinite(c)||c<0||c>1))throw Error('SCENE_SLOT_COLOR');
        return color.slice(0,3);
      });
      const materials=value.bindings.map(binding=>{
        const encoded=NativeSurface.supported(binding.material)?NativeSurface.encode(binding.material,input.assets):NativeSceneStart.material(binding.material,input.assets);for(const image of encoded.images)images.set(image.id,image);return encoded.row;
      });
      return {mesh:hash,model:value.mainModel,colors,materials};
    };
    const stones=[...(bindings?.stones||[])].map(([key,value])=>{const [side,number]=key.split(':');return {side,number:Number(number),...surface(value)};});
    const field=bindings?.field?surface(bindings.field):null;
    const lights=this.lights(input),asset=NativeAssets.environment(input);
    let environment=null;
    if(NativeAssets.nativeEnvironment(asset)){
      const object=[...world.values()].find(e=>e.active&&e.visible&&e.collectionVisible!==false&&e.object.components.some(c=>c.type==='Skybox'&&c.environmentId===asset.id)).object,component=object.components.find(c=>c.type==='Skybox');
      const inverse=Render3D.inverse(SceneProject.matrix({...SceneProject.transform(),rotation:object.transform.rotation}));
      environment={hash:asset.metadata.sourceSHA256,yaw:component.yaw,intensity:component.intensity,rotationMatrix:[inverse[0],inverse[1],inverse[2],inverse[4],inverse[5],inverse[6],inverse[8],inverse[9],inverse[10]]};
    }
    return {options,settings,placements,sceneBindings:{meshes:[...meshes.values()],stones,field,images:[...images.values()],lights,environment}};
  },
  image:null,key:'',
  overlay(game){
    if(this.overlaySuppressed)return false;
    try{
    const prepared=NativeBattleVisual.prepare(game,{native2D:true},true);if(prepared.error)throw prepared.error;
    const visual={reduced:window.matchMedia('(prefers-reduced-motion: reduce)').matches};
    const key=prepared.key+'|'+game.nativeRevision+'|'+JSON.stringify(appliedGraphics)+'|'+visual.reduced+'|'+game.s.units.map(u=>[u.id,u.x,u.y,u.r].join(',')).join(';');
    if(this.key!==key){
      const frame=nativeFrame(960,600,'2d',true,visual);
      this.frame=frame;this.visual=prepared;
      this.image??=document.createElement('canvas');this.image.width=960;this.image.height=600;
      this.image.getContext('2d').putImageData(new ImageData(new Uint8ClampedArray(frame.pixels.buffer),960,600),0,0);this.key=key;
    }
    ctx.drawImage(this.image,0,0,960,600);return true;
    }catch(error){this.overlaySuppressed=true;this.frame=this.visual=null;renderNotice("Native 외형 대체 표시 · "+error.message,true);return false;}
  },
  linked(game,unit){return !this.overlaySuppressed&&!unit.boss&&game.nativeScene?.roles?.includes(unit.side+':'+unit.number);}
};
