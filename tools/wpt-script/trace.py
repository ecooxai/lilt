#!/usr/bin/python3
"""Project-only direct file lifecycle trace, no WPT counts or harness."""
from pathlib import Path
import tempfile,json,subprocess,sys
HERE=Path(__file__).resolve().parent
ROOT=HERE.parent.parent
OUT=Path(tempfile.mkdtemp(dir=HERE/'.work'))
(OUT/'trace.js').write_text("""{
 const el=document.currentScript;
 mark(el.id+':sync');
 Promise.resolve().then(()=>mark(el.id+':promise'));
}""")
(OUT/'trace.html').write_text("""<!doctype html><meta charset=utf-8><title>pending</title>
<body><script id="parser">
const marks=[];
function mark(phase){marks.push(phase+'='+(document.currentScript?.id??'null'))}
mark('parser:sync');
Promise.resolve().then(()=>mark('parser:promise'));
document.addEventListener('DOMContentLoaded',()=>mark('DOM'));
window.addEventListener('load',()=>{mark('window:load');document.title=marks.join(';')});
</script>
<script id="external" src="./trace.js" onload="mark('external:load')"></script>
<script id="deferred" defer src="./trace.js" onload="mark('deferred:load')"></script>
<script id="owner">
mark('owner:start');
const s=document.createElement('script');s.id="dynamic";
s.text="mark('dynamic:sync');Promise.resolve().then(()=>mark('dynamic:promise'));";
document.body.append(s);mark('owner:end');
const x=document.createElement("script");x.id="generated";x.src="./trace.js";
x.onload=()=>mark('generated:load');
document.body.append(x);
</script>""")
from run import test_sources
adapter=test_sources(OUT)
html=(OUT/'trace.html').read_text()
pages={'plain':'trace.html'}
for name,tag in [('harness','<script src="./testharness.js"></script>'),('adapter','<script>'+adapter+'</script>')]:
    pages[name]=name+'.html'
    (OUT/pages[name]).write_text(html.replace('<body>',tag+'<body>'))
(OUT/'pages.json').write_text(json.dumps(pages))
name='script-'+OUT.name+'-direct'
print(OUT,flush=True)
subprocess.run([sys.executable,'tests/monitor.py',name,'node',str(HERE.parent/'wpt-dom/chrome.mjs'),OUT.as_uri(),str(OUT/'pages.json'),str(OUT)],check=True,cwd=ROOT)
m=json.loads((ROOT/'tmp'/(name+'.json')).read_text())
if m['flags'] or m['exit_code'] or not m['samples']:raise RuntimeError('check '+name)
r={'chrome':(OUT/'version.txt').read_text(),'traces':{k:json.loads((OUT/(k+'.json')).read_text()).split(';') for k in pages},
   'resources':{k:m[k] for k in ('wall_seconds','child_cpu_s','max_individual_RSS_native','peak_sampled_PSS_MiB','child_block_writes_MiB','artifacts_delta_MiB','flags')}}
r['resources'].update(disk_MiB=[m[k]['disk_free_MiB'] for k in ('baseline','final')],samples=len(m['samples']))
if any(len(trace)!=17 for trace in r['traces'].values()):raise ValueError('incomplete trace')
r['same_bindings']=all(sorted(v)==sorted(r['traces']['plain']) for v in r['traces'].values())
print('same_bindings',r['same_bindings'],r['traces']['plain'])
(OUT/'report.json').write_text(json.dumps(r,indent=2)+'\n')
