"""Independent controls. No network call, credential, probe URL or remote material."""
from dataclasses import dataclass
from pathlib import Path
import hashlib,json,sys

BOX=Path('build/isolated/typed')
NONCE="Qmx1ZQ=="
CODE="script-src 'strict-dynamic' 'nonce-"+NONCE+"' https:; base-uri 'self'"
REQUIRE="require-trusted-types-for 'script'"
ALLOW="trusted-types note"
POLICY=(CODE,REQUIRE,ALLOW)
START="""(()=>{
const a=document.getElementById('view'), t=trustedTypes;
function check(b){if(!b)throw Error('check')}
function denied(fn){let seen=false;try{fn()}catch(e){seen=e instanceof TypeError}check(seen)}
const wrap=s=>'<span>'+s+'</span>';
check(a.textContent==='Before' && document.title==='Initial');
"""
END="""
document.title='Verified';document.getElementById('marker').textContent='Finished';
})();"""
@dataclass(frozen=True)
class Trial:
    name:str
    code:str=''
    policies:tuple=POLICY
    status:int=0
    after:int=0
    nonce:str=NONCE
    @property
    def source(self):return (START+self.code+END).encode()
    @property
    def length(self):
        if self.name=='over program':return 4194304
        if self.name=='empty program':return 0
        return len(self.source)

T=Trial
typed="""const p=t.createPolicy('note',{createHTML:wrap});
const h=p.createHTML('After');check(t.isHTML(h)&&!t.isScript(h)&&String(h)==='<span>After</span>');
a.innerHTML=h;check(a.textContent==='After'&&a.firstChild.localName==='span');"""
direct="""denied(()=>a.innerHTML='<span>After</span>');check(a.textContent==='Before');"""
SAMPLES=[
  T('unrestricted inert HTML',"a.innerHTML=wrap('After');check(a.textContent==='After')",(CODE,),after=1),
  T('required HTML',direct),
  T('require survives later list',direct,(REQUIRE,ALLOW,CODE)),
  T('merged field',direct,(CODE+', '+REQUIRE+', '+ALLOW,)),
  T('uppercase directive',direct,(CODE,"REQUIRE-TRUSTED-TYPES-FOR   'script'",ALLOW)),
  T('name restriction alone',"denied(()=>t.createPolicy('other',{}));a.innerHTML=wrap('After')",(CODE,ALLOW),after=1),
  T('nonce fallback',typed,("default-src 'nonce-Qmx1ZQ=='",REQUIRE,ALLOW),after=1),
  T('typed commit',typed,after=1),
  T('first matching list alone insufficient',"denied(()=>t.createPolicy('note',{}))",POLICY+("trusted-types other",)),
  T('conjunction',typed,(CODE,REQUIRE,"trusted-types other note",ALLOW),after=1),
  T('empty list',"denied(()=>t.createPolicy('note',{}))",(CODE,REQUIRE,"trusted-types")),
  T('none',"denied(()=>t.createPolicy('note',{}))",(CODE,REQUIRE,"trusted-types 'none'")),
  T('wildcard',typed,(CODE,REQUIRE,"trusted-types *"),after=1),
  T('case-sensitive names',"denied(()=>t.createPolicy('Note',{}))"),
  T('duplicate refused',"t.createPolicy('note',{});denied(()=>t.createPolicy('note',{}))"),
  T('duplicate restricted elsewhere',"t.createPolicy('note',{});denied(()=>t.createPolicy('note',{}))",POLICY+("trusted-types note 'allow-duplicates'",)),
  T('duplicate explicitly allowed',"check(t.createPolicy('note',{})!==t.createPolicy('note',{}))",(CODE,REQUIRE,"trusted-types note 'allow-duplicates'")),
  T('recursive dictionary',"denied(()=>t.createPolicy('note',{get createHTML(){t.createPolicy('note',{});return wrap}}))"),
  T('missing callback',"const p=t.createPolicy('note',{});denied(()=>p.createHTML('After'))"),
  T('callback extra arguments',"""const p=t.createPolicy('note',{createHTML:(s,b)=>wrap(s+b)});
a.innerHTML=p.createHTML('Af','ter');""",after=1),
  T('forged lookalikes',"""const h=t.createPolicy('note',{createHTML:wrap}).createHTML('After');
const fake=Object.create(h);check(!t.isHTML(fake)&&!t.isHTML({toString:()=>String(h)}));
denied(()=>a.innerHTML=fake);denied(()=>a.innerHTML={toString:()=>String(h)});"""),
  T('brand not coercion',"""const h=t.createPolicy('note',{createHTML:wrap}).createHTML('After');
h.toString=()=>'<span>Altered</span>';a.innerHTML=h;check(a.textContent==='After')""",after=1),
  T('wrong value kind',"""const p=t.createPolicy('note',{createScript:wrap,createScriptURL:wrap});
const s=p.createScript('After'),u=p.createScriptURL('After');
check(t.isScript(s)&&t.isScriptURL(u)&&!t.isHTML(s)&&!t.isHTML(u));
denied(()=>a.innerHTML=s);denied(()=>a.innerHTML=u);"""),
  T('native empties',"""check(t.isHTML(t.emptyHTML)&&t.isScript(t.emptyScript)&&String(t.emptyHTML)==='');
a.innerHTML=t.emptyHTML;check(!a.textContent);a.textContent='Before'"""),
  T('default conversion',"""check(t.defaultPolicy===null);
const p=t.createPolicy('default',{createHTML:(s,b,k)=>{check(b==='TrustedHTML'&&k==='Element innerHTML');return wrap(s)}});
check(t.defaultPolicy===p);a.innerHTML='After';""",(CODE,REQUIRE,'trusted-types default'),after=1),
  T('default cannot duplicate',"""t.createPolicy('default',{});denied(()=>t.createPolicy('default',{}))""",
    (CODE,REQUIRE,"trusted-types * 'allow-duplicates'")),
  T('default null',"""t.createPolicy('default',{createHTML:()=>null});denied(()=>a.innerHTML='After')""",
    (CODE,REQUIRE)),
  T('default error',"""const error=new Error('rejected');let seen=false;t.createPolicy('default',{createHTML(){throw error}});
try{a.innerHTML='After'}catch(e){seen=e===error}check(seen)""",(CODE,REQUIRE)),
  T('default bypassed by typed value',"t.createPolicy('default',{createHTML:()=>null});"+typed,(CODE,REQUIRE),after=1),
  T('detached parser',"""const dp=new DOMParser();denied(()=>dp.parseFromString(wrap('After'),'text/html'));
const h=t.createPolicy('note',{createHTML:wrap}).createHTML('After');
check(dp.parseFromString(h,'text/html').body.textContent==='After');"""),
  T('shadow root',"""const root=document.createElement('div').attachShadow({mode:'open'});
denied(()=>root.innerHTML=wrap('After'));root.innerHTML=t.createPolicy('note',{createHTML:wrap}).createHTML('After');
check(root.textContent==='After');"""),
  T('default sink names',"""let seen=[];
t.createPolicy('default',{createHTML:(s,b,k)=>{seen.push(k);return wrap(s)}});
new DOMParser().parseFromString('First','text/html');
document.createElement('div').attachShadow({mode:'open'}).innerHTML='Second';
check(seen.join('|')==='DOMParser parseFromString|ShadowRoot innerHTML');""",(CODE,REQUIRE)),
  T('inert ceiling',"""const p=t.createPolicy('note',{createHTML:s=>s});
denied(()=>a.innerHTML=p.createHTML('<img alt="label">'));
denied(()=>a.innerHTML=p.createHTML('<span lang="en">After</span>'));"""),
  T('no active grant',"""const p=t.createPolicy('note',{createScript:s=>s,createScriptURL:s=>s});
const q=document.currentScript,s=p.createScript('void 0'),u=p.createScriptURL('/inert');
check(q!==null);denied(()=>q.src=u);denied(()=>q.text=s);denied(()=>q.textContent=s);
denied(()=>q.setAttribute('src',u));denied(()=>document.createElement('script'));
denied(()=>a.setAttribute('onclick',s));check(typeof fetch==='undefined');"""),
  T('over program',status=1),
  T('empty program',status=1),
  T('no nonce authority',policies=("script-src 'self'",REQUIRE),status=2),
  T('wrong nonce',nonce='Q3lhbg==',status=2),
  T('second list blocks inline',policies=POLICY+("script-src 'self'",),status=2),
  T('earlier list blocks inline',policies=("script-src 'self'",)+POLICY,status=2),
  T('duplicate directive',policies=(CODE,REQUIRE+"; "+REQUIRE),status=2),
  T('unsupported group',policies=(CODE,"require-trusted-types-for 'style'"),status=2),
  T('mixed none',policies=(CODE,REQUIRE,"trusted-types 'none' note"),status=2),
  T('unknown directive',policies=(CODE,REQUIRE,'unsupported value'),status=2),
  T('unknown token',policies=(CODE,REQUIRE,"trusted-types 'other'"),status=2),
  T('no policy',policies=(),status=2),
  T('extra empty layer',policies=(CODE+', ,'+REQUIRE,),status=2),
  T('extra separator',policies=(CODE,REQUIRE+'\r\n'),status=2),
  T('sixteen layers',direct,POLICY+tuple(REQUIRE for _ in range(13))),
  T('seventeen layers',policies=POLICY+tuple(REQUIRE for _ in range(14)),status=2),
]
if __name__=='__main__':
    if len(sys.argv)!=1:raise SystemExit('no options')
    body=['static const Control fixtures[]={\n']
    for row in SAMPLES:
        if b'</script' in row.source.lower() or len(row.source)>8192:raise SystemExit('review input')
        fields=', '.join(json.dumps(s) for s in row.policies) or 'NULL'
        body.append('{%d,%d,"%s","%s",{%s}},\n'%(row.length,len(row.policies),row.nonce,
                    hashlib.sha256(row.source).hexdigest(),fields))
    (BOX/'samples.h').write_text(''.join(body)+'};\n')
