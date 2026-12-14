"""Ordinary local document/realm timing observations; not WPT or HTTP measurements."""
from pathlib import Path
import subprocess,tempfile,time

CASES={
"live origin": """if(!(performance instanceof Performance && performance instanceof EventTarget &&
    performance.timing instanceof PerformanceTiming && performance.timing.navigationStart===performance.timeOrigin &&
    Number.isFinite(performance.now()) && performance.now()>=0 &&
    Math.abs(Date.now()-performance.timeOrigin-performance.now())<3000))throw 1;""",
"brand": """if(Object.prototype.toString.call(performance)!=='[object Performance]'||
    Object.prototype.toString.call(performance.timing)!=='[object PerformanceTiming]')throw 1;""",
"immutable": """let t=performance.timing,v=t.navigationStart;t.navigationStart=2;performance.timeOrigin=5;
    if(t.navigationStart!==v||performance.timeOrigin!==v)throw 2;""",
"no fabricated DNS": """let t=performance.timing;
    if(t.requestStart!==0||t.responseEnd!==0||t.domainLookupStart!==0||t.secureConnectionStart!==0)throw 3;""",
"navigation entry": """let n=performance.getEntriesByType("navigation")[0];
    if(!(n instanceof PerformanceEntry&&n instanceof PerformanceNavigationTiming&&n.name===document.URL&&
    n.entryType==='navigation'&&n.initiatorType==='navigation'&&n.startTime===0&&n.duration===0&&
    n===performance.getEntriesByName(location.href)[0]))throw 4;""",
"snapshots": """const first=performance.getEntries(),second=performance.getEntriesByName(document.URL,'navigation');
    first.length=0;
    if(performance.getEntries().length!==1||second.length!==1||performance.getEntriesByType('paint').length||
      performance.getEntriesByName(document.URL,'mark').length||performance.getEntriesByName('not-a-url').length)throw 5;""",
"JSON": """let t=performance.timing,raw=t.toJSON(),n=performance.getEntries()[0].toJSON();
    if(Object.keys(raw).length!==21||raw.navigationStart!==t.navigationStart||n.entryType!=='navigation'||
       JSON.parse(JSON.stringify(performance)).timeOrigin!==performance.timeOrigin)throw 6;""",
"constructor boundary": """for(const cls of [Performance,PerformanceTiming,PerformanceNavigationTiming,PerformanceEntry]){
    let thrown=false;try{new cls}catch(e){thrown=e instanceof TypeError}if(!thrown)throw 7}""",
"argument boundary": """for(let fn of [()=>performance.getEntriesByType(),()=>performance.getEntriesByName(),
    ()=>PerformanceTiming.prototype.toJSON.call({}),()=>performance.getEntries.call({})]){
    let thrown=false;try{fn()}catch(e){thrown=e instanceof TypeError}if(!thrown)throw 8}""",
}
sequence="""const p=performance,t=p.timing,n=p.getEntriesByType('navigation')[0],a=p.timeOrigin;
let step=0;
if(t.domLoading<a||t.domInteractive!==0||t.domComplete!==0)throw Error('loading');
document.addEventListener('readystatechange',()=>{
  if(document.readyState==='interactive'&&step===0&&t.domInteractive>=t.domLoading&&t.domContentLoadedEventStart===0)step++;
  if(document.readyState==='complete'&&step===2&&t.domComplete>=t.domContentLoadedEventEnd&&
      t.domContentLoadedEventEnd>=t.domContentLoadedEventStart&&t.loadEventStart===0)step++;
});
document.addEventListener('DOMContentLoaded',()=>{
  if(step===1&&t.domContentLoadedEventStart>=t.domInteractive&&t.domContentLoadedEventEnd===0&&
      t.domInteractive-a===n.domInteractive&&n.domContentLoadedEventStart===t.domContentLoadedEventStart-a)step++;
});
addEventListener('load',()=>{
    if(step===3&&t.loadEventStart>=t.domComplete&&t.loadEventEnd===0&&n.loadEventStart===t.loadEventStart-a&&
       n.domComplete===t.domComplete-a)document.title='OK';
});"""
with tempfile.TemporaryDirectory() as folder:
    doc=Path(folder)/'trial.html';start=time.monotonic()
    for name,source in list(CASES.items())+[('ordered callbacks',sequence)]:
        if name in CASES:source+=';document.title="OK";'
        doc.write_text('<!doctype html><title>before</title><body><script>'+source+'</script></body>')
        p=subprocess.run(['./build/lilt','--enable-local-scripts','--dump',str(doc)],text=True,capture_output=True,timeout=4)
        if p.returncode or 'title="OK"' not in p.stdout or 'scripts=1 errors=0 ' not in p.stdout:
            raise RuntimeError((name,p.returncode,p.stdout[:200],p.stderr[:120]))
    print('PASS',len(CASES)+1,'local document timing checks, %.3fs'%(time.monotonic()-start))
