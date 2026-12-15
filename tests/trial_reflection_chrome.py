#!/usr/bin/python3
"""Independent native browser controls for global state after a classic throw.

All script bodies and pages are synthetic files in one disposable directory.
No network or untrusted inputs; no changes to Chrome flags or security.
"""
import hashlib,json,os,subprocess,sys,tempfile
from pathlib import Path
from trial_reflection import THROW,STATE,require

def main():
    require(len(sys.argv)==1,'no parameters')
    with tempfile.TemporaryDirectory(dir='tmp') as temp:
        out=Path(temp).resolve()
        marker=STATE+b'''
            document.title=window.carryOK ?
                (window.installs===1?'retained':'absent'):'bad';
        '''
        data={'producer.js':THROW,'consumer.js':marker}
        pages={}
        for name in ('retained','omitted','withheld'):
            grants="'nonce-Y29uc3VtZXI='"
            if name=='retained':grants+=" 'nonce-cHJvdmlkZXI='"
            provider='' if name=='omitted' else (
                '<script id="chosen" src="producer.js" nonce="cHJvdmlkZXI="></script>')
            body=('<!doctype html><meta http-equiv="Content-Security-Policy" '+
                'content="default-src \'none\'; script-src '+grants+'">'+
                '<title>before</title><div id="tray">'+provider+
                '<script nonce="Y29uc3VtZXI=" src="consumer.js"></script></div>')
            data[name+'.html']=body.encode()
            pages[name]=name+'.html'
        for name,raw in data.items():(out/name).write_bytes(raw)
        manifest=out/'manifest.json';manifest.write_text(json.dumps(pages))
        env={'PATH':os.environ['PATH'],'HOME':str(out),'XDG_CONFIG_HOME':str(out/'config'),
             'XDG_CACHE_HOME':str(out/'cache'),'LANG':'C.UTF-8'}
        subprocess.run(['node','tools/wpt-dom/chrome.mjs',out.as_uri(),manifest,out],
            check=True,env=env,timeout=22)
        results={k:json.loads((out/(k+'.json')).read_text()) for k in pages}
        require(results==dict(retained='retained',omitted='absent',withheld='absent'),results)
        version=(out/'version.txt').read_text().strip()
        report=dict(version=version,cases=results,source_hash={
            name:hashlib.sha256(raw).hexdigest() for name,raw in data.items()})
        Path('tmp/reflection-chrome.json').write_text(json.dumps(report,indent=2)+'\n')
        print('PASS',version,'3/3: ordered globals retained after throw; omitted and policy-withheld absent')
if __name__=='__main__':main()
