#!/usr/bin/python3
"""Offline meta-equivalent Chrome reference. NOT an HTTP or official WPT test."""
from pathlib import Path
import html,json,subprocess,sys,tempfile
from samples import SAMPLES,BOX
EXCLUDE={'no active grant','inert ceiling'}
READBACK=b""";
globalThis.__reference=[document.title==='Verified',document.getElementById('marker').textContent==='Finished',document.getElementById('view').innerHTML];
"""
def main():
    if len(sys.argv)!=1:raise SystemExit('No arguments')
    with tempfile.TemporaryDirectory(dir=BOX,ignore_cleanup_errors=True) as folder:
        out=Path(folder).resolve()
        selected=[case for case in SAMPLES if not case.status and case.name not in EXCLUDE]
        manifest={}
        for i,row in enumerate(selected):
            key='up-local-%02d'%i
            meta=''.join('<meta http-equiv="Content-Security-Policy" content="'+
                        html.escape(value,quote=True)+'">' for value in row.policies)
            head='<!doctype html><html><head>'+meta+'<title>Initial</title></head><body>'
            body='<div id="view">Before</div><div id="marker">Waiting</div><script nonce="'+row.nonce+'">'
            name=key+'.html'
            (out/name).write_bytes((head+body).encode()+b'globalThis.__reference=null;\n'+row.source+READBACK+b'</script></body></html>')
            manifest[key]=name
        (out/'pages.json').write_text(json.dumps(manifest))
        subprocess.run(['node','tools/wpt-dom/chrome.mjs',out.as_uri(),str(out/'pages.json'),str(out)],
                       timeout=45,check=True)
        rows=[]
        for i,row in enumerate(selected):
            got=json.loads((out/('up-local-%02d.json'%i)).read_text())
            want=[True,True,'<span>After</span>' if row.after else 'Before']
            rows.append({'fixture':row.name,'verified':got==want})
            if got!=want:print('Different:',row.name)
        result={'scope':'Private Chrome file controls with equivalent CSP meta. No HTTP provenance or WPT claim.',
                'version':(out/'version.txt').read_text().strip(),'total':len(rows),
                'verified':sum(x['verified'] for x in rows),'cases':rows}
        (BOX/'reference.json').write_text(json.dumps(result,indent=2)+'\n')
        print('Chrome equivalent controls:',result['verified'],'/',result['total'])
if __name__=='__main__':main()
