'use strict';
const NativeSceneStart={
  build(input){
    if(!Array.isArray(input?.sceneObjects))return {options:input,placements:[],sceneBindings:{meshes:[],stones:[],field:null}};
    const options=AlkkagiProject.options(input),definition=AlkkagiProject.definition(input),world=SceneProject.world(input);
    AlkkagiProject.validate(definition,input);
    const placements=(definition.placements||[]).map(row=>{
      const entry=world.get(row.objectId);if(!entry?.active)throw Error('ALKKAGI_PLACEMENT_TARGET');
      return {side:row.side,number:row.number,x:480+100*entry.matrix[12],y:300+100*entry.matrix[14]};
    });
    const settings={mode:options.mode,difficulty:options.difficulty};
    if(options.mode==='material')Object.assign(settings,{
      material:options.material,level:options.level,playerCount:options.startCounts.P,noise:options.noise,
      hp:options.hp,resistance:options.resistance,push:options.push,maxSpeed:options.config.vmax,
      damping:options.config.damping,restitution:options.config.restitution
    });
    const bindings=NativeSceneGameBindings.build(input),meshes=new Map();
    const surface=value=>{
      const asset=value.mainMesh,hash=asset.metadata.payloadSHA256;meshes.set(hash,asset);
      const colors=value.bindings.map(binding=>{
        const m=binding.material,color=m.masterId==='MM_Unlit'?m.values.MM_Unlit_color:m.values.MM_StandardPBR_color;
        if(!Array.isArray(color)||color.length!==4||color.some(c=>!Number.isFinite(c)||c<0||c>1))throw Error('SCENE_SLOT_COLOR');
        return color.slice(0,3);
      });
      return {mesh:hash,model:value.mainModel,colors};
    };
    const stones=[...(bindings?.stones||[])].map(([key,value])=>{const [side,number]=key.split(':');return {side,number:Number(number),...surface(value)};});
    const field=bindings?.field?surface(bindings.field):null;
    return {options,settings,placements,sceneBindings:{meshes:[...meshes.values()],stones,field}};
  },
  image:null,key:'',
  overlay(game){
    const key=game.nativeGeneration+'|'+game.s.units.map(u=>[u.id,u.x,u.y,u.r].join(',')).join(';');
    if(this.key!==key){
      const frame=nativeFrame(960,600,'2d',true);
      this.image??=document.createElement('canvas');this.image.width=960;this.image.height=600;
      this.image.getContext('2d').putImageData(new ImageData(new Uint8ClampedArray(frame.pixels.buffer),960,600),0,0);this.key=key;
    }
    ctx.drawImage(this.image,0,0,960,600);
  },
  linked(game,unit){return !unit.boss&&game.nativeScene?.roles?.includes(unit.side+':'+unit.number);}
};
