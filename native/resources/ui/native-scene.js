'use strict';
// The editor UI and picking stay in Web; supported static draw submissions use OpenGL.
const NativeScene=globalThis.NativeScene={
  views:new WeakMap(),materials:new WeakMap(),failures:new WeakMap(),serial:0,
  release(view){const owner=this.views.get(view);if(!owner)return;try{NativeHost.call({op:'scene-close',owner:owner.id});}catch(error){view.nativeSceneError=error.message;}finally{this.views.delete(view);}},
  draw(view,project,options){
    const {draws,shadowDraws,entries,selected,wire,grid,camera,runtime,script,debugMode,fieldSelection,background}=options;
    const casters=wire||!view.settings.shadowSize?[]:shadowDraws.filter(d=>d.material.bundle.extensions.alkkagiEditor.shadow.castShadow),all=[...draws,...casters];
    const supported=!view.outputFramebuffer&&!runtime&&!script&&!fieldSelection&&(!debugMode||debugMode==='lit'||wire)&&!view.rigByObject?.size
      &&(!camera.up||camera.up.every((v,i)=>Math.abs(v-[0,1,0][i])<1e-8))
      &&(wire||!entries.some(e=>e.active&&e.object.components.some(c=>c.type==='Skybox')))
      &&all.length>0&&(wire||all.every(d=>NativePreview.supported(d.material)&&(d.material.masterId!=='MM_Unlit'||d.material.bundle.renderSettings.mode==='Opaque')))
      &&(wire||!all.some(d=>d.material.masterId==='MM_StandardPBR')||view.pbrLights.points.every(p=>p.lightThrough!==false||!p.color.some(v=>v>0)))
      &&(wire||casters.every(d=>d.material.bundle.renderSettings.mode!=='Blend'));
    if(!supported){this.release(view);NativePreview.timing(view,'Source WebGL');view.nativeSceneBackend='Source WebGL';return false;}
    const failure=this.failures.get(view);if(failure&&failure.project===project&&failure.settings===view.settings&&failure.context===view.contextGeneration&&failure.wire===wire){NativePreview.timing(view,'Source WebGL');return false;}
    let owner=this.views.get(view);if(!owner){owner={id:++this.serial,meshes:new Set()};this.views.set(view,owner);}
    try{
      const meshes=new Map(),images=new Map(),assets=new Map(project.assets.filter(a=>a.kind==='Mesh').map(a=>[a.id+':'+a.metadata.payloadSHA256,a]));
      const mesh=d=>{const asset=assets.get(d.meshKey);if(!asset)throw Error('NATIVE_SCENE_MESH_PROFILE');const id=asset.metadata.payloadSHA256;meshes.set(id,owner.meshes.has(id)?{id}:{id,asset});return {asset,id};};
      const rows=all.map((d,index)=>{
        const {asset,id}=mesh(d);let material;
        if(!wire){let encoded=this.materials.get(d.material);if(!encoded){encoded=NativeSceneStart.material(d.material,project.assets);this.materials.set(d.material,encoded);}material=encoded.row;for(const image of encoded.images)images.set(image.id,image);}
        return {mesh:id,slot:asset.data.slots.findIndex(s=>s.id===d.batch.slotId),model:Array.from(d.e.matrix),bounds:d.bounds,visible:index<draws.length,castShadow:index>=draws.length,material:material||null,blend:d.material.bundle.renderSettings.mode==='Blend',doubleSided:d.doubleSided??d.material.bundle.renderSettings.doubleSided};
      });
      const wires=new Map();for(const d of draws)if((wire||selected.includes(d.e.object.id))&&!wires.has(d.e.object.id)){const lod=view.sceneSelectedLODs.get(d.e.object.id),asset=lod?.asset||mesh(d).asset,id=asset.metadata.payloadSHA256;meshes.set(id,owner.meshes.has(id)?{id}:{id,asset});wires.set(d.e.object.id,{mesh:id,model:Array.from(d.e.matrix)});}
      const lines=[],ink=view.wireColor;if(grid){for(let n=-10;n<=10;n++){view.line(lines,[-10,.002,n],[10,.002,n],[...ink,.5],.014);view.line(lines,[n,.002,-10],[n,.002,10],[...ink,.5],.014);}for(const [p,color]of [[[2,0,0],[1,.3,.3,1]],[[0,2,0],[.3,1,.3,1]],[[0,0,2],[.3,.5,1,1]]])view.line(lines,[0,.01,0],p,color,.025);}
      NativePreview.timing(view,'Native OpenGL');
      const start=performance.now(),target=view.target;
      const frame=NativeHost.call({op:'scene-render',owner:owner.id,width:target.w,height:target.h,time:view.materialTime,diagnostic:wire,meshes:[...meshes.values()],images:[...images.values()],draws:rows,wires:[...wires.values()],wireColor:[...ink,1],lines,
        graphics:{aa:view.settings.aa,texture:view.settings.textureQuality,mip:view.settings.mipDistance,shadow:({0:0,1024:1,2048:2,4096:3})[view.settings.shadowSize]},lights:view.pbrLights,camera:{eye:view.eye,target:camera.target,fov:camera.fov||45,near:camera.near||.05,far:camera.far||1000},background});
      owner.pixels=NativePixels.read(frame,owner.pixels?.length===frame.width*frame.height*4?owner.pixels:new Uint8ClampedArray(frame.width*frame.height*4));frame.pixels=owner.pixels;NativePreview.blit(view,frame);this.failures.delete(view);owner.meshes=new Set(meshes.keys());view.nativeSceneBackend=frame.backend;view.nativeSceneFrame=frame;view.nativeSceneError='';view.nativeSceneCpuMs=performance.now()-start;view.frameStats={vertices:frame.vertices,polygons:frame.polygons,drawCalls:frame.drawCalls};return true;
    }catch(error){this.release(view);NativePreview.timing(view,'Source WebGL');view.nativeSceneBackend='Source WebGL';view.nativeSceneError=error.message;this.failures.set(view,{project,settings:view.settings,context:view.contextGeneration,wire});return false;}
  }
};
const sourceNativeSceneDispose=Render3D.View.prototype.dispose;
Render3D.View.prototype.dispose=function(){NativeScene.release(this);return sourceNativeSceneDispose.call(this);};
