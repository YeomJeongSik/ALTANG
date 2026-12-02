"""Keep Native HUD dimensions and work independent of the Web fallback framebuffer."""
def patch(text):
    def edit_script(text, name, transform):
        start=text.index('<script id="'+name+'">')+len('<script id="'+name+'">')
        end=text.index('</script>',start)
        return text[:start]+transform(text[start:end])+text[end:]

    def replace(source, old, new):
        if source.count(old)!=1: raise ValueError('NATIVE_RENDER_ANCHOR: '+old[:70])
        return source.replace(old,new,1)

    def renderer(source):
        source=replace(source,'supported=gl.getInternalformatParameter(gl.RENDERBUFFER,gl.RGBA8,gl.SAMPLES)||[]',
            'supported=limit>1?(this.nativeSampleCounts??=gl.getInternalformatParameter(gl.RENDERBUFFER,gl.RGBA8,gl.SAMPLES)||[]):[]')
        source=replace(source,'markLost(){this.contextGeneration=',
            'markLost(){this.nativeSampleCounts=null;this.contextGeneration=')
        source=replace(source,'targetBytes(t){return t?', 'targetBytes(t){return t&&!t.nativeOnly?')
        source=replace(source,'if(this.target){this.canvas.width=this.target.w;this.canvas.height=this.target.h;}',
            'if(this.target){if(this.canvas.width!==this.target.w)this.canvas.width=this.target.w;if(this.canvas.height!==this.target.h)this.canvas.height=this.target.h;}')
        source=replace(source,'  projectedDiameter(u){',
            "  displaySize(){return this.nativeVisualState&&!this.previewActive&&!globalThis.SceneWorkspace?.enabled?{w:this.canvas.width,h:this.canvas.height}:this.target||{w:this.canvas.width,h:this.canvas.height};}\n  projectedDiameter(u){")
        source=replace(source,'if(!this.vp||!this.target)return Infinity;',
            'const size=this.displaySize();if(!this.vp||!size)return Infinity;')
        start=source.index('  projectedDiameter(u){');end=source.index('  uiLevel(',start)
        section=source[start:end].replace('this.target.w','size.w').replace('this.target.h','size.h').replace('(this.target?.h||1080)','(this.displaySize()?.h||1080)')
        source=source[:start]+section+source[end:]
        source=replace(source,'buildGeometry(game,visual){','buildGeometry(game,visual,hudOnly=false){')
        source=replace(source,'status=game?.s?this.statusGeometry(game):[]','status=!hudOnly&&game?.s?this.statusGeometry(game):[]')
        source=replace(source,"if(actor&&!visual.cinematic&&['prepare','aim','ai'].includes(s.phase))", "if(!hudOnly&&actor&&!visual.cinematic&&['prepare','aim','ai'].includes(s.phase))")
        source=replace(source,'if(s.shot&&!visual.cinematic&&Math.max(', 'if(!hudOnly&&s.shot&&!visual.cinematic&&Math.max(')
        source=replace(source,'for(const field of game.magneticFields()){','for(const field of hudOnly?[]:game.magneticFields()){')
        source=replace(source,'if(!this.shadow&&this.settings?.shadowSize!==0)this.disk(ground,',
            'if(!hudOnly&&!this.shadow&&this.settings?.shadowSize!==0)this.disk(ground,')
        source=replace(source,'const effectOrder=[...s.effects].sort((a,b)=>b.at-a.at);',
            "const effectOrder=(hudOnly?s.effects.filter(e=>e.kind==='number'||e.kind==='hand'):[...s.effects]).sort((a,b)=>b.at-a.at);")
        source=replace(source,'if(radius)this.ring(ground,','if(radius&&!hudOnly)this.ring(ground,')
        source=replace(source,'particles:this.sortedParticles(particles,falling)',
            'particles:hudOnly?particles:this.sortedParticles(particles,falling)')
        return source

    def engine(source):
        source=replace(source,"const p=editorPreview;if(!p.host||!p.active||document.hidden||activeTab!==3||renderer3D?.lost)return false;",
            "const p=editorPreview;if(!p.host||!p.active||document.hidden||activeTab!==3||renderer3D?.lost)return false;const started=performance.now(),frameGap=p.visitedAt==null?null:started-p.visitedAt;p.visitedAt=started;")
        source=replace(source,'const begin=performance.now();if(!renderer3D.drawPreview(',
            'const begin=performance.now();renderer3D.nativePreviewTimings=null;if(!renderer3D.drawPreview(')
        source=replace(source,"if(desc.material){const key=renderer3D.materialProgram(desc.material)+'|'",
            "if(desc.material&&!NativePreview.prepare(desc.material)){const key=renderer3D.materialProgram(desc.material)+'|'")
        source=replace(source,'p.cpuMs=performance.now()-begin;p.draws++;',
            'const finished=performance.now();p.timings={prepareMs:begin-started,drawMs:finished-begin,totalMs:finished-started,frameGapMs:frameGap,...renderer3D.nativePreviewTimings};p.cpuMs=p.timings.totalMs;p.draws++;')
        source=replace(source,"(memory.previewTarget/1048576).toFixed(2)+' MiB · CPU '",
            "((memory.previewTarget+(memory.nativePreviewTexture||0))/1048576).toFixed(2)+' MiB (Web target) · CPU 전체 '")
        source=replace(source,"const stats=renderer3D.frameStats,memory=renderer3D.memory();previewStatus(",
            "const stats=renderer3D.frameStats,memory=renderer3D.memory();p.host.title='준비 '+p.timings.prepareMs.toFixed(2)+' ms / Draw '+p.timings.drawMs.toFixed(2)+' ms / RPC '+(p.timings.rpcMs??0).toFixed(2)+' ms / 복사 '+(p.timings.copyMs??0).toFixed(2)+' ms / 업로드 제출 '+(p.timings.uploadMs??0).toFixed(2)+' ms / 화면 복사 제출 '+(p.timings.presentMs??0).toFixed(2)+' ms / 처리 간격 '+(frameGap==null?'—':frameGap.toFixed(2)+' ms')+'. CPU 전체는 준비·Draw 호출을 포함하며 GPU 완료·모니터 표시 시간은 아닙니다.';previewStatus(")
        source=replace(source,'renderer3D.hasTarget?renderer3D:null,mesh=',
            '((renderer3D.nativeVisualState&&!renderer3D.previewActive&&!inScene)||renderer3D.hasTarget)?renderer3D:null,mesh=')
        source=replace(source,'const limits=v?.lodThresholds(),meta=',
            'const size=v?.displaySize(),limits=v?.lodThresholds(),meta=')
        source=replace(source,"v.target.w+'×'+v.target.h","size.w+'×'+size.h")
        return source

    return edit_script(edit_script(text,'render3d-script',renderer),'engine-script',engine)
