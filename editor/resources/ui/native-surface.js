'use strict';
// Use the editor's accepted GL330 artifact and registry, including instance/Runtime parameter values.
const NativeSurface={
  encoded:new WeakMap(),
  images:new WeakMap(),builtinGraphs:new WeakMap(),
  builtin(material){
    if(material?.bundle?.sourceKind!=='Graph'||typeof NativeBuiltinGraphs==='undefined'||!NativeBuiltinGraphs[material.masterId])return false;
    const graph=material.bundle.graph;let value=this.builtinGraphs.get(graph);
    if(value===undefined){const {layout,...source}=graph;value=EditorContractCore.canonical(source)===EditorContractCore.canonical(NativeBuiltinGraphs[material.masterId]);this.builtinGraphs.set(graph,value);}return value;
  },
  image(descriptor,binding){
    let views=this.images.get(descriptor.asset);if(!views)this.images.set(descriptor.asset,views=new Map());
    const key=descriptor.key+'|'+descriptor.samplerKey;let value=views.get(key);
    if(!value){const id=EditorContractCore.sha256(EditorContractCore.canonical([descriptor.view.canonical,descriptor.view.policy,binding.sampler]));value={id,view:descriptor.view,sampler:binding.sampler,pixelsBase64:EditorImages.base64(descriptor.decoded.pixels)};views.set(key,value);}return value;
  },
  supported:material=>material?.bundle?.abiVersion==='surface-1'&&material.bundle.portabilityMode==='portable'&&material.bundle.extensions.alkkagiEditor.pass==='Surface'&&['Graph','Code'].includes(material.bundle.sourceKind)&&material.registry.filter(p=>['Texture2D','Normal'].includes(p.type)).length<=15,
  opticsUniforms:{u_AltangOpaque:'sampler2D',u_AltangHasOpaque:'bool'},
  optical(material){
    return material?.masterId==='MM_ClearPBR'&&material.bundle.sourceKind==='Graph'&&material.bundle.renderSettings.mode==='Blend'
      &&material.registry.filter(p=>['Texture2D','Normal'].includes(p.type)).length<=14
      &&['ior','refraction_pixels','specular'].every(key=>material.registry.some(p=>p.id==='MM_ClearPBR_'+key&&p.type==='Scalar'));
  },
  refracts(material){return this.optical(material)&&material.values.MM_ClearPBR_refraction_pixels>0&&material.values.MM_ClearPBR_ior>1;},
  captureOpaque(view){
    const gl=view.gl,target=view.target;
    const read=gl.getParameter(gl.READ_FRAMEBUFFER_BINDING),draw=gl.getParameter(gl.DRAW_FRAMEBUFFER_BINDING);
    try{
      if(!target.opaque){
        const memory=view.memory(),used=view.previewActive?memory.editorUsed:memory.gameUsed;
        const budget=view.previewActive?memory.editorBudget:memory.gameReserve;
        if(used+target.w*target.h*4>budget)return null;
        const oldTexture=gl.getParameter(gl.TEXTURE_BINDING_2D);
        const texture=gl.createTexture(),frame=gl.createFramebuffer();
        try{
          if(!texture||!frame)return null;
          gl.bindTexture(gl.TEXTURE_2D,texture);
          gl.texStorage2D(gl.TEXTURE_2D,1,gl.RGBA8,target.w,target.h);
          for(const [key,value] of [[gl.TEXTURE_MIN_FILTER,gl.LINEAR],[gl.TEXTURE_MAG_FILTER,gl.LINEAR],[gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE],[gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE]])gl.texParameteri(gl.TEXTURE_2D,key,value);
          gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,frame);gl.framebufferTexture2D(gl.DRAW_FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,texture,0);
          if(gl.checkFramebufferStatus(gl.DRAW_FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE)return null;
          target.opaque={texture,frame};
        }finally{
          gl.bindTexture(gl.TEXTURE_2D,oldTexture);
          if(!target.opaque){gl.deleteFramebuffer(frame);gl.deleteTexture(texture);}
        }
      }
      gl.bindFramebuffer(gl.READ_FRAMEBUFFER,target.msaa||target.frame);
      gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,target.opaque.frame);
      gl.blitFramebuffer(0,0,target.w,target.h,0,0,target.w,target.h,gl.COLOR_BUFFER_BIT,gl.NEAREST);
      return target.opaque.texture;
    }finally{gl.bindFramebuffer(gl.READ_FRAMEBUFFER,read);gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,draw);}
  },
  previewBackdrop(view,color){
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
  },
  shader(material,artifact){
    if(!this.optical(material)||artifact?.pass!=='Surface')return artifact;
    let {fragment}=artifact.sources;
    const surface='vec3 n=tangentWorld(normal);if(!gl_FrontFacing)n=-n;';
    const main='void main(){',output='o_Color=vec4(clamp(shadePBR(';
    if(!fragment.includes(surface)||!fragment.includes(output)||!fragment.includes(main))return artifact;
    const param=key=>material.registry.find(p=>p.id==='MM_ClearPBR_'+key).uniform;
    fragment=fragment.replace('vec3 shadePBR(','vec3 altangNormal;float altangRoughness;\nvec3 shadePBR(')
      .replace(surface,surface+'altangNormal=n;altangRoughness=rough;');
    fragment=fragment.replace(main,`uniform sampler2D u_AltangOpaque;
uniform bool u_AltangHasOpaque;
uniform mat4 u_View;
void altangOpticalOutput(){
  vec3 eye=safeNormal(u_CameraPosition-v_World,altangNormal);
  vec3 light=safeNormal(u_DirectionalDirection,altangNormal);
  vec3 halfway=safeNormal(eye+light,altangNormal);
  float ior=clamp(${param('ior')},1.0,2.5);
  float f=(ior-1.0)/(ior+1.0);
  float shine=pow(max(dot(altangNormal,halfway),0.0),mix(280.0,12.0,clamp(altangRoughness,0.0,1.0)));
  vec3 highlight=clamp(shine*step(0.0001,dot(altangNormal,light))*f*f*14.0*clamp(${param('specular')},0.0,2.0)*u_DirectionalColor,0.0,1.0);
  float alpha=o_Color.a;
  float strength=clamp(${param('refraction_pixels')},0.0,128.0);
  if(u_AltangHasOpaque&&strength>0.0&&ior>1.0){
    vec3 transmitted=refract(-eye,altangNormal,1.0/ior);
    vec2 uv=gl_FragCoord.xy/u_Resolution;
    vec2 distanceToEdge=min(uv,vec2(1.0)-uv);
    float edge=smoothstep(0.0,0.035,min(distanceToEdge.x,distanceToEdge.y));
    vec2 offset=(mat3(u_View)*(transmitted+eye)).xy*strength*(u_Resolution.y/1080.0)/u_Resolution;
    vec3 behind=texture(u_AltangOpaque,clamp(uv+edge*offset,0.0,1.0)).rgb;
    vec3 base=mix(behind,o_Color.rgb,alpha);
    o_Color=vec4(base+highlight*(1.0-base),1.0);
  }else{
    float coverage=max(highlight.r,max(highlight.g,highlight.b));
    float outAlpha=alpha+(1.0-alpha)*coverage;
    o_Color=vec4((o_Color.rgb*alpha*(1.0-coverage)+highlight)/max(outAlpha,0.0001),outAlpha);
  }
}
${main}`);
    fragment=fragment.slice(0,fragment.lastIndexOf('}'))+'altangOpticalOutput();\n}';
    return {...artifact,optics:true,sources:{...artifact.sources,fragment},manifest:{...artifact.manifest,uniforms:[...artifact.manifest.uniforms,
      ...Object.entries(this.opticsUniforms).map(([name,type])=>({name,type,arrayLength:1,usage:'optional',parameterId:null,samplerUnit:name==='u_AltangOpaque'?14:null}))]}};
  },
  encode(material,assets=material.assets||editorDB.snapshot.assets){
    if(!this.supported(material))throw Error('NATIVE_SURFACE_PROFILE');
    const b=material.bundle,key=EditorContractCore.canonical([material.values,material.switches]),cached=this.encoded.get(material);
    if(cached?.assets===assets&&cached.bundle===b&&cached.registry===material.registry&&cached.key===key)return cached.value;
    const master={id:material.masterId,committedBundle:b,draftBundle:b,registries:{[material.schemaRevision]:material.registry}};
    const artifact=MaterialCompiler.generate(master,material.switches,b).artifacts.find(a=>a.target==='opengl33-glsl330'&&a.pass==='Surface');
    if(!artifact)throw Error('NATIVE_SURFACE_GL330_REQUIRED');
    const images=new Map(),parameters=material.registry.filter(p=>p.type!=='StaticSwitch').map(p=>{
      let value=structuredClone(material.values[p.id]);
      if(['Texture2D','Normal'].includes(p.type)&&value){const image=this.image(EditorImages.descriptor(assets,value),value);images.set(image.id,image);value=image.id;}
      return {id:p.id,name:p.uniform,type:p.type,value};
    });
    const value={row:{masterId:'native-surface',settings:b.renderSettings,program:this.shader(material,artifact).sources,parameters},images:[...images.values()]};this.encoded.set(material,{assets,bundle:b,registry:material.registry,key,value});return value;
  }
};
