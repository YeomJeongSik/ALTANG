'use strict';
const NativeModes={
  validate(options={}){
    if(!['normal','material'].includes(options.mode||'normal'))throw Error('보스 즉시 시작은 현재 지원하지 않습니다. 일반 게임의 스테이지 진행으로 진입하세요.');
    if(options.localTwoPlayer)throw Error('현재 실행에서는 2인 대전을 지원하지 않습니다.');
  },
  sync(){
    for(const id of ['random-placement','custom-priority']){const field=document.getElementById(id);if(field){field.disabled=false;field.removeAttribute('title');field.removeAttribute('aria-description');}}
    const hints={'local-two-player':'현재 실행에서는 2인 대전을 지원하지 않습니다.'};
    for(const [id,hint]of Object.entries(hints)){const field=document.getElementById(id);if(field){field.disabled=!field.checked;field.title=hint+(field.checked?' 선택을 해제하면 플레이할 수 있습니다.':'');field.setAttribute('aria-description',field.title);}}
    for(const field of document.querySelectorAll('[data-mode="boss"],#start-mode option[value="boss"]')){field.disabled=true;field.title='보스 즉시 시작은 지원하지 않습니다. 일반 게임의 스테이지 진행으로 진입하세요.';}
  }
};
addEventListener('DOMContentLoaded',()=>{const update=updateModeSelection;updateModeSelection=function(){const result=update.apply(this,arguments);NativeModes.sync();return result;};NativeModes.sync();});
addEventListener('change',event=>{if(['local-two-player','random-placement','custom-priority'].includes(event.target.id))NativeModes.sync();},true);
