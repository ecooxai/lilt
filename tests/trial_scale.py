"""Local component workload shaped by coarse inventory counts only.
No public code, page bytes, media, metadata, cookies or network routes.
This is a parser/data-volume fixture, not an estimate of public execution cost.
"""
import json
from trial_network import sri

INLINE_TOTAL = 1_421_920
MAX_BODY = 859_508
EXTERNAL = 7
INLINE = 40
ROWS = 32

def checked_payload(index, byte_count):
    # Exercise the JSON decoder and ordered bootstrap with generated records.
    # All per-chunk data is consumed and checked; retain only the summary.
    count = byte_count // 1024
    records = [{"id":i, "region":(index+i)%13, "description":"sky-"*188}
               for i in range(count)]
    data = json.dumps(records,separators=(',',':'))
    pre = ("globalThis.catalog={i:0,n:0,records:0,modules:[]};" if not index else "")
    pre += "(()=>{const page=JSON.parse('"
    post = ("');let n=0;"
            f"if(page.length!=={count}||catalog.i!=={index})throw Error('out of order');"
            "for(let i=0;i<page.length;i++){const r=page[i];"
            f"if(r.id!==i||r.region!==(i+{index})%13||!r.description.startsWith('sky-'))"
            "throw Error('bad catalog');"
            "n+=r.description.length}"
            "catalog.i++;catalog.records+=page.length;catalog.n+=n;})();")
    extra = byte_count-len(pre+post+data)
    assert extra>=0
    width,remainder=divmod(extra,count)
    for i,r in enumerate(records):r['description']+='z'*(width+(i<remainder))
    code=pre+json.dumps(records,separators=(',',':'))+post
    assert byte_count==len(code.encode())
    return code, count, sum(len(r["description"]) for r in records)

def scale_component(runtime):
    resources={}
    preamble=['<aside id="records" hidden style="display:none">']
    for i in range(ROWS):
        preamble.append(f'<article data-id="{i}"><h3><span>Entry {i}</span></h3></article>')
    preamble.append('</aside>')
    # Keep the checks fixed-width so the inventory includes the player boot.
    check=(
        "if(catalog.i!==39||catalog.records!==Number('CCCCCCCC')||"
        "catalog.n!==Number('BBBBBBBB')||catalog.modules.join('')!=='0123456'||"
        f"document.getElementById('records').children.length!=={ROWS})"
        "throw Error('incomplete catalog');")
    remain=INLINE_TOTAL-MAX_BODY-len(runtime.encode())-len(check)
    width,extra=divmod(remain,INLINE-2)
    sizes=[MAX_BODY]+[width+(i<extra)for i in range(INLINE-2)]
    n=records=0
    for i,size in enumerate(sizes):
        code,count,amount=checked_payload(i,size)
        n+=amount;records+=count
        preamble.append('<script nonce="SW50ZXJuYWw=">'+code+'</script>')
        if i%6==0 and i//6<EXTERNAL:
            j=i//6
            source=(f"if (catalog.i!=={i+1}||catalog.modules.length!=={j})"
                    f"throw Error('catalog module order');catalog.modules.push({j});").encode()
            path=f'/catalog/{j}.js'
            resources[path]=('text/javascript',source)
            preamble.append('<script src="'+path+'" integrity="'+sri('sha256',source)+'"></script>')
    check=check.replace('CCCCCCCC',f'{records:08d}').replace('BBBBBBBB',f'{n:08d}')
    runtime=check+runtime
    assert len(resources)==EXTERNAL and sum(sizes)+len(runtime.encode())==INLINE_TOTAL
    print('Synthetic bootstrap:',len(sizes)+1,'inline,',sum(sizes)+len(runtime.encode()),
          'bytes,',max(sizes),'max body,',records,'JSON records,',len(resources),'SRI sources',flush=True)
    return ''.join(preamble),runtime,resources
