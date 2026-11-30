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
        source=replace(source,'  projectedDiameter(u){',
            "  displaySize(){return this.nativeVisualState&&!this.previewActive&&!globalThis.SceneWorkspace?.enabled?{w:this.canvas.width,h:this.canvas.height}:this.target||{w:this.canvas.width,h:this.canvas.height};}\n  projectedDiameter(u){")
        source=replace(source,'if(!this.vp||!this.target)return Infinity;',
            'const size=this.displaySize();if(!this.vp||!size)return Infinity;')
        start=source.index('  projectedDiameter(u){');end=source.index('  uiLevel(',start)
        section=source[start:end].replace('this.target.w','size.w').replace('this.target.h','size.h').replace('(this.target?.h||1080)','(this.displaySize()?.h||1080)')
        source=source[:start]+section+source[end:]
        source=replace(source,'buildGeometry(game,visual){','buildGeometry(game,visual,hudOnly=false){')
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
        source=replace(source,'renderer3D.hasTarget?renderer3D:null,mesh=',
            '((renderer3D.nativeVisualState&&!renderer3D.previewActive&&!inScene)||renderer3D.hasTarget)?renderer3D:null,mesh=')
        source=replace(source,'const limits=v?.lodThresholds(),meta=',
            'const size=v?.displaySize(),limits=v?.lodThresholds(),meta=')
        source=replace(source,"v.target.w+'×'+v.target.h","size.w+'×'+size.h")
        return source

    return edit_script(edit_script(text,'render3d-script',renderer),'engine-script',engine)
