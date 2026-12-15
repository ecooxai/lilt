#!/usr/bin/python3
"""Independent local, script-order comparison. The ordinary browser uses an
empty headless profile and only generated file resources. These compare
semantics, not identical URLs, cache, CSP or a public network race.
"""
from pathlib import Path
import hashlib,json,subprocess,sys,tempfile
from boot_cases import WRITE, READER, require

def main():
    require(len(sys.argv)==1,'no external cases')
    check=json.loads(Path('tmp/order-controls.json').read_text())
    static=check['observations']
    n='LiltLabKit90'
    csp="default-src 'none'; script-src 'nonce-"+n+"'; base-uri 'none'"
    def tag(code,nonce=n):return f'<script nonce="{nonce}">'+code+'</script>'
    def external(name,attrs=''):return f'<script nonce="{n}" src="{name}"{attrs}></script>'
    r=external('consumer.js')
    w=external('provider.js')
    rw=external('provider.js',' defer')
    rd=external('consumer.js',' defer')
    library=tag(WRITE)
    trace=tag('''window.addEventListener("load",()=>{
      document.title=(document.getElementById("stage").textContent==="Book"?"ready":"missing")+
        ":"+(Object.prototype.hasOwnProperty.call(window,"LiltLibrary")?"present":"absent");
    });''')
    six=tag('window.step=1;')*6
    success='ready:present'; absent='missing:absent'; late='missing:present'
    pairs=[
        ('absent',r,absent),
        ('earlier sync',w+r,success),
        ('earlier inline',library+r,success),
        ('later inline',r+library,late),
        ('later external',r+w,late),
        ('later declaration',r+tag('function LiltLibrary(){}'),late),
        ('later global var',r+tag('var LiltLibrary=function(){};'),late),
        ('earlier lexical only',tag('const LiltLibrary=Array;')+r,absent),
        ('later lexical only',r+tag('let LiltLibrary=Array;'),absent),
        ('prior and deleted',w+tag('delete window.LiltLibrary;')+r,absent),
        ('prior and replaced',library+tag('delete window.LiltLibrary;')+r+w,late),
        ('defer before reader',rw+r,late),
        ('both defer in source order',rw+rd,success),
        ('defer after deferred reader',rd+rw,late),
        ('seventh and deferred',rw+six+r,late),
        ('seventh no provider',six+r,absent),
        ('promise before reader',tag('Promise.resolve().then(()=>{'+WRITE+'});')+r,success),
        ('promise after fault',external('later.js')+tag('void 0;'),late),
        ('event after fault',tag('document.addEventListener("DOMContentLoaded",()=>{'+WRITE+'});')+r,late),
        ('inline withheld',tag(WRITE,'Wrong')+r,absent),
        ('missing nonce','<script src="provider.js"></script>'+r,absent)
    ]
    grammar=[('query','provider.js?rev=4'),('fragment','provider.js#revision'),
             ('relative','./provider.js'),('extension','provider.mjs'),
             ('path segments','folder/../provider.js'),('extensionless','provider')]
    pairs.extend((label+' withheld',external(url)+r,success) for label,url in grammar)
    with tempfile.TemporaryDirectory(dir='tmp') as temp:
        tmp=Path(temp).resolve()
        (tmp/'folder').mkdir()
        for name in ('provider.js','provider.mjs','provider'):(tmp/name).write_text(WRITE)
        (tmp/'consumer.js').write_text(READER)
        (tmp/'later.js').write_text('Promise.resolve().then(()=>{'+WRITE+'});'+READER)
        rows={}
        for i,(label,markup,expected) in enumerate(pairs):
            key=f'c{i:02d}';rows[key]=key+'.html'
            (tmp/rows[key]).write_text('<!doctype html><head><meta charset="utf-8">'+
                '<meta http-equiv="Content-Security-Policy" content="'+csp+'">'+
                '<title>pending</title></head><body><div id="stage">Checking</div>'+trace+markup+'</body>')
        (tmp/'cases.json').write_text(json.dumps(rows))
        subprocess.run(['node','tools/wpt-dom/chrome.mjs',tmp.as_uri(),tmp/'cases.json',tmp],
                       check=True,timeout=25,capture_output=True)
        results=[]
        for i,(label,markup,expected) in enumerate(pairs):
            actual=json.loads((tmp/f'c{i:02d}.json').read_text())
            require(actual==expected,(label,actual,expected))
            item=static[label]
            excluded=item['profile']=='diagnostic profile grammar'
            if excluded:require(item['errors']==1 and item['denied']==1 and item['consumer'] and not item['first_after'],label)
            else:
                require((item['errors']==0)==(expected==success) and
                        bool(item['first_after'])==(expected==late),label)
            results.append(dict(case=label,chrome=actual,strict_profile_refusal=item['refusal'],
                semantic_outcome='profile excludes provider' if excluded else 'aligned ready/missing and late presence'))
        data=dict(note='Local authored script ordering and URL shape only, not WPT or actual site evidence. Browser-local files receive a nonce policy; the disconnected profile uses its fixed synthetic HTTPS origin, real policy checks and a strict script grant grammar. A suffix alone is not a standard requirement for classic-script execution.',
            browser=(tmp/'version.txt').read_text(),paired=len(results),grammar=len(grammar),
            controls_sha256=hashlib.sha256(Path('tmp/order-controls.json').read_bytes()).hexdigest(),results=results)
        Path('tmp/order-browser.json').write_text(json.dumps(data,indent=2)+'\n')
        print('PASS',data['browser'],len(pairs)-len(grammar),'matched outcomes;',len(grammar),'profile differences')

if __name__=='__main__':main()
