"""Optional, synthetic-first fixed missing-interface diagnostic.

Compare identical entry bytes in the ordinary VM and in the observer-only
counter build. An absent global preceding an exception is a hint only. No
page data or traces are retained or printed. No user-supplied URLs.
"""
import json,re,sys
from pathlib import Path
import bundle
from box import require,iso,probe,invocation
from manifest import ROOT,SCAN,ORIGIN,SCRIPT,example,plan,validate
from probe import checks
BINARY=(ROOT/'lilt-lookup').resolve()
NAMES=re.findall(r'"([A-Z][A-Za-z0-9]*)"',Path(__file__).with_name('interfaces.inc').read_text())
require(len(NAMES)<=240 and sorted(set(NAMES))==NAMES)

def verify():
    fixed=bundle.pin()
    digest=iso.executable_id(BINARY)
    cmd=invocation(bundle.BINARY);scmd=invocation(SCAN);observer=invocation(BINARY)
    reports={}
    def compare(which,blob,result):
        require(iso.executable_id(BINARY)==digest and fixed==bundle.pin())
        obs=probe(BINARY,observer,digest,blob)
        require(iso.executable_id(BINARY)==digest and fixed==bundle.pin())
        require(result[:15]==obs[:15],'observer changed entry counters')
        hints=[]
        for before,after in zip(result[15:],obs[15:]):
            if before==after:continue
            require((before&65535)==(after&65535) and after>>24 in (4,5),'observer changed exception ordering')
            key=(after>>16)&255
            require(1<=key<=len(NAMES),'diagnostic interface outside vocabulary')
            hints.append([after&255,NAMES[key-1],'recent' if after>>24==4 else 'same dispatch only'])
        reports[which]=hints
        print(which,'paired counters and exception order agree. Missing interface hints:',hints,flush=True)
    controls,checks_json=bundle.tests(cmd,scmd,fixed)
    require(controls==checks(BINARY,observer,digest,version=5),'isolation controls changed')
    # The controls are constructed here, not copied from an external page.
    # The first one deliberately removes a configurable constructor, checks
    # that presence tests and side effects are unchanged, then makes a dynamic
    # property lookup. The second uses a non-standard name which cannot escape.
    main=example(SCRIPT)
    entries,_=plan(main,scmd,fixed[SCAN.name])
    require(len(entries)==1)
    url=ORIGIN+validate(main,entries[0])
    for name,want,body in [
        ('missing',[[1,'HTMLLinkElement','recent']],b"""const key=['HTML','Link','Element'].join('');
         if(!delete window[key] || key in window || Object.getOwnPropertyDescriptor(window,key)) throw new Error();
         document.getElementById('marker').textContent='Ready';document.title='Rendered';
         const value=window[key];value.prototype;"""),
        ('unrecognized',[],b"""const absent=window['NotAStandardInterface'];absent.prototype;"""),
        ('present',[],b"""const C=window.HTMLLinkElement;
          if(!C.prototype||!(document.createElement('link') instanceof C)) throw new Error();
          document.getElementById('marker').textContent='Ready';document.title='Rendered';"""),
        ('accessor',[],b"""let n=0;Object.defineProperty(window,'HTMLLinkElement',{get(){n++;return undefined}});
          const value=window.HTMLLinkElement;if(n!==1)throw new Error();value.prototype;"""),
        ('literal',[[1,'HTMLLinkElement','recent']],b"""delete window.HTMLLinkElement;
          const node=window.HTMLLinkElement;node.prototype;"""),
        ('intervening',[[1,'HTMLLinkElement','same dispatch only']],b"""delete window.HTMLLinkElement;
          const a=window.HTMLLinkElement;for(let i=0;i<20;i++){void window.document;}
          a.prototype;""")]:
        inline=b'<script nonce="Qmx1ZQ==">document.title="after"</script>'
        doc=example(SCRIPT.replace(b'defer',b'')+inline,policy="script-src 'strict-dynamic' 'nonce-Qmx1ZQ=='")
        blob=bundle.final(doc,[bundle.record(url,body)])
        r=probe(bundle.BINARY,cmd,fixed[bundle.BINARY.name],blob)
        require(r[0:6]==(0,2,2,0,0,0 if name=='present' else 1) and r[6]&7==7,
                ('fixture error',name,r[:10]))
        if name!='present':require(r[9]==25,('fixture error kind',name,r[:10]))
        compare(name,blob,r);require(reports[name]==want,name)
    print('PASS 6 local lookup controls, 20 observer and 14 immutable delivery controls',flush=True)
    data=dict(classification='Anonymous diagnostic only; missing global hint is not proven causation or site success',
              binaries={**fixed,BINARY.name:digest},controls=controls,catalog_checks=checks_json,
              entries={},lookup=reports)
    return fixed,digest,cmd,scmd,compare,data

def main():
    require(sys.argv[1:] in ([],['--live']))
    fixed,digest,cmd,scmd,compare,data=verify()
    if len(sys.argv)==1:return
    for target in ('watch','search'):
        data['entries'][target]=bundle.trial(target,cmd,scmd,fixed,compare)
        Path('tmp/isolated-lookup.json').write_text(json.dumps(data,indent=2)+'\n')

if __name__=='__main__':main()
