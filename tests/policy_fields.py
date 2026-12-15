#!/usr/bin/python3
"""Check actual parsed CSP field boundaries in a private HTTPS session.
No script execution; all values and expected field digests are synthetic."""
from contextlib import ExitStack
from dataclasses import dataclass
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from pathlib import Path
from threading import Thread
import hashlib,json,subprocess,sys,tempfile
from trial_network import test_context

sys.path.insert(0,str(Path(__file__).resolve().parent/'isolated'/'typed'))
from lesson import CASES as LESSON,CODE,PERMIT,REQUIRE

ROOT=Path('build/policy-fields').resolve()
DOC=b"""<!doctype html><html><head><title>Initial</title></head><body>
<script nonce="Qmx1ZQ==">document.title='not run';</script></body></html>"""
KEY='Content-Security-Policy'
REPORT=KEY+'-Report-Only'
FALLBACK="default-src 'none'; script-src 'none'; base-uri 'none'; form-action 'none'"
BOTH="script-src 'none'; img-src 'none'"
@dataclass(frozen=True)
class Case:
    name:str
    values:tuple
    allowed:tuple=(1,1)
    dropped:bool=False
    report:bool=False
    redirect:bool=False
def padded(n):
    # Multiple fields to avoid a transport line-size limit masking the
    # browser's aggregate budget. Include the ', ' between distinct fields.
    pieces=[CODE,REQUIRE]
    for _ in range(4):pieces.append('trusted-types '+'a'*3400)
    head=', '.join(pieces)+', trusted-types '
    return tuple(pieces+['trusted-types '+'b'*(n-len(head))])
FIXTURES=[
    Case('absent',()),
    Case('report only',(),report=True),
    Case('empty present',('',)),
    Case('mixed empty fields',('',CODE,'')),
    *[Case('lesson '+v.name,v.fields,(1,int(i!=4))) for i,v in enumerate(LESSON[:5])],
    Case('same bytes single field',(', '.join((CODE,REQUIRE,PERMIT)),)),
    Case('same bytes two fields',(CODE+', '+REQUIRE,PERMIT)),
    Case('interleaved report only',(CODE,REQUIRE,PERMIT),report=True),
    Case('repeated values',(CODE,CODE,PERMIT,PERMIT)),
    Case('internal tab',("script-src\t'nonce-Qmx1ZQ=='",REQUIRE,PERMIT)),
    Case('name case',(CODE,REQUIRE,'trusted-types Suite suite')),
    Case('later script denial',(CODE,"script-src 'none'",PERMIT),(0,1)),
    Case('earlier script denial',("script-src 'none'",CODE),(0,1)),
    Case('comma second image denial',(CODE+", img-src 'none'",REQUIRE,PERMIT),(1,0)),
    Case('three deny',("img-src 'none'",CODE,"script-src 'nonce-Tm8='"),(0,0)),
    Case('redirect final only',(CODE,REQUIRE,PERMIT),redirect=True),
    Case('exact field limit',(CODE,)+(PERMIT,)*15),
    Case('above field limit',(CODE,)+(PERMIT,)*16,(0,0),True),
    Case('exact list byte limit',padded(16384)),
    Case('above list byte limit',padded(16385),(0,0),True),
    Case('unsupported policy',LESSON[5].fields),
    Case('nonce disagreement',LESSON[6].fields,(0,1)),
    Case('typed directives without source authority',(PERMIT,REQUIRE)),
    Case('duplicates allowed by all',(CODE,REQUIRE,PERMIT+" 'allow-duplicates'")),
    Case('one list disallows duplicates',(CODE,PERMIT+" 'allow-duplicates'; "+REQUIRE,PERMIT)),
    Case('unsupported property of required profile',(CODE,PERMIT,"require-trusted-types-for 'other'")),
]
# Independent expectations: layer count, required, lists, note allowed,
# second note allowed. An unsupported or mismatched profile is not an
# implicit permission. A valid profile can also refuse every policy name.
VERDICTS={
    'lesson three fields':(3,1,1,1,0),
    'lesson layer order':(3,1,1,1,0),
    'lesson independent prohibition':(3,1,2,0,0),
    'lesson name withheld':(3,1,1,0,0),
    'lesson additional nonce accepted':(3,1,1,1,0),
    'same bytes single field':(3,1,1,1,0),
    'same bytes two fields':(3,1,1,1,0),
    'interleaved report only':(3,1,1,1,0),
    'repeated values':(4,0,2,1,0),
    'internal tab':(3,1,1,1,0),
    'name case':(3,1,1,0,0),
    'redirect final only':(3,1,1,1,0),
    'exact field limit':(16,0,15,1,0),
    'duplicates allowed by all':(3,1,1,1,1),
    'one list disallows duplicates':(3,1,2,1,0),
}
def require(condition,why):
    if not condition:raise RuntimeError(str(why))
def sha(b):return hashlib.sha256(b).hexdigest()
def expected(row):
    ordered=() if row.dropped else row.values
    joined=FALLBACK if row.dropped else ', '.join(row.values)
    raw=sha(b''.join(v.encode()+b'\0' for v in ordered))
    return len(ordered),int(row.dropped),*row.allowed,raw,sha(joined.encode()) if row.values else '-'
class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        s=self.server
        if self.path not in s.mapping or any(k in self.headers for k in ('Cookie','Authorization','Proxy-Authorization')):
            s.unexpected=True;self.send_error(400);return
        s.log.append(self.path)
        i=s.mapping[self.path];row=FIXTURES[i]
        if row.redirect and self.path.startswith('/fields/'):
            self.send_response(302)
            self.send_header('Location',f'/final/{i}')
            self.send_header(KEY,BOTH)
            self.send_header('Content-Length','0')
            self.end_headers();return
        self.send_response(200)
        self.send_header('Content-Type','text/html; charset=UTF-8')
        if row.report:self.send_header(REPORT,BOTH)
        for j,value in enumerate(row.values):
            self.send_header(KEY if j%2==0 else KEY.lower(),value)
            if j==0 and row.report:self.send_header(REPORT,"default-src 'none'")
        self.send_header('Content-Length',str(len(DOC)))
        self.end_headers();self.wfile.write(DOC)

def main():
    require(len(sys.argv)==1,'no arguments')
    files=['policy','lilt-markup','lilt','check']
    pins={f:sha((ROOT/f).read_bytes()) for f in files}
    require(len(', '.join(padded(16384)))==16384,'byte budget')
    symbols=subprocess.check_output(['/usr/bin/nm',ROOT/'policy'],timeout=3)
    require(b' tt_compile' in symbols and not any(s in symbols for s in (
        b' JS_Eval',b' tt_begin',b' run_realm',b'v8_')),'parse-only image')
    with ExitStack() as stack:
        work=Path(stack.enter_context(tempfile.TemporaryDirectory(dir="tmp"))).resolve()
        tls=test_context(work)
        s=stack.enter_context(ThreadingHTTPServer(('127.0.0.1',0),Handler))
        s.socket=tls.wrap_socket(s.socket,server_side=True)
        s.log=[];s.unexpected=False
        s.mapping={f'/{path}/{i}':i for i,x in enumerate(FIXTURES)
                   for path in (('fields','final') if x.redirect else ('fields',))}
        t=Thread(target=s.serve_forever,daemon=True);t.start();stack.callback(t.join,2);stack.callback(s.shutdown)
        env=dict(HOME=str(work),XDG_CONFIG_HOME=str(work/'profile'),NO_AT_BRIDGE='1',PATH='/usr/bin:/bin',
                 LANG='C.UTF-8',NO_PROXY='127.0.0.1',no_proxy='127.0.0.1')
        res=subprocess.run([ROOT/'policy',str(s.server_port),str(len(FIXTURES)),work/'root.pem'],
                           cwd=work,env=env,capture_output=True,text=True,timeout=18)
        require(res.returncode==0,('driver',res.returncode,len(s.log),res.stderr[-240:]))
        require(not s.unexpected and s.log==list(s.mapping),'HTTPS route or credentials')
        lines=res.stdout.splitlines()
        require(len(lines)==len(FIXTURES),'response count')
        rows=[]
        for i,(item,line) in enumerate(zip(FIXTURES,lines)):
            parts=line.split()
            require(len(parts)==12 and int(parts[0])==i,'shape')
            got=tuple(map(int,parts[1:5]))+tuple(parts[5:7])
            require(got==expected(item),(item.name,got[:4],expected(item)[:4],got[4:]==expected(item)[4:]))
            typed=tuple(map(int,parts[7:]))
            require(typed==VERDICTS.get(item.name,(0,)*5),(item.name,typed))
            rows.append(dict(name=item.name,typed_layers=typed[0],required=bool(typed[1]),
                             lists=typed[2],note=bool(typed[3]),repeat=bool(typed[4]),count=got[0],dropped=bool(got[1]),inline_policy=bool(got[2]),
                             image_policy=bool(got[3]),ordered_sha256=got[4],joined_sha256=got[5]))
        require(len({rows[i]['joined_sha256'] for i in [4,9,10]})==1 and
                len({rows[i]['ordered_sha256'] for i in [4,9,10]})==3,'boundary independence')
        require(all(pins[f]==sha((ROOT/f).read_bytes()) for f in files),'image changed')
        recognized=sum(bool(row["typed_layers"]) for row in rows)
        require(recognized==len(VERDICTS)==15 and len(rows)==30,"coverage")
        detail={'scope':'C response parser, normal document_load with private loopback HTTPS, no script or media dispatch. '
                        'Digest comparison is against the expected header values after HTTP parsing, not wire whitespace.',
                'pins':pins,'documents':len(rows),'parse_only_profiles':recognized,'requests':len(s.log),'scripts_started':0,'rows':rows}
        (ROOT/'report.json').write_text(json.dumps(detail,indent=2)+'\n')
        print('PASS',recognized,'parse-only profiles,',len(rows),'documents',len(s.log),'private TLS requests; separate field maps, identical joined policy')
if __name__=='__main__':main()
