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
    const value={row:{masterId:'native-surface',settings:b.renderSettings,program:artifact.sources,parameters},images:[...images.values()]};this.encoded.set(material,{assets,bundle:b,registry:material.registry,key,value});return value;
  }
};
