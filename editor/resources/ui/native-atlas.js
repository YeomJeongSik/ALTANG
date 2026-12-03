'use strict';
// Keep Web fallback labels at stable slots. Same-size additions update only the affected rows.
Render3D.View.prototype.atlasPrepare=function(strings){
  const numbers='0123456789−+-.',fixed=[...numbers,'B',...['P','E','A','B'].flatMap(side=>Array.from({length:10},(_,i)=>side+(i+1))),...Object.values(NAMES).flatMap(name=>[0,1,2,3].map(level=>name+' '+level))];
  if(this.nativeAtlas?.texture!==this.atlas||this.nativeAtlas?.context!==this.contextGeneration||this.nativeAtlas?.font!==(document.fonts?.status||"loaded")){this.nativeAtlas={texture:this.atlas,context:this.contextGeneration,font:document.fonts?.status||"loaded",labels:[],known:new Set(),height:0};this.atlasKey='';this.atlasMap=new Map();}
  const state=this.nativeAtlas,start=state.labels.length;
  const added=new Set([...fixed,'@hand',...strings.filter(text=>!/^[-−+]?[0-9]+(?:\.[0-9]+)?$/.test(text))].filter(text=>!state.known.has(text)));
  if(!added.size)return;
  const height=Math.max(1024,2**Math.ceil(Math.log2(Math.ceil((state.labels.length+added.size)/8)*64)));if(height>this.maxTextureSize)throw Error('표시 글리프 atlas 크기 초과');
  for(const label of added){state.known.add(label);state.labels.push(label);}
  const resized=state.height!==height;if(resized)this.atlasCanvas.height=height;
  const ctx=this.atlasCanvas.getContext('2d');if(resized)ctx.clearRect(0,0,1024,height);
  ctx.font='700 27px Pretendard, sans-serif';this.glyphWidths=new Map([...numbers].map(c=>[c,ctx.measureText(c).width]));
  for(let i=resized?0:start;i<state.labels.length;i++){
    const text=state.labels[i],x=i%8*128,y=Math.floor(i/8)*64;ctx.clearRect(x,y,128,64);ctx.fillStyle='#fff';ctx.font='700 27px Pretendard, sans-serif';ctx.textAlign='center';ctx.textBaseline='middle';
    if(text==='@hand'){ctx.save();ctx.translate(x+52,y+7);ctx.scale(.58,.58);ctx.fillStyle='#fff';ctx.strokeStyle='#223026';ctx.lineWidth=3;const hand=new Path2D('M-5 30V5C-5-3 5-3 5 5V24C10 19 16 23 16 28C22 23 28 28 28 33C34 29 39 33 39 39V52C39 61 34 66 30 70V77H4V69C-1 65-8 55-14 46C-21 37-16 31-9 38L-5 42Z');ctx.fill(hand);ctx.stroke(hand);ctx.restore();}else ctx.fillText(text,x+64,y+32,120);
  }
  this.atlasMap.clear();state.labels.forEach((text,i)=>{const x=i%8*128,y=Math.floor(i/8)*64;this.atlasMap.set(text,[x/1024,(height-y-64)/height,(x+128)/1024,(height-y)/height]);});
  const gl=this.gl;gl.bindTexture(gl.TEXTURE_2D,this.atlas);gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL,true);gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL,false);
  if(resized)gl.texImage2D(gl.TEXTURE_2D,0,gl.SRGB8_ALPHA8,gl.RGBA,gl.UNSIGNED_BYTE,this.atlasCanvas);
  else{const top=Math.floor(start/8)*64,bottom=Math.ceil(state.labels.length/8)*64;state.patch??=document.createElement('canvas');state.patch.width=1024;state.patch.height=bottom-top;state.patch.getContext('2d').drawImage(this.atlasCanvas,0,top,1024,bottom-top,0,0,1024,bottom-top);gl.texSubImage2D(gl.TEXTURE_2D,0,0,height-bottom,gl.RGBA,gl.UNSIGNED_BYTE,state.patch);}
  gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL,false);for(const [p,v]of [[gl.TEXTURE_MIN_FILTER,gl.LINEAR],[gl.TEXTURE_MAG_FILTER,gl.LINEAR],[gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE],[gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE]])gl.texParameteri(gl.TEXTURE_2D,p,v);
  state.height=height;this.atlasKey=state.labels.join('|');
};
