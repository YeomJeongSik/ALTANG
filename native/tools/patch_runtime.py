"""Preserve the pinned UI while updating its recovery and derived Rig services."""
from pathlib import Path

def patch(text):
    resources=Path(__file__).resolve().parents[1]/'resources/ui'
    # Replace only the executable module; keep the exported original document intact.
    start=text.index('/* @export-module src/rig-runtime.js */',text.index('<script id="editor-contract-script">')) if '<script id="editor-contract-script">' in text else text.index('\n/* @export-module src/rig-runtime.js */')+1
    end=text.index('/* @export-module src/scene-section-dock.js */',start)
    text=text[:start]+'/* @export-module src/rig-runtime.js */\n'+(resources/'native-rig-runtime.js').read_text(encoding='utf-8')+text[end:]
    anchor='return {enter,exit,open,create,flush,stash,reset,selectFinder,'
    start=text.index('\nglobalThis.GameCodeEditor=');end=text.index('\n})();',start)
    module=text[start:end]
    if module.count(anchor)!=1:raise ValueError('CODE_RECOVERY_ANCHOR')
    module=module.replace(anchor,(resources/'native-code-recovery.txt').read_text(encoding='utf-8')+'\nreturn {captureRecovery,validateRecovery,restoreRecovery,enter,exit,open,create,flush,stash,reset,selectFinder,',1)
    text=text[:start]+module+text[end:]
    start=text.index('<script id="engine-script">');end=text.index('</script>',start);engine=text[start:end]
    # The Core does not expose attributable damage totals. Never present template zeros as measured totals.
    engine=engine.replace("s?s.stats[statsSide].toFixed(1):'0.0'","s?.nativeStatsUnavailable?'—':s?s.stats[statsSide].toFixed(1):'0.0'",1)
    engine=engine.replace("s?s.stats['stage'+statsSide].toFixed(1):'0.0'","s?.nativeStatsUnavailable?'—':s?s.stats['stage'+statsSide].toFixed(1):'0.0'",1)
    engine=engine.replace("const logHTML=s.log.map(","const logHTML=(s.nativeStatsUnavailable&&!s.log.length?['누적 피해는 집계되지 않습니다.']:s.log).map(",1)
    begin=engine.index('function renderGame(){');finish=engine.index('\n}',begin)
    hud=engine[begin:finish]
    for value in ['s.stats.P.toFixed(1)','s.stats.E.toFixed(1)','s.stats.outP','s.stats.outE']:
        hud=hud.replace(value,"(s.nativeStatsUnavailable?'—':"+value+")")
    engine=engine[:begin]+hud+engine[finish:]
    return text[:start]+engine+text[end:]
