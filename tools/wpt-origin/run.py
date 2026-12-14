#!/usr/bin/python3
"""Test selected original WPT URL vectors. Never load a corpus URL."""
from collections import Counter
from pathlib import Path
import hashlib, html, json, os, re, subprocess, tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
WORK = HERE / '.work'
REV = '9c8fd7bacaf0f7f00945ca2907a271370c275eb8'
SHA = '3a3b289969b327a7801c62cc05001a441bb4b8acd64ef33c4b8b761f04640af3'
# Zero-based indexes in urltestdata.json INCLUDING comment strings.
# Freeze prior to running either parser. No alternate URL spelling supplied.
GROUPS = {
    'authority-and-query': [66,67,159,179,182,271,278,286,591,627,629,632,634],
    'default-and-custom-port': [14,189,190,193,194],
    'literal-path': [*range(142,153),156,157,158],
    'percent-and-unicode-path': [160,165,174,184],
    'idn': [339,340],
    'ipv4': [590,623],
    'ipv6': [74,78,788,800,801,802,803,804,805,807],
    'relative-path': [24,38,107,*range(261,271)],
    'relative-query-fragment': [33,34,37,596,597],
    'relative-network-path': [64,272],
}
def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def corpus():
    p=WORK/'urltestdata.json'
    if not p.exists():
        src='https://raw.githubusercontent.com/web-platform-tests/wpt/'+REV+'/url/resources/urltestdata.json'
        data=subprocess.check_output(['curl','-fsS','--max-time','20',src])
        if hashlib.sha256(data).hexdigest()!=SHA:raise ValueError('unexpected response')
        p.write_bytes(data)
    if sha(p)!=SHA:raise ValueError('unexpected URL data version')
    all_rows=json.loads(p.read_text())
    rows=[]
    for group,ids in GROUPS.items():
        for i in ids:
            x=all_rows[i]
            assert x['protocol'] in ('http:','https:') and x['origin']!='null'
            assert not x['username'] and not x['password'] and not x.get('failure')
            assert all(not re.search(r'[\x00-\x1f<>\\@]',s or '') for s in (x['base'],x['input']))
            absolute=bool(re.match('https?://',x['input'],re.I))
            assert absolute != group.startswith('relative-')
            rows.append(dict(i=i,group=group,absolute=absolute,**{k:x[k] for k in ('base','input','origin','href')}))
    assert len(rows)==len(set(r['i'] for r in rows))
    return rows

def main():
    WORK.mkdir(exist_ok=True)
    out=Path(tempfile.mkdtemp(dir=WORK))
    print('Results directory:',out,flush=True)
    rows=corpus()
    data=out/'inputs.tsv'
    data.write_text(''.join(f"{r['i']}\t{r['base'] or ''}\t{r['input']}\n" for r in rows))
    # Local comparator. The script receives only input and base, no expectations.
    page=out/'probe.html'
    pairs=[[x['input'],x['base']] for x in rows]
    page.write_text("""<!doctype html><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none';script-src 'unsafe-inline'">
<pre id="output"></pre><script>
const vectors="""+json.dumps(pairs,ensure_ascii=True)+""";
document.querySelector('#output').textContent=JSON.stringify(vectors.map(([input,base])=>{
  try { const parsed = new URL(input,base===null?undefined:base); return [parsed.origin,parsed.href]; }
  catch { return [null,null]; }
}));
</script>""")
    sources={p:sha(ROOT/p) for p in ['src/origin.c','src/net.c','src/url_core.h','src/origin.h','src/lilt.h','tools/wpt-origin/probe.c']}
    stats={}
    def monitor(stage,*args):
        name='origin-'+out.name+'-'+stage
        subprocess.run(['/usr/bin/python3','tests/monitor.py',name,*args],cwd=ROOT,check=True)
        info=json.loads((ROOT/'tmp'/(name+'.json')).read_text())
        if info['flags'] or not info['samples'] or info['exit_code']!=0:raise RuntimeError(info['flags'])
        stats[stage]={k:info[k] for k in ('wall_seconds','child_cpu_s','max_individual_RSS_native','peak_sampled_PSS_MiB','child_block_writes_MiB','artifacts_delta_MiB','flags')}
        stats[stage].update(disk_MiB=[info[k]['disk_free_MiB'] for k in ('baseline','final')],samples=len(info['samples']))
        return (ROOT/'tmp'/(name+'.out')).read_text()
    def pkg(which):
        return subprocess.check_output(['pkg-config',which,'gtk+-3.0','libsoup-3.0'],text=True).split()
    binary=out/'probe'
    monitor('build','cc','-std=c11','-O2','-I.','-ffunction-sections','-fdata-sections',
            *pkg('--cflags'),'tools/wpt-origin/probe.c','src/origin.c','src/net.c',
            '-Wl,--gc-sections',*subprocess.check_output(['pkg-config','--libs','gio-2.0'],text=True).split(),'-o',str(binary))
    raw=monitor('lilt',str(binary),str(data)).splitlines()
    if len(raw)!=len(rows):raise RuntimeError('incomplete Lilt output')
    chrome=os.getenv('CHROME','google-chrome')
    version=monitor('version',chrome,'--version').strip()
    dom=monitor('chrome',chrome,'--headless','--disable-gpu','--no-first-run',
                '--disable-background-networking','--no-default-browser-check','--disable-sync',
                '--disable-extensions','--user-data-dir='+str(out/'profile'),'--dump-dom',page.as_uri())
    dump=re.search(r'<pre id="output">(.*?)</pre>',dom,re.S)
    if not dump:raise RuntimeError('incomplete Chrome output')
    parsed=json.loads(html.unescape(dump[1]))
    for r,line,pair in zip(rows,raw,parsed,strict=True):
        i,origin,normalized,resolved=line.split('\t')
        assert i==str(r['i'])
        r.update(raw_origin=origin if r['absolute'] else None,resolved_origin=normalized,
                 resolved_href=resolved,chrome_origin=pair[0],chrome_href=pair[1])
    counts={}
    for g in ['all','absolute','relative',*GROUPS]:
        subset=[r for r in rows if g=='all' or r['group']==g or (g=='absolute' and r['absolute']) or (g=='relative' and not r['absolute'])]
        counts[g]={'total':len(subset)}
        for field in ('raw_origin','resolved_origin','resolved_href','chrome_origin','chrome_href'):
            key=field.split('_')[-1]
            eligible=[r for r in subset if not(field=='raw_origin' and not r['absolute'])]
            counts[g][field]=[sum(r[field]==r[key] for r in eligible),len(eligible)]
    assert all(sha(ROOT/k)==v for k,v in sources.items())
    results=dict(revision=REV,corpus_sha256=SHA,chrome=version,lilt_sources=sources,
                 binary_sha256=sha(binary),counts=counts,resources=stats,rows=rows)
    (out/'report.json').write_text(json.dumps(results,indent=2,ensure_ascii=False)+'\n')
    print(version,counts['absolute'],counts['relative'])
    print('Raw absolute origin mismatches:',[r['i'] for r in rows if r['absolute'] and r['origin']!=r['raw_origin']])
    print('Resolved origin mismatches:',[r['i'] for r in rows if r['origin']!=r['resolved_origin']])
    print('Resolved href mismatches:',[r['i'] for r in rows if r['href']!=r['resolved_href']])
if __name__=='__main__':main()
