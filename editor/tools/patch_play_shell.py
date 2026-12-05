"""Remove non-play pages from the Native shell; preserve the standalone export source."""
from html.parser import HTMLParser
from pathlib import Path
import base64,hashlib,json,re


def compatible_source(source):
    from patch_runtime import patch_optics,patch_team_materials
    resources=Path(__file__).resolve().parents[1]/'resources/ui'
    suffix=patch_optics(source['suffix'])
    tag='/* @export-module src/materials.js */\n'
    begin=suffix.index('\n'+tag)+1;end=suffix.index('/* @export-end */',begin)
    suffix=suffix[:begin]+tag+(resources/'modules/materials.js').read_text(encoding='utf-8')+suffix[end:]
    tag='<script id="engine-script">';begin=suffix.index(tag)+len(tag);end=suffix.index('</script>',begin)
    suffix=suffix[:begin]+patch_team_materials(suffix[begin:end])+suffix[end:]
    # The standalone renderer shares the optical adapter, never Native host calls.
    surface=(resources/'native-surface.js').read_text(encoding='utf-8').replace('</script','<\\/script')
    bindings=json.loads((resources.parents[1]/'assets/stone-materials.json').read_text(encoding='utf-8'))['bindings']
    defaults='globalThis.NativeStoneMaterialRefs='+json.dumps(bindings,ensure_ascii=False,separators=(',',':')).replace('<','\\u003c')+';\n'
    suffix=suffix.replace(tag,'<script>\n'+defaults+surface+'\n</script>\n'+tag,1)
    return {**source,'suffix':suffix,'sha256':hashlib.sha256((source['prefix']+'\0'+suffix).encode('utf-8')).hexdigest()}


def patch(text,output):
    template=r'(<script id="editor-source" type="application/json">)(.*?)(</script>)'
    match=re.search(template,text,re.S)
    if not match:raise ValueError('EXPORT_SOURCE_ANCHOR')
    source=compatible_source(json.loads(match[2]))
    (output/'native-export-source.json').write_text(json.dumps(source,ensure_ascii=False,separators=(',',':')),encoding='utf-8')
    text=text[:match.start(2)]+text[match.end(2):]
    font=r'data:font/woff;base64,([A-Za-z0-9+/=]+)'
    matches=list(re.finditer(font,text))
    if len(matches)!=1:raise ValueError('NATIVE_FONT_ANCHOR')
    (output/'native-pretendard.woff').write_bytes(base64.b64decode(matches[0][1],validate=True))
    text=re.sub(font,'native-pretendard.woff',text,count=1)
    for name,file in [('FBX_WORKER_SOURCE','native-fbx-worker.js'),('HDRI_WORKER_SOURCE','native-hdri-worker.js')]:
        pattern=r'const '+name+r'=("(?:[^"\\]|\\.)*");'
        match=re.search(pattern,text)
        if not match:raise ValueError(name+'_ANCHOR')
        (output/file).write_text(json.loads(match[1]),encoding='utf-8')
        text=text[:match.start()]+text[match.end():]
    worker="URL.createObjectURL(new Blob([options?.kind==='hdri'?HDRI_WORKER_SOURCE:FBX_WORKER_SOURCE],{type:'text/javascript'}))"
    if text.count(worker)!=1:raise ValueError('IMPORT_WORKER_ANCHOR')
    text=text.replace(worker,"options?.kind==='hdri'?'native-hdri-worker.js':'native-fbx-worker.js'",1)
    text=text.replace('worker?.terminate();URL.revokeObjectURL(workerURL);','worker?.terminate();',1)
    text=text.replace('/* The only allowed Worker bootstrap: source is embedded at build time, never a caller URL. */','/* Fixed package Workers only; project input cannot select executable URLs. */',1)

    # This inline script mixes shared play selectors with planning-page initialization.
    match=next(m for m in re.finditer(r'<script>(.*?)</script>',text,re.S) if 'const comparisons=[' in m[1])
    lines=match[1].splitlines()
    shared='\n'.join(line for line in lines if line.startswith(('function moveSelectionIndicator(', 'function updateDifficultySelection(', 'function updateModeSelection(')))
    bootstrap="\n'use strict';\nconst $=id=>document.getElementById(id);\nlet activeTab=3;\n"+shared+"\nfunction switchTab(index){if(index!==3)return;activeTab=3;$('page-3').hidden=false;}\nswitchTab(3);\n"
    text=text[:match.start(1)]+bootstrap+text[match.end(1):]

    class Pages(HTMLParser):
        def __init__(self):
            super().__init__(convert_charrefs=False)
            self.stack=[];self.spans=[];self.controls=[];self.starts=[0]
            for line in text.splitlines(keepends=True):self.starts.append(self.starts[-1]+len(line))
        def index(self):line,col=self.getpos();return self.starts[line-1]+col
        def handle_starttag(self,tag,attrs):
            values=dict(attrs)
            if values.get('id') in ['angle','angle-number','game-state','actor-title','actor-stats','inspection','power-range','aim-label','fire','cancel-aim','control-reason','battle-log','pause','restart','back-normal','reset-experiment','new-game','statusline']:
                self.controls.append(self.get_starttag_text()+('' if tag=='input' else '</'+tag+'>'))
            remove=(values.get('id') in ['page-0','page-1','page-2','play-details'] or
                    'prototype-description' in values.get('class','').split() or
                    tag in ['header','footer'] and self.stack and self.stack[-1][0]=='body')
            if tag not in ['area','base','br','col','embed','hr','img','input','link','meta','param','source','track','wbr']:
                self.stack.append((tag,remove,self.index()))
        def handle_endtag(self,tag):
            for i in range(len(self.stack)-1,-1,-1):
                if self.stack[i][0]==tag:
                    for _,remove,start in self.stack[i:]:
                        if remove:self.spans.append((start,self.index()+len(tag)+3))
                    del self.stack[i:];break
    parser=Pages();parser.feed(text)
    if len(parser.spans)!=7:raise ValueError('NON_PLAY_PAGE_ANCHOR')
    if len(parser.controls)!=18:raise ValueError('LEGACY_CONTROL_ANCHOR')
    for begin,end in sorted(parser.spans,reverse=True):text=text[:begin]+text[end:]
    # The existing input/HUD adapter still owns these hidden fields; keep its state nodes.
    text=text.replace('<script id="editor-source"','<div id="native-legacy-controls" hidden inert>'+''.join(parser.controls)+'</div>\n<script id="editor-source"',1)
    text,count=re.subn(r"^\$\('run-checks'\)\.addEventListener\([^\n]+\n",'',text,count=1,flags=re.M)
    if count!=1:raise ValueError('PLANNING_CHECK_BUTTON_ANCHOR')
    text=text.replace("[...$('play-screen').children,document.querySelector('.prototype-description')]","[...$('play-screen').children]",1)
    text=text.replace(" $('play-details').inert=!!sceneModal;\n",'',1)
    begin=text.index(" const grid=$('play-details'),columns=")
    end=text.index(" for(const id of ['fullscreen-toggle'",begin)
    text=text[:begin]+text[end:]

    old="function exportProjectHTML(){prepareProjectExport();\n const source=EditorPersistence.scaffold($('editor-source').textContent);return EditorPersistence.html(source,editorDB.snapshot);"
    new="async function exportProjectHTML(){prepareProjectExport();\n const snapshot=editorDB.snapshot,generation=editorDB.generation,sourceText=await NativeExportSource.load();if(generation!==editorDB.generation)throw Error('저장 중 문서 교체');return EditorPersistence.html(EditorPersistence.scaffold(sourceText),snapshot);"
    if text.count(old)!=1:raise ValueError('SYNC_EXPORT_ANCHOR')
    text=text.replace(old,new,1)
    anchor="const job=ProjectExportWorker.start({kind:portable?'portability':'html'"
    if text.count(anchor)!=1:raise ValueError('ASYNC_EXPORT_ANCHOR')
    text=text.replace(anchor,"   const sourceText=portable?null:await NativeExportSource.load();if(epoch!==editorIO.epoch||generation!==editorDB.generation)return null;\n"+anchor,1)
    text=text.replace("sourceText:portable?null:$('editor-source').textContent","sourceText",1)
    return text
