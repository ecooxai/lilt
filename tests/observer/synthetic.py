"""Pure static fixture authoring. This file never fetches a page or executes a script."""
import base64
import hashlib
import struct

URL = "https://lilt.invalid/"
POLICY = "default-src 'none'; script-src 'self' 'nonce-Qmx1ZQ=='; base-uri 'none'; object-src 'none'"
BOOT = """const marker = document.getElementById("marker");
marker.textContent = "Ready"; document.title = "Rendered";"""
BODY = b"""if (marker.textContent !== "Ready") throw Error("ordering");
marker.className = "verified"; const tail = document.createElement("span");
tail.id = "tail"; marker.appendChild(tail);"""
GOOD = '<script nonce="Qmx1ZQ==">'+BOOT+'</script>'
SRI = "sha256-"+base64.b64encode(hashlib.sha256(BODY).digest()).decode()
EXTERNAL = f'<script src="/next.js" integrity="{SRI}"></script>'


def response(path, body, mime, csp="", hops=0):
    fields=[(URL+path).encode(),mime.encode(),csp.encode(),body]
    return struct.pack("=6I",200,hops,*(len(x) for x in fields))+b"".join(fields)


def transcript(scripts, *other, policy=POLICY, hops=0):
    document=('<!doctype html><html><head><title>Initial</title></head><body>'
              '<div id="marker">Waiting</div>'+scripts+'</body></html>').encode()
    payload=response("lesson",document,"text/html",policy,hops)+b"".join(other)
    return struct.pack("=4I",0x4f424931,1,len(payload),1+len(other))+payload


def large(blocks,total,largest):
    """Use only observed program sizes. No public code or response in this file."""
    inline=[]
    for i in range(blocks):
        n=largest if i==0 else (total-largest)*i//(blocks-1)-(total-largest)*(i-1)//(blocks-1)
        prefix="globalThis.evaluations=0;" if i==0 else ""
        prefix+=f'if(evaluations++!=={i})throw Error("sequence");void "'
        suffix='";'
        body=prefix+"x"*(n-len(prefix)-len(suffix))+suffix
        assert len(body)==n
        inline.append(body)
    assert sum(len(x) for x in inline)==total
    scripts=''.join('<script nonce="Qmx1ZQ==">'+x+'</script>' for x in inline)
    assets=[]
    for i in range(7):
        scripts+=f'<script src="/chunk-{i}.js"></script>'
        code=f'if(evaluations++!=={blocks+i})throw Error("order");'
        if i==6:
            code+=BOOT+BODY.decode()
        assets.append(response(f"chunk-{i}.js",code.encode(),"text/javascript"))
    return transcript(scripts,*assets)


def examples():
    script=response("next.js",BODY,"text/javascript")
    guard='<span id="inert">Untouched</span>'
    commit=guard+GOOD+EXTERNAL
    # Expected: status, candidates, accepted, catalog misses, denied, JS faults, DOM mask.
    return {
        "apply":(transcript(GOOD+EXTERNAL,script),(0,2,2,0,0,0,15)),
        "transfer":(transcript(commit,script),(0,2,2,0,0,0,31)),
        "touched":(transcript(commit+'<script nonce="Qmx1ZQ==">document.getElementById("inert").textContent="Changed"</script>',script),(0,3,3,0,0,0,15)),
        "duplicate":(transcript(commit+'<div id="marker">Other</div>',script),(0,2,2,0,0,0,0)),
        "off":(transcript(""),(0,0,0,0,0,0,0)),
        "load-a":(large(40,1421920,859508),(0,47,47,0,0,0,15)),
        "load-b":(large(32,1211786,861500),(0,39,39,0,0,0,15)),
        "denied":(transcript(GOOD.replace("Qmx1ZQ==","UmVk")),(0,1,0,0,1,0,0)),
        "missing":(transcript(GOOD+EXTERNAL),(0,2,1,1,0,0,3)),
        "wrong-mime":(transcript(GOOD+EXTERNAL,response("next.js",BODY,"text/plain")),(0,2,1,0,1,0,3)),
        "integrity":(transcript(GOOD+EXTERNAL,response("next.js",BODY+b" ","text/javascript")),(0,2,1,0,1,0,3)),
        "policy":(transcript(GOOD,policy="default-src 'none'"),(3,0,0,0,0,0,0)),
        "hop":(transcript(GOOD,hops=1),(1,0,0,0,0,0,0)),
        "inputs":(transcript('<script nonce="Qmx1ZQ==">'+
          'const m=navigator.mediaDevices;'+
          'Promise.all([m.enumerateDevices(),'+
          'm.getUserMedia({video:true,audio:true}).then(()=>false,e=>e.name==="NotAllowedError"),'+
          'm.getDisplayMedia({video:true}).then(()=>false,e=>e.name==="NotAllowedError")])'+
          '.then(([devices,a,b])=>{if(devices.length===0&&a&&b){'+BOOT+'}});</script>'),(0,1,1,0,0,0,3)),
        "fault":(transcript(GOOD+'<script nonce="Qmx1ZQ==">throw Error("local fixture")</script>'),(0,2,2,0,0,1,3)),
        "environment":(transcript('<script nonce="Qmx1ZQ==">'+
          'if(typeof fetch!=="undefined"||location.origin!=="https://lilt.invalid")throw Error("scope");'+
          'let denied=false;try{Function("return 1")}catch(e){denied=e.name==="EvalError"}'+
          'if(!denied)throw Error("policy");'+BOOT+'</script>'),(0,1,1,0,0,0,3)),
    }


if __name__=="__main__":
    for name,(blob,_) in examples().items():
        print(name,hashlib.sha256(blob).hexdigest())
