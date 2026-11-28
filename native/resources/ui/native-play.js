'use strict';
document.body.classList.add('native-play-only');
document.getElementById('fullscreen-host').classList.add('native-play-host');
const nativePageChrome=[document.querySelector('.brand')?.closest('header'),document.querySelector('body > footer'),document.querySelector('.prototype-description'),document.getElementById('play-details')].filter(Boolean);
for(const element of nativePageChrome){element.classList.add('native-page-chrome');element.inert=true;}
const nativeOriginalTabSwitch=switchTab;
switchTab=index=>{if(index===3)nativeOriginalTabSwitch(3,false);};
nativeOriginalTabSwitch(3,false);
