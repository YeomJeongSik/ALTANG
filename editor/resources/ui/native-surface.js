'use strict';
// Use the editor's accepted GL330 artifact and registry, including instance/Runtime parameter values.
const NativeSurface={
  encoded:new WeakMap(),bundles:new WeakMap(),artifacts:new WeakMap(),
  images:new WeakMap(),builtinGraphs:new WeakMap(),
  builtin(material){
    if(material?.bundle?.sourceKind!=='Graph'||typeof NativeBuiltinGraphs==='undefined'||!NativeBuiltinGraphs[material.masterId])return false;
    const graph=material.bundle.graph;let value=this.builtinGraphs.get(graph);
    if(value===undefined){const {layout,...source}=graph;value=EditorContractCore.canonical(source)===EditorContractCore.canonical(NativeBuiltinGraphs[material.masterId]);this.builtinGraphs.set(graph,value);}return value;
  },
  image(descriptor,binding){
    let views=this.images.get(descriptor.asset);if(!views)this.images.set(descriptor.asset,views=new Map());
    const key=descriptor.key+'|'+descriptor.samplerKey;let value=views.get(key);
    if(!value){value=this.binding([descriptor.asset],binding);views.set(key,value);}return value;
  },
  binding(assets,binding){
    const asset=assets.find(a=>a.id===binding.imageAssetId&&a.kind==='Image'),view=asset?.metadata.views.find(v=>v.id===binding.viewId);
    if(!asset||asset.metadata.imageRevision!==binding.imageRevision||!view)throw Error('IMAGE_REFERENCE');
    EditorContractCore.textureBinding(view.policy,binding.sampler);
    const id=EditorContractCore.sha256(EditorContractCore.canonical([view.canonical,view.policy,binding.sampler,asset.metadata.sourceSHA256]));
    const header=asset.metadata.mime==='image/png'?atob(asset.data.slice(0,48)):'';
    if(header.charCodeAt(24)===8&&[0,2,4,6].includes(header.charCodeAt(25))&&view.policy.orientation==='stored'&&view.canonical.metadata.width<=4096&&view.canonical.metadata.height<=4096)
      return {id,view,sampler:binding.sampler,sourcePNG:asset.data,sourceSHA256:asset.metadata.sourceSHA256};
    const descriptor=EditorImages.descriptor(assets,binding);
    return {id,view,sampler:binding.sampler,pixelsBase64:EditorImages.base64(descriptor.decoded.pixels)};
  },
  supported:material=>material?.bundle?.abiVersion==='surface-1'&&material.bundle.portabilityMode==='portable'&&material.bundle.extensions.alkkagiEditor.pass==='Surface'&&['Graph','Code'].includes(material.bundle.sourceKind)&&material.registry.filter(p=>['Texture2D','Normal'].includes(p.type)).length<=15,
  opticsUniforms:{u_AltangOpaque:'sampler2D',u_AltangDepth:'sampler2D',u_AltangEnvironment:'sampler2D',u_AltangHasOpaque:'bool',u_AltangHasEnvironment:'bool',u_AltangEnvironmentRotation:'mat3',u_AltangEnvironmentYaw:'float',u_AltangEnvironmentScale:'float'},
  opticsParameters(material){
    if(!material?.registry||material.bundle.renderSettings.mode!=='Blend')return null;
    const names={ior:'Index of Refraction',refraction_pixels:'Screen Refraction (px)',specular:'Specular Strength'};
    const result=Object.fromEntries(Object.entries(names).map(([key,name])=>[key,material.registry.find(p=>p.type==='Scalar'&&(p.name===name||p.id==='MM_ClearPBR_'+key))]));
    return Object.values(result).every(Boolean)?result:null;
  },
  opticsBody(fragment){
    if(typeof fragment!=='string')return null;
    const start=fragment.indexOf('vec3 shadePBR('),end=fragment.indexOf('\n}',start)+2;if(start<0||end<=start)return null;
    const body=fragment.slice(start,end);
    return body.includes('vec3 n=tangentWorld(normal);if(!gl_FrontFacing)n=-n;')&&body.includes('base*u_AmbientColor*ao+brdf(base,metallic,rough')&&body.includes('return result;')?body:null;
  },
  optical(material){
    if(!this.opticsParameters(material)||!['Graph','Code'].includes(material.bundle.sourceKind)||material.registry.filter(p=>['Texture2D','Normal'].includes(p.type)).length>12)return false;
    if(material.bundle.sourceKind==='Code'){const sources=Object.values(material.bundle.codeSources||{});return sources.length>0&&sources.every(source=>!!this.opticsBody(source.fragment));}
    return true;
  },
  refracts(material){const p=this.opticsParameters(material);return this.optical(material)&&material.values[p.refraction_pixels.id]>0&&material.values[p.ior.id]>1;},
  captureOpaque(view){
    const gl=view.gl,target=view.target;
    const read=gl.getParameter(gl.READ_FRAMEBUFFER_BINDING),draw=gl.getParameter(gl.DRAW_FRAMEBUFFER_BINDING);
    try{
      if(!target.opaque){
        const memory=view.memory(),used=view.previewActive?memory.editorUsed:memory.gameUsed;
        const budget=view.previewActive?memory.editorBudget:memory.gameReserve;
        if(used+target.w*target.h*8>budget)return null;
        const oldTexture=gl.getParameter(gl.TEXTURE_BINDING_2D);
        const texture=gl.createTexture(),depth=gl.createTexture(),frame=gl.createFramebuffer();
        try{
          if(!texture||!depth||!frame)return null;
          gl.bindTexture(gl.TEXTURE_2D,texture);
          gl.texStorage2D(gl.TEXTURE_2D,1,gl.RGBA8,target.w,target.h);
          for(const [key,value] of [[gl.TEXTURE_MIN_FILTER,gl.LINEAR],[gl.TEXTURE_MAG_FILTER,gl.LINEAR],[gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE],[gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE]])gl.texParameteri(gl.TEXTURE_2D,key,value);
          gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,frame);gl.framebufferTexture2D(gl.DRAW_FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,texture,0);
          gl.bindTexture(gl.TEXTURE_2D,depth);gl.texStorage2D(gl.TEXTURE_2D,1,gl.DEPTH_COMPONENT24,target.w,target.h);
          for(const [key,value] of [[gl.TEXTURE_MIN_FILTER,gl.NEAREST],[gl.TEXTURE_MAG_FILTER,gl.NEAREST],[gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE],[gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE]])gl.texParameteri(gl.TEXTURE_2D,key,value);
          gl.framebufferTexture2D(gl.DRAW_FRAMEBUFFER,gl.DEPTH_ATTACHMENT,gl.TEXTURE_2D,depth,0);
          if(gl.checkFramebufferStatus(gl.DRAW_FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE)return null;
          target.opaque={texture,depth,frame};
        }finally{
          gl.bindTexture(gl.TEXTURE_2D,oldTexture);
          if(!target.opaque){gl.deleteFramebuffer(frame);gl.deleteTexture(texture);gl.deleteTexture(depth);}
        }
      }
      gl.bindFramebuffer(gl.READ_FRAMEBUFFER,target.msaa||target.frame);
      gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,target.opaque.frame);
      gl.blitFramebuffer(0,0,target.w,target.h,0,0,target.w,target.h,gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT,gl.NEAREST);
      return target.opaque.texture;
    }finally{gl.bindFramebuffer(gl.READ_FRAMEBUFFER,read);gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,draw);}
  },
  previewBackdrop(view,color){
    view.nativeOpticalEnvironment=null;
    const gl=view.gl,{w,h}=view.target,box=gl.getParameter(gl.SCISSOR_BOX),scissor=gl.isEnabled(gl.SCISSOR_TEST);
    gl.enable(gl.SCISSOR_TEST);
    gl.clearColor(.64*color[0]+.234,.64*color[1]+.2592,.64*color[2]+.2808,1);
    for(let i=1;i<12;i+=2){const x=Math.floor(w*i/12);gl.scissor(x,0,Math.floor(w*(i+1)/12)-x,h);gl.clear(gl.COLOR_BUFFER_BIT);}
    gl.clearColor(...color);gl.scissor(...box);if(!scissor)gl.disable(gl.SCISSOR_TEST);
  },
  bindOptics(view,material){
    if(!view.activeProgram.altangOptics)return;
    const gl=view.gl,texture=this.refracts(material)&&view.opticalBackground;
    gl.activeTexture(gl.TEXTURE0+14);gl.bindSampler(14,null);gl.bindTexture(gl.TEXTURE_2D,texture||view.white);
    view.uniform('u_AltangOpaque','int',14);view.uniform('u_AltangHasOpaque','int',!!texture);
    gl.activeTexture(gl.TEXTURE0+13);gl.bindSampler(13,null);gl.bindTexture(gl.TEXTURE_2D,texture?view.target.opaque.depth:view.white);view.uniform('u_AltangDepth','int',13);
    const environment=view.nativeOpticalEnvironment;
    gl.activeTexture(gl.TEXTURE0+12);gl.bindSampler(12,null);gl.bindTexture(gl.TEXTURE_2D,environment?.texture||view.white);view.uniform('u_AltangEnvironment','int',12);view.uniform('u_AltangHasEnvironment','int',!!environment);
    view.uniform('u_AltangEnvironmentRotation','mat3',environment?.rotation||new Float32Array([1,0,0,0,1,0,0,0,1]));view.uniform('u_AltangEnvironmentYaw','float',environment?.yaw||0);view.uniform('u_AltangEnvironmentScale','float',environment?.scale??1);
  },
  environment(view,project){
    view.nativeOpticalEnvironment=null;
    for(const e of SceneProject.world(project).values())if(e.active&&e.visible&&e.collectionVisible!==false){
      const c=e.object.components.find(c=>c.type==='Skybox');if(!c)continue;
      const asset=project.assets.find(a=>a.id===c.environmentId),resource=view.environmentTextures?.get(asset?.metadata.sourceSHA256);
      if(resource){const inverse=Render3D.inverse(SceneProject.matrix({...SceneProject.transform(),rotation:e.object.transform.rotation}));view.nativeOpticalEnvironment={texture:resource.texture,rotation:new Float32Array([inverse[0],inverse[1],inverse[2],inverse[4],inverse[5],inverse[6],inverse[8],inverse[9],inverse[10]]),yaw:c.yaw*Math.PI/180,scale:c.intensity};}break;
    }
  },
  shader(material,artifact){
    if(artifact?.pass!=='Surface')return artifact;
    const detail='smoothstep(18.0,96.0,1.0/max(max(length(dFdx(uv)),length(dFdy(uv))),0.000001))';
    let detailed=artifact.sources.fragment.replace(/(vec2 we_custom_\w+\(vec2 uv,sampler2D heightMap,float scale,[^\n]+\{)/g,`$1\nfloat altangDetail=${detail};scale*=altangDetail;`);
    if(detailed.includes('float altangDetail='))detailed=detailed.replace('float layer=(1.0/layers);','layers=max(4.0,floor(layers*mix(0.35,1.0,altangDetail)));\nfloat layer=(1.0/layers);');
    detailed=detailed.replace(/(vec2 we_custom_\w+\(vec2 uv,float clock,float scale,float speed,float depth,[^\n]+\{)/g,`$1\ndepth*=${detail};`)
      .replace(/(vec3 we_custom_\w+\(vec2 uv,float clock,float scale,float strength,float speed\)\{)/g,`$1\nstrength*=${detail};`)
      .replace(/(float we_custom_\w+\(vec2 uv,float clock,float scale,float speed,float amount\)\{)/g,`$1\namount*=${detail};`);
    artifact={...artifact,sources:{...artifact.sources,fragment:detailed}};
    if(!this.optical(material))return artifact;
    let {fragment}=artifact.sources;
    const surface='vec3 n=tangentWorld(normal);if(!gl_FrontFacing)n=-n;';
    const main='void main(){',output='o_Color=vec4(clamp(shadePBR(';
    if(!this.opticsBody(fragment)||!fragment.includes(output)||!fragment.includes(main))return artifact;
    const parameters=this.opticsParameters(material),param=key=>parameters[key].uniform;
    fragment=fragment.replace('vec3 shadePBR(','vec3 altangNormal,altangSpecular;float altangRoughness;\nvec3 shadePBR(')
      .replace(surface,surface+'altangNormal=n;altangRoughness=rough;');
    const index=fragment.indexOf('vec3 shadePBR('),end=fragment.indexOf('\n}',index)+2;
    if(end<=index)return artifact;
    const body=fragment.slice(index,end).replace('base*u_AmbientColor*ao+brdf(base,metallic,rough','brdf(vec3(0.0),0.0,rough').replaceAll('pointBRDF(base,metallic,rough','pointBRDF(vec3(0.0),0.0,rough').replace('return result;','altangSpecular=result;return base;');
    fragment=fragment.slice(0,index)+body+fragment.slice(end);
    fragment=fragment.replace('mix(vec3(0.04),base,metallic)',`mix(vec3(pow((clamp(${param('ior')},1.0,2.5)-1.0)/(clamp(${param('ior')},1.0,2.5)+1.0),2.0)),base,metallic)`);
    fragment=fragment.replace(main,`uniform sampler2D u_AltangOpaque;
uniform sampler2D u_AltangDepth;
uniform sampler2D u_AltangEnvironment;
uniform bool u_AltangHasOpaque;
uniform bool u_AltangHasEnvironment;
uniform mat3 u_AltangEnvironmentRotation;
uniform float u_AltangEnvironmentYaw,u_AltangEnvironmentScale;
uniform mat4 u_View;
void altangOpticalOutput(){
  vec3 eye=safeNormal(u_CameraPosition-v_World,altangNormal);
  float ior=clamp(${param('ior')},1.0,2.5);
  float f=(ior-1.0)/(ior+1.0);
  float fresnel=f*f+(1.0-f*f)*pow(1.0-clamp(dot(altangNormal,eye),0.0,1.0),5.0);
  vec3 reflected=reflect(-eye,altangNormal);
  vec3 environment=mix(vec3(0.065,0.07,0.075),vec3(0.62,0.7,0.78),smoothstep(-0.2,0.75,reflected.y));
  if(u_AltangHasEnvironment){
    vec3 ray=u_AltangEnvironmentRotation*reflected;
    float c=cos(u_AltangEnvironmentYaw),s=sin(u_AltangEnvironmentYaw);ray.xz=mat2(c,-s,s,c)*ray.xz;
    vec2 at=vec2(atan(ray.z,ray.x)/6.2831853+0.5,acos(clamp(ray.y,-1.0,1.0))/3.14159265);
    vec3 hdr=max(texture(u_AltangEnvironment,at).rgb,vec3(0.0))*u_AltangEnvironmentScale;environment=hdr/(vec3(1.0)+hdr);
  }
  environment=mix(environment,u_AmbientColor,clamp(altangRoughness,0.0,1.0)*0.7);
  vec3 highlight=max(altangSpecular,vec3(0.0))*clamp(${param('specular')},0.0,2.0);
  float alpha=o_Color.a;
  float strength=clamp(${param('refraction_pixels')},0.0,128.0);
  if(u_AltangHasOpaque&&strength>0.0&&ior>1.0){
    vec3 transmitted=refract(-eye,altangNormal,1.0/ior);
    vec2 uv=gl_FragCoord.xy/u_Resolution;
    vec2 distanceToEdge=min(uv,vec2(1.0)-uv);
    float edge=smoothstep(0.0,0.035,min(distanceToEdge.x,distanceToEdge.y));
    vec2 offset=(mat3(u_View)*(transmitted+eye)).xy*strength*(u_Resolution.y/1080.0)/u_Resolution;
    vec2 at=clamp(uv+edge*offset,vec2(0.0),vec2(1.0));
    float valid=smoothstep(gl_FragCoord.z-0.00002,gl_FragCoord.z+0.00008,texture(u_AltangDepth,at).r);
    at=mix(uv,at,valid);
    vec3 behind=texture(u_AltangOpaque,at).rgb;
    vec3 base=mix(behind,o_Color.rgb,alpha);
    o_Color=vec4(mix(base,environment,fresnel*clamp(${param('specular')},0.0,1.0))+highlight,1.0);
  }else{
    highlight+=environment*fresnel*clamp(${param('specular')},0.0,1.0);
    float coverage=max(highlight.r,max(highlight.g,highlight.b));
    float outAlpha=alpha+(1.0-alpha)*coverage;
    o_Color=vec4((o_Color.rgb*alpha*(1.0-coverage)+highlight)/max(outAlpha,0.0001),outAlpha);
  }
}
${main}`);
    fragment=fragment.slice(0,fragment.lastIndexOf('}'))+'altangOpticalOutput();\n}';
    return {...artifact,optics:true,sources:{...artifact.sources,fragment},manifest:{...artifact.manifest,uniforms:[...artifact.manifest.uniforms,
      ...Object.entries(this.opticsUniforms).map(([name,type])=>({name,type,arrayLength:1,usage:'optional',parameterId:null,samplerUnit:({u_AltangOpaque:14,u_AltangDepth:13,u_AltangEnvironment:12})[name]??null}))]}};
  },
  encode(material,assets=material.assets||editorDB.snapshot.assets){
    if(!this.supported(material))throw Error('NATIVE_SURFACE_PROFILE');
    const b=material.bundle,key=EditorContractCore.canonical([material.masterId,material.schemaRevision,material.values,material.switches]),cached=this.encoded.get(material);
    if(cached?.assets===assets&&cached.bundle===b&&cached.registry===material.registry&&cached.key===key)return cached.value;
    let publications=this.bundles.get(b);if(!publications)this.bundles.set(b,publications=new WeakMap());
    let rows=publications.get(assets);if(!rows)publications.set(assets,rows=new Map());
    const shared=rows.get(key);if(shared?.assets===assets&&shared.registry===material.registry){this.encoded.set(material,shared);return shared.value;}
    const master={id:material.masterId,committedBundle:b,draftBundle:b,registries:{[material.schemaRevision]:material.registry}};
    let programs=this.artifacts.get(b);if(!programs)this.artifacts.set(b,programs=new Map());
    const variant=EditorContractCore.canonical([material.masterId,material.schemaRevision,material.switches]),previous=programs.get(variant);
    const artifact=previous?.registry===material.registry?previous.artifact:MaterialCompiler.generate(master,material.switches,b).artifacts.find(a=>a.target==='opengl33-glsl330'&&a.pass==='Surface');
    if(!artifact)throw Error('NATIVE_SURFACE_GL330_REQUIRED');
    programs.set(variant,{registry:material.registry,artifact});
    if(programs.size>32)programs.delete(programs.keys().next().value);
    const images=new Map(),parameters=material.registry.filter(p=>p.type!=='StaticSwitch').map(p=>{
      let value=structuredClone(material.values[p.id]);
      if(['Texture2D','Normal'].includes(p.type)&&value){const image=this.binding(assets,value);images.set(image.id,image);value=image.id;}
      const optical=this.optical(material)&&this.opticsParameters(material),semantic=optical&&Object.entries(optical).find(([,entry])=>entry.id===p.id)?.[0];
      return {id:p.id,name:p.uniform,type:p.type,value,...(semantic?{optical:semantic}:{})};
    });
    const value={row:{masterId:'native-surface',settings:b.renderSettings,program:this.shader(material,artifact).sources,parameters},images:[...images.values()]},record={assets,bundle:b,registry:material.registry,key,value};this.encoded.set(material,record);rows.set(key,record);if(rows.size>32)rows.delete(rows.keys().next().value);return value;
  }
};
(()=>{
  const P=Render3D.WebGL2RenderDevice.prototype,draw=P.drawSkybox;
  if(draw)P.drawSkybox=function(project){NativeSurface.environment(this,project);return draw.call(this,project);};
})();

// Warm only default templates used by the current view; Native and HTML share this policy.
(()=>{
 const usage=EditorMaterials.usage;
 EditorMaterials.usage=function(project,entries=[]){
  const rows=usage(project,entries);if(typeof NativeStoneMaterialRefs==='undefined')return rows;
  const required=new Set(),collect=value=>{
   if(!value||typeof value!=='object')return;
   if(value.kind==='Instance'){required.add(value.id);return;}
   for(const item of Object.values(value))if(item&&typeof item==='object')collect(item);
  };
  collect(project.sceneObjects);collect(FinderProject.data(project)?.gamePin?.content.sceneObjects);
  collect(project.gameSettings?.codeGame?.resources);collect(project.extensions.alkkagiEditor.enhanced?.visuals);collect(entries);
  for(const template of project.extensions.alkkagiEditor.visualTemplates)if(template.materialRef.id!==NativeStoneMaterialRefs[template.id])collect(template.materialRef);
  if(!globalThis.SceneWorkspace?.enabled&&typeof game!=='undefined'&&game){
   required.add(NativeStoneMaterialRefs.field);
   for(const unit of game.s.units){const ref=EditorMaterials.defaultUnitMaterial(project,unit).ref;if(ref.kind==='Instance')required.add(ref.id);}
  }
  const defaults=new Set([...Object.values(NativeStoneMaterialRefs),...EditorMaterials.teamMaterialRefs(project).filter(ref=>ref.kind==='Instance').map(ref=>ref.id)]);
  return rows.filter(m=>m.ref?.kind!=='Instance'||!defaults.has(m.ref.id)||required.has(m.ref.id));
 };
})();
