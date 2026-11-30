'use strict';
// Reuse the Scene decoder, voice limits and pause/resume behavior for authored battle audio.
const NativeBattleAudio={
  owner:null,player:null,project:null,rows:[],generation:0,lastEvent:0,
  attach(game,source){
    if(!source?.sceneObjects)return;
    const world=SceneProject.world(source),placements=new Map((AlkkagiProject.definition(source).placements||[]).map(p=>[p.objectId,p]));
    game.nativeAudioRows=SceneAudio.emitters(source).map(row=>{
      let entry=world.get(row.id.split('|')[0]),placement=null;
      while(entry){placement=placements.get(entry.object.id);if(placement)break;entry=world.get(entry.object.parentId);}
      const component={...row.component,transform:undefined,range:row.range,refDistance:row.refDistance};
      const position=row.position.slice(),offset=placement?position.map((v,i)=>v-entry.matrix[12+i]):null;
      return {id:row.id,component,position,offset,placement};
    });
    game.nativeAudioSource=source;
  },
  stop(){this.player?.stop();this.owner=null;this.project=null;this.rows=[];this.lastEvent=0;},
  sync(game){
    if(!game?.nativeBaseline||!game.nativeAudioSource||window.SceneWorkspace?.enabled){this.stop();return;}
    const generation=game.nativeGeneration+'|'+game.s.stage;
    if(this.owner!==game||this.generation!==generation){
      this.stop();this.owner=game;this.generation=generation;
      this.rows=game.nativeAudioRows.map(row=>({...row,position:row.position.slice()}));
    }
    if(!audioContext||audioContext.state!=='running')return;
    this.player??=SceneAudio.create({context:()=>audioContext,output:()=>soundOutput()});
    const terminal=['won','lost'].includes(game.s.phase);
    const playing=!game.s.paused&&!showSetup&&!effectsSuspended&&!document.hidden&&activeTab===3&&activeEditor==='none';
    let changed=!this.project;
    for(const row of this.rows){
      const unit=row.placement&&game.s.units.find(u=>!u.boss&&u.side===row.placement.side&&u.number===row.placement.number);
      if(unit){row.unitId=unit.id;const position=[(unit.x-480)*.01+row.offset[0],row.position[1],(unit.y-300)*.01+row.offset[2]];
        if(position.some((v,i)=>v!==row.position[i])){row.position=position;changed=true;}}
      const auto=row.component.playOnStart&&!terminal&&(!row.placement||!!unit);
      if(row.auto!==auto){row.auto=auto;changed=true;}
    }
    if(changed)this.project={...game.nativeAudioSource,sceneObjects:this.rows.map(row=>({id:row.id,name:row.id,parentId:null,active:true,visible:true,
      transform:{position:row.position.slice(),rotation:[0,0,0],scale:[1,1,1]},components:[{...row.component,playOnStart:row.auto}]}))};
    const volume=game.s.config.soundVolume??.35,listener=rendererMode==='3d'&&renderer3D?.eye?renderer3D.eye:[0,6,0];
    const inverse=rendererMode==='3d'&&renderer3D?.view?Render3D.inverse(renderer3D.view):null;
    const forward=inverse?[-inverse[8],-inverse[9],-inverse[10]]:[0,0,-1],up=inverse?[inverse[4],inverse[5],inverse[6]]:[0,1,0];
    // Establish the audio session before issuing manual voices; a session change clears old voices.
    this.player.sync({project:this.project,session:game,playing,listener,forward,up,volume});
    for(const effect of game.s.effects){
      if(!effect.nativeSequence||effect.nativeSequence<=this.lastEvent)continue;
      this.lastEvent=Math.max(this.lastEvent,effect.nativeSequence);
      if(!playing||!['contact','break','out','boss-burst'].includes(effect.kind))continue;
      for(const row of this.rows){
        if(!row.placement||row.component.playOnStart||row.unitId!==effect.id&&row.unitId!==effect.otherId)continue;
        try{this.player.command({type:'audioPlay',voiceScope:this.generation,voiceId:row.id,emitterObjectId:row.id,audioAssetId:row.component.audioAssetId},this.project);}
        catch(error){this.error=error.message;}
      }
    }
    this.player.sync({project:this.project,session:game,playing,listener,forward,up,volume});
  }
};
document.addEventListener('visibilitychange',()=>NativeBattleAudio.sync(game));
