/* Single-file project storage. Data blocks are parsed, never executed. */
(function(root,factory){if(typeof module==='object'&&module.exports)module.exports=factory(require('../contracts/reference/core.js'));else root.EditorPersistence=factory(root.EditorContractCore);})(typeof globalThis==='object'?globalThis:this,function(C){
'use strict';
const HTML_LIMIT=134217728,PROJECT_LIMIT=67108864,WORK_LIMIT=536870912;
const sourceOpen='<script id="editor-source" type="application/json">',payloadOpen='<script id="editor-project" type="application/json">',close='</'+'script>';
const safeJSON=value=>JSON.stringify(value).replace(/</g,'\\u003c').replace(/\u2028/g,'\\u2028').replace(/\u2029/g,'\\u2029');
function textLimit(text,limit){if(typeof text!=='string'||text.length>limit||C.utf8(text).length>limit)C.fail('STORAGE_BYTES');return text;}
function parse(text,limit=PROJECT_LIMIT){
 textLimit(text,limit);let depth=0,string=false,escape=false,items=0;
 for(const c of text){if(string){if(escape)escape=false;else if(c==='\\')escape=true;else if(c==='"')string=false;}else if(c==='"')string=true;else if(c==='{'||c==='['){if(++items>1000000)C.fail('STORAGE_ITEMS');if(++depth>128)C.fail('STORAGE_DEPTH');}else if(c==='}'||c===']')depth--;else if(c===','&&++items>1000000)C.fail('STORAGE_ITEMS');}
 const value=JSON.parse(text);C.canonical(value);return value;
}
function envelope(project){const profiles={1:'alkkagi-editor-v1',2:'alkkagi-editor-enhanced-v1',3:'alkkagi-editor-rig-v1'};const profile=profiles[project.schemaVersion];if(!profile)C.fail('STORAGE_VERSION');return {format:'alkkagi-editor-html',version:project.schemaVersion,profile,project};}
function project(text){return unpack(parse(text));}
function unpack(data){const profiles={1:'alkkagi-editor-v1',2:'alkkagi-editor-enhanced-v1',3:'alkkagi-editor-rig-v1'};if(!data||data.format!=='alkkagi-editor-html'||!Object.hasOwn(profiles,data.version)||data.profile!==profiles[data.version]||data.project?.schemaVersion!==data.version||data.project?.extensions?.alkkagiEditor?.profile!==data.profile||Object.keys(data).sort().join(',')!=='format,profile,project,version')C.fail('STORAGE_VERSION');return data.project;}
function extract(html){
 textLimit(html,HTML_LIMIT);const values=[];
 for(const m of html.matchAll(/<script\b([^>]*)>([\s\S]*?)<\/script\s*>/gi)){
  const attrs=Object.fromEntries([...m[1].matchAll(/([\w-]+)\s*=\s*(["'])(.*?)\2/g)].map(a=>[a[1].toLowerCase(),a[3]]));
  if(attrs.id==='editor-project'){if(attrs.type!=='application/json')C.fail('STORAGE_DATA_TYPE');values.push(m[2]);}
 }
 if(values.length!==1)C.fail('STORAGE_PAYLOAD_COUNT');if(html.length*2+values[0].length*6>WORK_LIMIT)C.fail('STORAGE_WORKSPACE');return project(values[0]);
}
function scaffold(text){const source=parse(text,HTML_LIMIT);if(source.version!==1||typeof source.prefix!=='string'||typeof source.suffix!=='string'||Object.keys(source).sort().join(',')!=='prefix,sha256,suffix,version'||C.sha256(source.prefix+'\0'+source.suffix)!==source.sha256)C.fail('STORAGE_SOURCE_HASH');for(const match of (source.prefix+source.suffix).matchAll(/<script\b([^>]*)>[\s\S]*?<\/script\s*>/gi))if(/\bid=["']editor-(?:source|project)["']/.test(match[1]))C.fail('STORAGE_NESTED_SOURCE');return Object.freeze(source);}
// Validated Image.data is ASCII Base64; omit it while measuring the small JSON shell.
const sourceSizes=new WeakMap(),asciiPayloads=new WeakMap(),jsonSizes=new WeakMap(),itemCounts=new WeakMap(),immutableJSONValues=new WeakSet();
function immutableJSON(v,depth=0){if(v===null||typeof v==='string'||typeof v==='boolean')return true;if(typeof v==='number')return Number.isFinite(v);if(!v||typeof v!=='object'||depth>=128)return false;if(immutableJSONValues.has(v))return true;if(!Object.isFrozen(v)||!Array.isArray(v)&&![Object.prototype,null].includes(Object.getPrototypeOf(v)))return false;if(Object.values(Object.getOwnPropertyDescriptors(v)).some(d=>!Object.hasOwn(d,'value')||!immutableJSON(d.value,depth+1)))return false;immutableJSONValues.add(v);return true;}
function jsonSize(value){let size=value&&typeof value==='object'?jsonSizes.get(value):null;if(size)return size;
 // Frozen JSON containers share unchanged children across commands and Graph view updates.
 if(value&&typeof value==='object'&&immutableJSON(value)&&!['Image','Environment','Audio'].includes(value.kind)){
  const array=Array.isArray(value),entries=array?value:Object.entries(value);size={chars:2,bytes:2};
  for(let i=0;i<entries.length;i++){const child=jsonSize(array?entries[i]:entries[i][1]),key=array?{chars:0,bytes:0}:jsonSize(entries[i][0]);size.chars+=child.chars+key.chars+(array?0:1)+(i?1:0);size.bytes+=child.bytes+key.bytes+(array?0:1)+(i?1:0);}
  jsonSizes.set(value,size);return size;
 }
 let data=value,extra=0;if(value&&['Image','Environment','Audio'].includes(value.kind)&&typeof value.data==='string'&&(asciiPayloads.get(value)===value.data||/^[A-Za-z0-9+/]*={0,2}$/.test(value.data))){asciiPayloads.set(value,value.data);extra=value.data.length;data={...value,data:''};}
 const text=safeJSON(data);size={chars:text.length+extra,bytes:C.utf8(text).length+extra};if(value&&typeof value==='object'&&immutableJSON(value))jsonSizes.set(value,size);return size;
}
function projectSize(project){const cached=jsonSizes.get(project);if(cached)return cached;let chars=2,bytes=2;const keys=Object.keys(project);for(const [i,key]of keys.entries()){const k=jsonSize(key);let size;
 if(key==='assets'){size=jsonSizes.get(project.assets);if(!size){size={chars:2,bytes:2};for(const [j,asset]of project.assets.entries()){const a=jsonSize(asset);size.chars+=a.chars+(j?1:0);size.bytes+=a.bytes+(j?1:0);}jsonSizes.set(project.assets,size);}}
 else size=jsonSize(project[key]);chars+=k.chars+1+size.chars+(i?1:0);bytes+=k.bytes+1+size.bytes+(i?1:0);}
 const size={chars,bytes};jsonSizes.set(project,size);return size;
}
function checkItems(value,limit=1000000){
 if(!Number.isInteger(limit)||limit<1||limit>1000000)C.fail('STORAGE_ITEMS');let items=0;function visit(v,depth){if(!v||typeof v!=='object')return -1;if(depth>=128)C.fail('STORAGE_DEPTH');const cached=itemCounts.get(v);if(cached){if(depth+cached.height>=128)C.fail('STORAGE_DEPTH');items+=cached.count;if(items>limit)C.fail('STORAGE_ITEMS');return cached.height;}const before=items,keys=Array.isArray(v)?null:Object.keys(v),count=keys?keys.length:v.length;let height=0;items+=Math.max(1,count);if(items>limit)C.fail('STORAGE_ITEMS');if(keys)for(const k of keys)height=Math.max(height,1+visit(v[k],depth+1));else for(const item of v)height=Math.max(height,1+visit(item,depth+1));if(immutableJSON(v))itemCounts.set(v,{count:items-before,height});return height;}visit(value,0);return items;
}
function checkStorage(source,project){
 checkItems(envelope(project));
 let chars,bytes;
 if(immutableJSON(project)){const p=projectSize(project),outer=safeJSON({...envelope(project),project:null});chars=outer.length-4+p.chars;bytes=C.utf8(outer).length-4+p.bytes;}
 else{
 let imageBytes=0;const assets=project.assets.map(a=>{if(!['Image','Environment','Audio'].includes(a.kind)||typeof a.data!=='string')return a;const cached=asciiPayloads.get(a);if(cached!==a.data){if(!/^[A-Za-z0-9+/]*={0,2}$/.test(a.data))return a;if(Object.isFrozen(a)&&Object.getOwnPropertyDescriptor(a,'data')?.value===a.data)asciiPayloads.set(a,a.data);}imageBytes+=a.data.length;return {...a,data:''};});
 const data=safeJSON(envelope({...project,assets}));chars=data.length+imageBytes;bytes=C.utf8(data).length+imageBytes;
 }
 let size=Object.isFrozen(source)?sourceSizes.get(source):null;
 if(!size){const src=safeJSON(source),shell=source.prefix+sourceOpen+src+close+'\n'+payloadOpen+close+'\n'+source.suffix;size={chars:shell.length,bytes:C.utf8(shell).length,work:(src.length+source.prefix.length+source.suffix.length)*2};if(Object.isFrozen(source))sourceSizes.set(source,size);}
 if(bytes>PROJECT_LIMIT||size.bytes+bytes>HTML_LIMIT)C.fail('STORAGE_BYTES','저장 가능한 프로젝트 용량을 초과합니다');
 if(size.work+chars*2>WORK_LIMIT||(size.chars+chars)*2+chars*6>WORK_LIMIT)C.fail('STORAGE_WORKSPACE','저장·복원 작업 용량을 초과합니다');
 return {projectBytes:bytes,htmlBytes:size.bytes+bytes};
}
function html(source,project){
 checkStorage(source,project);
 const data=safeJSON(envelope(project));textLimit(data,PROJECT_LIMIT);const src=safeJSON(source);if((src.length+data.length+source.prefix.length+source.suffix.length)*2>WORK_LIMIT)C.fail('STORAGE_WORKSPACE');
 const output=source.prefix+sourceOpen+src+close+'\n'+payloadOpen+data+close+'\n'+source.suffix;textLimit(output,HTML_LIMIT);return output;
}
const nativeStorageSource=Object.freeze({});sourceSizes.set(nativeStorageSource,{"chars":17274961,"bytes":18283827,"work":34549676});
return {HTML_LIMIT,PROJECT_LIMIT,WORK_LIMIT,safeJSON,parse,project,unpack,envelope,extract,scaffold,checkStorage,html,checkItems,checkNativeStorage:project=>checkStorage(nativeStorageSource,project)};
});
