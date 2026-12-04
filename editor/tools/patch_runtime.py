"""Preserve the pinned UI while updating its recovery and derived Rig services."""
from pathlib import Path

def patch(text,source_sizes):
    resources=Path(__file__).resolve().parents[1]/'resources/ui'
    for name in ['contracts/rig/project.cjs','src/editor-hdri.js','src/enhanced-project.js','src/materials.js','src/persistence.js']:
        tag='/* @export-module '+name+' */\n';begin=text.index('\n'+tag)+1;end=text.index('/* @export-end */',begin)
        text=text[:begin]+tag+(resources/'modules'/Path(name).name).read_text(encoding='utf-8')+text[end:]
    import json,re
    text=re.sub(r'sourceSizes.set\(nativeStorageSource,\{[^}]+\}\);','sourceSizes.set(nativeStorageSource,'+json.dumps(source_sizes,separators=(',',':'))+');',text,count=1)
    # CPU history preparation is independent of r12's old Native document protocol.
    anchor="function bootEditorDatabase(){try{const source=EditorPersistence.scaffold($('editor-source').textContent);return new EditorMaterials.Database(EditorPersistence.project($('editor-project').textContent),EDITOR_DATA.schemas,p=>EditorPersistence.checkStorage(source,p));}"
    if text.count('\n'+anchor)!=1:raise ValueError('NATIVE_STORAGE_ANCHOR')
    text=text.replace('\n'+anchor,"\nfunction bootEditorDatabase(){try{return new EditorMaterials.Database(EditorPersistence.project($('editor-project').textContent),EDITOR_DATA.schemas,p=>EditorPersistence.checkNativeStorage(p));}",1)
    # Replace only the executable module; keep the exported original document intact.
    start=text.index('/* @export-module src/rig-runtime.js */',text.index('<script id="editor-contract-script">')) if '<script id="editor-contract-script">' in text else text.index('\n/* @export-module src/rig-runtime.js */')+1
    end=text.index('/* @export-module src/scene-section-dock.js */',start)
    text=text[:start]+'/* @export-module src/rig-runtime.js */\n'+(resources/'native-rig-runtime.js').read_text(encoding='utf-8')+text[end:]
    anchor='return {enter,exit,open,create,flush,stash,reset,selectFinder,'
    start=text.index('\nglobalThis.GameCodeEditor=');end=text.index('\n})();',start)
    module=text[start:end]
    if module.count(anchor)!=1:raise ValueError('CODE_RECOVERY_ANCHOR')
    module=module.replace(anchor,(resources/'native-code-recovery.txt').read_text(encoding='utf-8')+'\nreturn {captureRecovery,validateRecovery,restoreRecovery,enter,exit,open,create,flush,stash,reset,selectFinder,',1)
    text=text[:start]+module+text[end:]
    start=text.index('<script id="engine-script">');end=text.index('</script>',start);engine=text[start:end]
    label="if(u.mat!=='none'){ctx.fillStyle=materialInk(u.x,u.y+u.r+31);ctx.font='10px Pretendard, sans-serif';ctx.fillText(NAMES[u.mat]+' '+game.level(u),u.x,u.y+u.r+31);}"
    if engine.count(label)!=1:raise ValueError('FIELD_MATERIAL_LABEL_ANCHOR')
    engine=engine.replace(label,'',1)
    launch="async function launchSceneAlkkagi(project){\n const generation=editorDB.generation,revision=editorDB.revision;"
    if engine.count(launch)!=1:raise ValueError('SCENE_ENVIRONMENT_WARM_ANCHOR')
    engine=engine.replace(launch,launch+"\n await EditorHDRI.warm(project,()=>{if(project!==editorDB.snapshot||generation!==editorDB.generation||revision!==editorDB.revision)throw Error('ASSET_IMPORT_STALE');},{native:true});\n if(project!==editorDB.snapshot||generation!==editorDB.generation||revision!==editorDB.revision)throw Error('ASSET_IMPORT_STALE');",1)
    reset="$('reset-experiment').addEventListener('click',()=>{"
    if engine.count(reset)!=1:raise ValueError('RESET_ENVIRONMENT_ANCHOR')
    engine=engine.replace(reset,"$('reset-experiment').addEventListener('click',async()=>{",1)
    reset="if(source){const candidate=projectEngine.createRuntime('alkkagi',source);"
    if engine.count(reset)!=1:raise ValueError('RESET_SOURCE_ANCHOR')
    engine=engine.replace(reset,"if(source){const owner=game,generation=editorDB.generation,revision=editorDB.revision;try{await EditorHDRI.warm(source,()=>{if(game!==owner||editorDB.generation!==generation||editorDB.revision!==revision)throw Error('ASSET_IMPORT_STALE');},{native:true});}catch(error){renderNotice('동일 장면 초기화 보류 · '+error.message,true);return;}if(game!==owner||editorDB.generation!==generation||editorDB.revision!==revision)return;const candidate=projectEngine.createRuntime('alkkagi',source);",1)
    engine=engine.replace("const range=aimUncertainty(game,actor,s.power,game.humanControlled(actor)&&s.power===1)","const range=game.nativeBaseline?NativeInput.aimRange(game,actor):aimUncertainty(game,actor,s.power,game.humanControlled(actor)&&s.power===1)",1)
    engine=engine.replace("drawArrow(actor.x,actor.y,s.angle,s.power,TEAM_COLORS[actor.side]","drawArrow(actor.x,actor.y,s.angle,game.nativeBaseline?NativeInput.aimPower(game):s.power,TEAM_COLORS[actor.side]",1)
    engine=engine.replace('스페이스바로 확정','Space·좌클릭을 놓으면 발사').replace('스페이스바로 현재 타점에서 발사하세요.','Space·좌클릭을 누르는 동안 힘을 정하고 놓으면 발사합니다.')
    engine=engine.replace("(p.type==='Integer'?'1':'.01')","(p.type==='Integer'?'1':p.range&&p.range.max-p.range.min<1?'.001':'.01')")
    # The Core does not expose attributable damage totals. Never present template zeros as measured totals.
    engine=engine.replace("s?s.stats[statsSide].toFixed(1):'0.0'","s?.nativeStatsUnavailable?'—':s?s.stats[statsSide].toFixed(1):'0.0'",1)
    engine=engine.replace("s?s.stats['stage'+statsSide].toFixed(1):'0.0'","s?.nativeStatsUnavailable?'—':s?s.stats['stage'+statsSide].toFixed(1):'0.0'",1)
    engine=engine.replace("const logHTML=s.log.map(","const logHTML=(s.nativeStatsUnavailable&&!s.log.length?['누적 피해는 집계되지 않습니다.']:s.log).map(",1)
    begin=engine.index('function renderGame(){');finish=engine.index('\n}',begin)
    hud=engine[begin:finish]
    for value in ['s.stats.P.toFixed(1)','s.stats.E.toFixed(1)','s.stats.outP','s.stats.outE']:
        hud=hud.replace(value,"(s.nativeStatsUnavailable?'—':"+value+")")
    engine=engine[:begin]+hud+engine[finish:]
    old="!window.SceneWorkspace?.enabled&&rendererWanted==='3d'&&rendererMode==='3d'"
    if engine.count(old)!=1:raise ValueError('TURN_CURSOR_OWNER_ANCHOR')
    engine=engine.replace(old,"!window.SceneWorkspace?.enabled&&rendererWanted===rendererMode&&['2d','3d'].includes(rendererMode)",1)
    old="function rotateToPointer(e){if(!canAim()"
    if engine.count(old)!=1:raise ValueError('LOCKED_2D_AIM_ANCHOR')
    engine=engine.replace(old,"function rotateToPointer(e){if(document.pointerLockElement===canvas)return;if(!canAim()",1)
    engine=engine.replace("const hidden=!locked;","const hidden=!locked||rendererMode==='2d';",1)
    engine=engine.replace("3D 중앙 조준 · SPACE 발사 · Esc 커서 해제","중앙 조준 · SPACE 발사 · Esc 커서 해제",1)
    # A denied lock can be requested again by an explicit board click in either mode.
    engine=engine.replace("if(rendererMode==='3d')requestAimPointer();","requestAimPointer();",1)
    focus="if(activeTab===3&&!focusedDialog)canvas.focus({preventScroll:true});"
    if engine.count(focus)!=2:raise ValueError('FULLSCREEN_FOCUS_ANCHOR')
    engine=engine.replace(focus,"NativeInput.restoreFocus();")
    begin="if(fullscreenBusy)return;fullscreenBusy=true;"
    if engine.count(begin)!=1:raise ValueError('FULLSCREEN_BEGIN_ANCHOR')
    engine=engine.replace(begin,begin+"NativeInput.beforeLayout();",1)
    finish="fullscreenBusy=false;updateFullscreenUI();NativeInput.restoreFocus();"
    if engine.count(finish)!=1:raise ValueError('FULLSCREEN_FINISH_ANCHOR')
    engine=engine.replace(finish,"fullscreenBusy=false;updateFullscreenUI();NativeInput.settleLayout();",1)
    state="let game=null,showSetup=true"
    if engine.count(state)!=1:raise ValueError('BATTLE_DOCK_ANIMATION_ANCHOR')
    animation="""let attackDockAnimation=null,attackDockVisible=null,attackDockShot=null,attackDockShotTimer=null;
function holdAttackDockAfterShot(owner){
 clearTimeout(attackDockShotTimer);attackDockShot={owner,until:performance.now()+1000};
 attackDockShotTimer=setTimeout(()=>{attackDockShot=null;attackDockShotTimer=null;renderGame();},1000);
}
function renderAttackDock(visible,immediate=false){
 const enabled=visible;
 if(attackDockShot){
  if(immediate||attackDockShot.owner!==game||game?.s.paused||bossDirector||['won','lost'].includes(game?.s.phase)){
   clearTimeout(attackDockShotTimer);attackDockShotTimer=null;attackDockShot=null;
  }else if(performance.now()<attackDockShot.until)visible=true;
 }
 const dock=document.querySelector('.battle-dock');dock.inert=!enabled;dock.dataset.attackInactive=String(!enabled);dock.setAttribute('aria-hidden',String(!visible));
 if(immediate||attackDockVisible===null||matchMedia('(prefers-reduced-motion: reduce)').matches){
  attackDockAnimation?.cancel();attackDockAnimation=null;attackDockVisible=visible;dock.style.visibility=visible?'visible':'hidden';return;
 }
 if(visible===attackDockVisible)return;attackDockVisible=visible;
 if(visible){
  dock.style.visibility='visible';
  if(!attackDockAnimation){
   attackDockAnimation=dock.animate([{opacity:0,filter:'blur(6px)'},{opacity:1,filter:'blur(0px)'}],{duration:360,easing:'cubic-bezier(.22,.61,.36,1)',fill:'both'});
   attackDockAnimation.onfinish=()=>{if(!attackDockVisible)dock.style.visibility='hidden';};
  }else{attackDockAnimation.playbackRate=1;attackDockAnimation.play();}
 }else if(attackDockAnimation)attackDockAnimation.reverse();else dock.style.visibility='hidden';
}
matchMedia('(prefers-reduced-motion: reduce)').addEventListener('change',()=>renderAttackDock(!!attackDockVisible,true));
"""
    engine=engine.replace(state,animation+state,1)
    inert="node.inert=!!panel"
    if engine.count(inert)!=1:raise ValueError('BATTLE_DOCK_INERT_ANCHOR')
    engine=engine.replace(inert,"node.inert=(node.classList.contains('battle-dock')&&node.dataset.attackInactive==='true')||!!panel",1)
    dock="$('fire').disabled=!playable||!validControls();"
    if engine.count(dock)!=1:raise ValueError('BATTLE_ATTACK_DOCK_ANCHOR')
    engine=engine.replace(dock,"document.querySelector('.battle-dock').dataset.gaugeVisible=String((typeof NativeInput!=='undefined'&&NativeInput.charging(game))||attackDockShot?.owner===game);const hideAttackDock=!playable||u?.side!=='P'||showSetup||activeEditor!=='none'||!!window.SceneWorkspace?.enabled||activeTab!==3;renderAttackDock(!hideAttackDock,showSetup||activeEditor!=='none'||!!window.SceneWorkspace?.enabled||activeTab!==3||document.hidden);"+dock,1)
    inventory="const type=b.dataset.active,count=(u?s?.teams[u.side].inventory[type]:0)||0;"
    if engine.count(inventory)!=1:raise ValueError('PLAYER_ITEM_INVENTORY_ANCHOR')
    engine=engine.replace(inventory,"const type=b.dataset.active,count=s?.teams.P.inventory[type]||0;",1)
    active="const content=activeIcon(type)+'<span class=\"active-name\">'+({heal:'회복',push:'밀치기',resist:'저항'}[type])+'</span><b class=\"active-count\">'+count+'</b>';"
    if engine.count(active)!=1:raise ValueError('BATTLE_ITEM_PRESENTATION_ANCHOR')
    engine=engine.replace(active,"b.hidden=count<=0;const content=activeIcon(type)+'<b class=\"active-count\">'+count+'</b>';",1)
    engine=engine.replace("b.setAttribute('aria-label',({heal:'회복',push:'밀치기',resist:'저항'}[type])","b.setAttribute('aria-label',({heal:'회복',push:'밀치기',resist:'방어'}[type])",1)
    fullscreenStart=engine.index('async function toggleFullscreen(){');fullscreenEnd=engine.index("\n$('fullscreen-toggle').addEventListener",fullscreenStart)
    engine=engine[:fullscreenStart]+"async function toggleFullscreen(){if(fullscreenBusy)return;fullscreenBusy=true;NativeInput.beforeLayout();updateFullscreenUI();$('fullscreen-status').hidden=true;try{const host=$('fullscreen-host'),reply=NativeHost.call({op:'window-fullscreen',active:!host.classList.contains('window-fullscreen')});host.classList.toggle('window-fullscreen',reply.active);document.dispatchEvent(new Event('fullscreenchange'));}catch(error){$('fullscreen-status').textContent='전체 화면 전환 실패 · '+error.message;$('fullscreen-status').hidden=false;}finally{fullscreenBusy=false;updateFullscreenUI();NativeInput.settleLayout();}}"+engine[fullscreenEnd:]
    engine=engine.replace('전체 화면 종료 · Esc','전체 화면 종료')
    old="!hosted&&['BUTTON','A','SUMMARY'].includes(target?.tagName)"
    if engine.count(old)!=1:raise ValueError('SCENE_SHORTCUT_FOCUS_ANCHOR')
    engine=engine.replace(old,"!hosted&&['A','SUMMARY'].includes(target?.tagName)",1)
    old="if(document.pointerLockElement===canvas)return;if(!canAim()"
    engine=engine.replace(old,"if(game?.nativeBaseline){if(!NativeInput.rawActive)NativeInput.aimHorizontal(e.movementX);return;}if(document.pointerLockElement===canvas)return;if(!canAim()",1)
    old='function rotate3DPointer(e){'
    if engine.count(old)!=1:raise ValueError('HORIZONTAL_AIM_ANCHOR')
    engine=engine.replace(old,old+'if(game?.nativeBaseline){if(!NativeInput.rawActive)NativeInput.aimHorizontal(e.movementX);return;}',1)
    old="canvas3D.hidden=false;if(rendererMode!=='3d'"
    if engine.count(old)!=1:raise ValueError('VIEW_COMMIT_ANCHOR')
    engine=engine.replace(old,"    if(rendererWanted==='2d'){drawBoard2D();canvas3D.hidden=true;rendererMode='2d';boardDirty=false;return true;}canvas3D.hidden=false;if(rendererMode!=='3d'",1)
    text=text[:start]+engine+text[end:]
    start=text.index('<script id="render3d-script">');end=text.index('</script>',start);render=text[start:end]
    label="if(u.mat!=='none')this.billboard(labels,world(u.x,u.y+u.r+37,.02),NAMES[u.mat]+' '+game.level(u),rgb(visual.materialInk?visual.materialInk(u.x,u.y+u.r+37):'#263d2f'),13);"
    if render.count(label)!=1:raise ValueError('FIELD_3D_MATERIAL_LABEL_ANCHOR')
    render=render.replace(label,'',1)
    old="this.aimGeometry(game,actor,s.angle,s.power,aimUncertainty(game,actor,s.power,game.humanControlled(actor)&&s.power===1),aim);"
    if render.count(old)!=1:raise ValueError('WEB_HOLD_AIM_ANCHOR')
    render=render.replace(old,"this.aimGeometry(game,actor,s.angle,game.nativeBaseline?NativeInput.aimPower(game):s.power,game.nativeBaseline?NativeInput.aimRange(game,actor):aimUncertainty(game,actor,s.power,game.humanControlled(actor)&&s.power===1),aim);",1)

    render=render.replace("[game.label(u),...(u.mat!=='none'?[NAMES[u.mat]+' '+game.level(u)]:[])]","[game.label(u)]",1)
    text=text[:start]+render+text[end:]
    hooks=[('if(accepted.materials)accepted.device.checkMaterials(accepted.materials);','accepted.cpu'),('pending.device.commitMaterials(pending.gpu);editorDB.commit(pending.cpu);','pending.cpu'),('if(gpu)renderer3D.commitGraphics(gpu);editorDB.commitHistory(ticket);','ticket'),('renderer3D.commitMaterials(d.materialGPU);renderer3D.commitScene(d.sceneGPU);','d.ticket'),('if(gpu)renderer3D.commitMaterials(gpu);if(sceneGPU)renderer3D.commitScene(sceneGPU);editorDB.commit(ticket);','ticket'),('if(t.materials)t.device.commitMaterials(t.materials);t.device.commitScene(t.scene);','t.cpu'),('if(gpu)renderer3D.commitMaterials(gpu);renderer3D.commitScene(sceneGPU);editorDB.commit(ticket);','ticket'),('committing=true;if(graphicsGPU)','t'),('committing=true;if(graphics)','ticket'),('renderer3D.commitMaterials(ticket);editorDB.commit(cpu);','cpu')]
    blocks={name:re.search(r'(<script id="'+name+r'">)(.*?)(</script>)',text,re.S).group(2) for name in ['engine-script','scene-editor-script']}
    for anchor,ticket in hooks:
        if sum(block.count(anchor) for block in blocks.values())!=1:raise ValueError('PUBLICATION_ANCHOR: '+anchor)
        blocks={name:block.replace(anchor,('if('+ticket+')editorDB.preparePublication('+ticket+');')+anchor,1) for name,block in blocks.items()}
    anchor="if(p.gpu)p.device.commitMaterials(p.gpu);const db=p.owner"
    if blocks['engine-script'].count(anchor)!=1:raise ValueError('MATERIAL_PUBLICATION_ANCHOR')
    blocks['engine-script']=blocks['engine-script'].replace(anchor,"if(p.owner==='project')editorDB.preparePublication(p.cpu);"+anchor,1)
    for name,block in blocks.items():text=re.sub(r'(<script id="'+name+r'">)(.*?)(</script>)',lambda m:m[1]+block+m[3],text,count=1,flags=re.S)
    anchor=" const draw=(item,depth=false)=>this.drawSceneBatch(item,depth);"
    if text.count('\n'+anchor)!=1:raise ValueError('NATIVE_SCENE_DRAW_ANCHOR')
    text=text.replace('\n'+anchor,"\n if(globalThis.NativeScene?.draw(this,project,{draws:visibleDraws,shadowDraws,entries,selected,wire,grid,camera,runtime,script,debugMode,fieldSelection,background})){this.lightVP=savedLight;this.pbrLights=null;this.materialModel=null;return true;}\n"+anchor,1)
    start=text.index('<script id="render3d-script">');end=text.index('</script>',start);renderer=text[start:end]
    distance="Math.max(10.4,6.4/(this.rect.width/this.rect.height))"
    if renderer.count(distance)!=1:raise ValueError('BATTLE_OVERVIEW_DISTANCE_ANCHOR')
    renderer=renderer.replace(distance,"Math.max(8.0,6.4/(this.rect.width/this.rect.height))",1)
    anchor="   gl.bindFramebuffer(gl.FRAMEBUFFER,t.msaa||t.frame);gl.viewport(0,0,t.w,t.h);gl.enable(gl.DEPTH_TEST);gl.depthFunc(gl.LEQUAL);"
    if renderer.count(anchor)!=1:raise ValueError('BATTLE_POINT_SHADOW_ANCHOR')
    renderer=renderer.replace(anchor,"   globalThis.NativeBattleVisual?.webShadows(this,game);\n"+anchor,1)
    anchor="if((!this.debugMode||this.debugMode==='lit')&&this.shadow&&this.shadowKey!==shadowKey)"
    if renderer.count(anchor)!=1:raise ValueError('BATTLE_DIRECTIONAL_SHADOW_ANCHOR')
    renderer=renderer.replace(anchor,"if(!game?.nativeVisualSource&&(!this.debugMode||this.debugMode==='lit')&&this.shadow&&this.shadowKey!==shadowKey)",1)
    text=text[:start]+renderer+text[end:]
    return text
