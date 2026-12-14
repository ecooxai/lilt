"""No remote transport: verify XMLHttpRequest lifecycle and explicit local denial."""
from pathlib import Path
import subprocess,tempfile,time
PRE="""
let X=XMLHttpRequest,x=new X();
function eq(a,b){if(a!==b)throw 'mismatch'}
function throws(f,n='TypeError'){try{f()}catch(err){eq(err.name,n);return}throw 'missing exception'}
function ok(){document.title='OK'}
"""
CASES={
'interface':"""eq(x instanceof XMLHttpRequestEventTarget,true);eq(x instanceof EventTarget,true);
 eq(x.upload instanceof XMLHttpRequestUpload,true);eq(x.upload instanceof XMLHttpRequestEventTarget,true);
 eq(x.onload,null);eq(Object.prototype.toString.call(x),'[object XMLHttpRequest]');
 throws(()=>new XMLHttpRequestUpload());throws(()=>new XMLHttpRequestEventTarget());ok();""",
'defaults':"""eq(x.readyState,0);eq(x.response,'');eq(x.responseText,'');eq(x.responseXML,null);eq(x.timeout,0);
 eq(x.status,0);eq(x.statusText,'');eq(x.responseURL,'');eq(x.responseType,'');eq(x.withCredentials,false);
 eq(x.getResponseHeader('content-type'),null);eq(x.getAllResponseHeaders(),'');ok();""",
'constants':"""['UNSENT','OPENED','HEADERS_RECEIVED','LOADING','DONE'].forEach((k,i)=>{
 eq(X[k],i);eq(x[k],i);X[k]=99;eq(X[k],i)});ok();""",
'open and headers':"""let seen=[];x.onreadystatechange=e=>seen.push(e.target);
 x.open('GET','./test');x.open('GET','./t2');x.setRequestHeader('X-Test','blue');
 eq(seen.length,1);eq(seen[0],x);eq(x.readyState,X.OPENED);ok()""",
'invalid method':"""for(const m of ['','bad method','for\\n'])throws(()=>x.open(m,'/test'),'SyntaxError');
 for(const m of ['TRACK','TrAce','connect'])throws(()=>x.open(m,'/test'),'SecurityError');ok();""",
'descriptor':"""x.responseType='json';eq(x.responseType,'json');eq(x.response,null);
 x.responseType='unsupported';eq(x.responseType,'json');throws(()=>x.responseText,'InvalidStateError');
 x.withCredentials=true;eq(x.withCredentials,true);x.timeout=100;eq(x.timeout,100);ok()""",
'states':"""throws(()=>x.send(),'InvalidStateError');throws(()=>x.setRequestHeader('K','v'),'InvalidStateError');
 throws(()=>X.prototype.open.call({},'GET','./'));throws(()=>x.open('GET','./t',false),'InvalidAccessError');
 x.open('GET','./test');throws(()=>x.setRequestHeader('Bad Header','v'),'SyntaxError');ok()""",
'async denial':"""let events='';x.onreadystatechange=()=>events+=x.readyState;
 x.onloadstart=()=>events+='L';x.onerror=()=>events+='E';
 x.onloadend=()=>{eq(events,'1L4E');eq(x.status,0);eq(x.responseURL,'');ok()};
 x.open('GET','https://example.invalid/never');x.send();eq(events,'1L');
 throws(()=>x.send(),'InvalidStateError');throws(()=>{x.withCredentials=true},'InvalidStateError');""",
'abort':"""let events='';x.open('GET','./test');x.onabort=()=>events+='A';x.onloadend=()=>events+='!';
 x.onerror=()=>document.title='error';x.send();x.abort();eq(events,'A!');eq(x.readyState,0);ok()""",
'cancel before enqueue':"""let n=0;x.open('GET','./test');x.onloadstart=()=>x.abort();x.onabort=()=>n++;
 x.send();eq(x.readyState,0);eq(n,1);ok()""",
'stale callback':"""let n=0;x.open('GET','./test');x.onerror=()=>n++;x.send();
 x.open('GET','./replacement');queueMicrotask(()=>{eq(n,0);eq(x.readyState,1);ok()})""",
'credential refusal':"""x.open('POST','https://example.invalid/private');x.withCredentials=true;x.responseType='arraybuffer';
 x.onloadend=()=>{eq(x.status,0);eq(x.response,null);ok()};x.send('not transmitted')""",
}
with tempfile.TemporaryDirectory() as folder:
    doc=Path(folder)/'trial.html';start=time.monotonic();failures=[]
    for name,source in CASES.items():
        doc.write_text('<!doctype html><html><title>before</title><body><script>'+PRE+source+'</script></body></html>')
        p=subprocess.run(['./build/lilt','--enable-local-scripts','--dump',str(doc)],text=True,capture_output=True,timeout=4)
        if p.returncode or 'title="OK"' not in p.stdout or 'scripts=1 errors=0 ' not in p.stdout:
            failures.append((name,p.returncode,p.stdout[:175],p.stderr[:100]))
    if failures:
        print('FAILED',len(failures),[r[0] for r in failures])
        raise RuntimeError(failures[0])
    print('PASS',len(CASES),'local XHR API checks, %.3fs'%(time.monotonic()-start))
