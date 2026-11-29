'use strict';
const NativeUI={
  game:null,key:'',
  signature(game){
    const s=game.s;
    return JSON.stringify([game.nativeGeneration,game.nativeConnected,editorDB.generation,editorDB.revision,editorRuntime.revision,
      rendererMode,rendererFailure,debugEnabled,inspectionId,!!bossDirector,document.pointerLockElement===canvas,
      s.phase,s.paused,s.actorId,s.firstSide,s.lastSide,s.round,s.cursor,s.stage,s.mode,s.difficulty,s.seed,s.config,
      s.queue,s.teams,s.stats,s.wins,s.log,s.choices,s.rewardSide,s.rewardSelected,s.rewardKey,s.nativeView,
      pendingCardKey,pendingTarget,rewardTargetReady,game.nativeRewardError,
      s.units.map(unit=>{const {x,y,vx,vy,...shown}=unit;return [shown,stoneStatuses(unit)];})]);
  },
  refresh(game){
    const key=this.signature(game);
    if(this.game!==game||this.key!==key){renderGame();this.game=game;this.key=key;return true;}
    renderGauge();
    const speed=document.getElementById('native-actor-speed'),actor=game.actor();
    if(speed&&actor){const value=Math.hypot(actor.vx,actor.vy).toFixed(1);if(speed.textContent!==value)speed.textContent=value;}
    return false;
  }
};
