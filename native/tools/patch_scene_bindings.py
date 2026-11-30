"""Keep the existing Scene connection controls and dirty-input guards."""

def patch(generated):
    scene_tag='<script id="scene-editor-script">';scene_start=generated.index(scene_tag)+len(scene_tag);scene_end=generated.index('</script>',scene_start);scene=generated[scene_start:scene_end]
    # Relocate authored bindings into the original panel headers. Keep backdrop drafts independent.
    old=" html+='<label>시작 돌 배치"
    begin=scene.index(old);end=scene.index('\n',begin)
    scene=scene[:begin]+scene[end:]
    def replace_scene(old,new):
        nonlocal scene
        if scene.count(old)!=1:raise ValueError('NATIVE_SCENE_BINDING_ANCHOR: '+old[:80])
        scene=scene.replace(old,new,1)
    replace_scene("const b=bridgeDraft.value;\n  html+=", "const b=bridgeDraft.value,links=NativeSceneGameBindings.controls(p,state.selected);\n  html+=")
    replace_scene('게임 배경 연결</summary><label>연결<input id="bridge-enabled"', '''게임 배경 연결</summary>'+(links?links.field:'')+'<label>'+(links?'배경 장식 표시':'연결')+'<input id="bridge-enabled"''')
    replace_scene('게임 돌 설정</summary><label>역할', """게임 돌 설정</summary>'+(links?'<div id="scene-native-stone-links">'+links.stone+'</div>':'<label title="게임 규칙 설정에서 알까기를 선택하세요">연결<input id="scene-native-stone-toggle" type="checkbox" aria-label="돌 연결" disabled></label>')+'<label>역할""")
    replace_scene("['scene-bridge','#bridge-enabled']", "['scene-bridge',groups.get('scene-bridge')?.querySelector('#scene-native-field-toggle')?'#scene-native-field-toggle':'#bridge-enabled'],['scene-visual','#scene-native-stone-toggle']")
    replace_scene("visual.querySelector(':scope>summary').after(...ordered)", "(visual.querySelector('#scene-native-stone-links')||visual.querySelector(':scope>summary')).after(...ordered)")
    # Keep the same three header icons as the background panel; the stone-only actions stay in its body.
    replace_scene("'visual-preview','visual-apply','visual-clear','visual-reset','visual-normalize','collision-build'",
                  "'visual-preview','visual-apply','visual-reset','collision-build'")
    begin=scene.index("if(action==='alkkagi-placement'||action==='alkkagi-placement-clear')")
    end=scene.index("if(action==='settings')",begin)
    scene=scene[:begin]+"""if(action.startsWith('native-alkkagi-')){changeNativeBinding(action.slice('native-alkkagi-'.length));return;}"""+scene[end:]
    replace_scene("function checkPlayInputs(){", """function changeNativeBinding(operation,values={}){
      const B=NativeSceneGameBindings,p=editorDB.snapshot;
      if(operation==='batch-cancel'){B.pending=[];render();return;}
      checkPlayInputs({allowBindings:true});
      if(B.pending.length&&B.pendingSource!==p)throw Error('원본이 변경되었습니다. 연결 후보를 취소 후 다시 구성하세요.');
      const command={action:'native-alkkagi-binding',operation,...values};
      if(operation==='batch-apply'){command.operation='batch';command.commands=B.pending.slice();}
      else if(B.batch){
        if(B.pending.length>=128)throw Error('연결 후보는 최대 128개입니다.');
        B.pendingSource=p;B.pending.push(command);render();message('연결 후보 추가 · 일괄 적용 후 저장/Play에 반영됩니다.');return;
      }
      if(p.schemaVersion===1&&(operation.endsWith('-bind')||operation==='batch-apply')&&!window.confirm('모델 연결 문서 형식으로 전환할 수 있습니다. Undo로 복원할 수 있습니다. 계속할까요?'))return;
      execute({...command,confirmMigration:true});B.pending=[];render();message('연결 설정 적용 · 다음 Scene Play부터 반영 · Undo 가능');
    }
    function checkPlayInputs(){""")
    replace_scene("inspector.addEventListener('change',event=>{const n=event.target,o=", """inspector.addEventListener('change',event=>{
     const n=event.target,B=NativeSceneGameBindings;
     if(n.id.startsWith('scene-native-')){
      try{
       switch(n.id){
        case 'scene-native-field-toggle':case 'scene-native-stone-toggle':{
         const field=n.id==='scene-native-field-toggle',enabled=n.checked;
         n.checked=!enabled;
         const objectId=$(field?'scene-native-field-object':'scene-native-stone-object').value;
         if(field)changeNativeBinding(enabled?'field-bind':'field-unbind',{objectId});
         else{
          const [side,number]=$('scene-native-stone-role').value.split(':');
          const bind=$('scene-native-stone-mode').value==='position'?'stone-position-bind':'stone-bind';
          changeNativeBinding(enabled?bind:'stone-unbind',{objectId,side,number:Number(number)});
         }
         break;
        }
        case 'scene-native-binding-batch':
         if(!n.checked&&B.pending.length){n.checked=true;throw Error('연결 후보를 적용하거나 취소하세요.');}
         B.batch=n.checked;return;
        case 'scene-native-stone-role':B.uiRole=n.value;B.uiStone=null;B.uiMode='';render();break;
        case 'scene-native-stone-object':B.uiStone=n.value;render();break;
        case 'scene-native-stone-mode':B.uiMode=n.value;render();break;
        case 'scene-native-field-object':B.uiField=n.value;render();break;
       }
       $(n.id)?.focus({preventScroll:true});
      }catch(error){message(error.message);}
      return;
     }
     const o=""")
    scene=scene.replace("function execute(c,{refresh=true,deferUI=false,preserveCandidates=false}={}){", "function execute(c,{refresh=true,deferUI=false,preserveCandidates=false}={}){if(NativeSceneGameBindings.pending.length&&c.action!=='native-alkkagi-binding')throw Error('연결 후보를 적용하거나 취소한 뒤 편집하세요.');",1)
    replace_scene("function projectReplaced(){", "function projectReplaced(){NativeSceneGameBindings.reset();if(typeof NativeAssets!=='undefined')NativeAssets.reset();")
    replace_scene("const inputs=replacementInputs(),discard=", "const inputs=replacementInputs(),discard=!!NativeSceneGameBindings.pending.length||")
    replace_scene("key:C.canonical([globalThis.GameCodeEditor?.inputKey||null,", "key:C.canonical([NativeSceneGameBindings.pending,globalThis.GameCodeEditor?.inputKey||null,")

    old_guard=scene[scene.index('function checkPlayInputs(){'):scene.index('\n',scene.index('function checkPlayInputs(){'))]
    scene=scene.replace(old_guard,'function pendingSceneInputs(){\n const p=editorDB.snapshot,live=new Map(p.sceneObjects.map(o=>[o.id,o])),rows=[];\n for(const store of [forms,objectForms])for(const [id,row]of store.records)if(row.dirty&&live.has(id)&&!rows.some(r=>r.objectId===id))rows.push({objectId:id,section:\'inspector\',action:\'inspector-apply\',label:\'Inspector \'+live.get(id).name});\n if(settingsForms.pending)rows.push({section:\'settings\',action:\'settings\',label:\'게임 규칙 설정\'});\n for(const [id,row]of configurationForms.records){if(!row.dirty)continue;const objectId=id.startsWith(\'lod:\')?id.slice(4):null;if(objectId&&!live.has(objectId))continue;rows.push({objectId,visualRole:id.startsWith(\'visual:\')?id.slice(7):null,section:objectId?\'inspector\':id===\'bridge\'?\'scene-bridge\':\'scene-visual\',action:objectId?\'inspector-apply\':id===\'bridge\'?\'bridge-apply\':\'visual-apply\',label:objectId?\'LOD \'+live.get(objectId).name:id===\'bridge\'?\'게임 배경 연결\':\'게임 외형 \'+id.slice(7)});}\n return rows;\n}\nfunction checkPlayInputs({allowBindings=false}={}){\n if(!allowBindings&&NativeSceneGameBindings.pending.length)throw Error(\'연결 후보를 일괄 적용하거나 취소하세요.\');\n if(globalThis.GameCodeEditor?.pending)throw Error(\'코드 입력을 확정/취소하세요.\');\n if(finderPanel?.pending)throw Error(\'파인더 이름 입력을 확정/취소한 뒤 Play를 실행하세요.\');\n formSession();const rows=pendingSceneInputs();if(!rows.length)return;\n const first=rows[0];if(first.objectId)state.selected=[first.objectId];if(first.visualRole)visualDraft={role:first.visualRole};scenePanelOpen.set(first.section,true);render();\n const section=inspector.querySelector(first.section.startsWith(\'scene-\')?\'#\'+first.section:\'[data-section="\'+first.section+\'"]\');if(section)section.open=true;\n const button=inspector.querySelector(\'[data-scene="\'+first.action+\'"]\');button?.scrollIntoView({block:\'nearest\'});button?.focus({preventScroll:true});\n throw Error(\'미적용 입력: \'+rows.slice(0,5).map(r=>r.label).join(\', \')+(rows.length>5?\' 외 \'+(rows.length-5)+\'개\':\'\')+\' · 해당 패널의 적용(✓) 또는 취소(×) 후 \'+(allowBindings?\'연결을 다시 실행하세요.\':\'Play를 실행하세요.\')+(rows.some(r=>r.section===\'scene-bridge\')?\' 전장 연결은 게임 배경 연결 제목의 연결 토글을 사용합니다. 배경 장식 입력은 별도 설정입니다.\':\'\'));\n}',1)
    scene=scene.replace('<button data-scene="inspector-reset">','<button data-scene="inspector-apply">적용</button><button data-scene="inspector-reset">',1)
    scene=scene.replace("settingsForms.write(p,'settings',JSON.stringify(value,null,2));const command=settingsForms.command(p);", "const reconciled=NativeSceneGameBindings.reconcile(p,value,text=>window.confirm(text));if(!reconciled){render();return true;}settingsForms.write(p,'settings',JSON.stringify(reconciled,null,2));const command=settingsForms.command(p);",1)

    scene=scene.replace("if(game)game.s.paused=true;", "if(game){if(game.nativeBaseline)game.pause();else game.s.paused=true;}")
    replace_scene("cancelGizmo,slotMaterial,", "get pendingInputs(){return replacementInputs().pending;},cancelGizmo,slotMaterial,")
    return generated[:scene_start]+scene+generated[scene_end:]
