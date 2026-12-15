"""Authored startup documents only. Hashes identify fixture bytes, never origin."""
from pathlib import Path
import base64,hashlib
OUT=Path('build/isolated/bootstrap')
CONTROLLER=Path(__file__).with_name('controller.js').read_bytes()
DIGEST=hashlib.sha256(CONTROLLER).digest()
INTEGRITY='sha256-'+base64.b64encode(DIGEST).decode('ascii')
NONCE='Qmx1ZQ=='
POLICIES=("script-src 'nonce-Qmx1ZQ==' 'strict-dynamic'; object-src 'none'",
          "script-src 'self' 'nonce-Qmx1ZQ=='; connect-src 'none'",
          "require-trusted-types-for 'script'; trusted-types notice")
MODES=('normal','silent','hidden','detached')
def page(mode):
    if mode not in MODES:raise ValueError()
    return ('''<!doctype html><html><head><title>Start</title><style>
body { margin: 16px; }
video { width: 384px; height: 216px; }
button { width: 128px; height: 48px; }
#signal { width: 112px; height: 28px; background-color: #ae422f; }
#signal.ready { background-color: #148bac; }
#signal.requested { background-color: #269856; }
.external { display: none; }
</style></head><body><section id="player"></section><div id="signal"></div>'''
    + '<script id="intro" nonce="'+NONCE+'">window.phase=1;</script>'
    + '<script id="model" type="application/json">{"mode":"'+mode+'"}</script>'
    + '<script id="boot" nonce="'+NONCE+'" src="/controller.js" integrity="'+INTEGRITY+'"></script>'
    + '<script id="end" nonce="'+NONCE+'">if(window.phase!==2||document.currentScript.id!=="end")throw Error();document.title="Ready";</script>'
    + '</body></html>').encode()
def pins():
    def digest(b):return '"'+hashlib.sha256(b).hexdigest()+'"'
    src='static const char *const markup_pin[]={'+','.join(digest(page(mode)) for mode in MODES)+'};\n'
    src+='static const char unit_pin[]='+digest(CONTROLLER)+';\n'
    src+='static const char *const policy_pin[]={'+','.join('"'+h+'"' for h in POLICIES)+'};\n'
    (OUT/'fixture.h').write_text(src)
if __name__=='__main__':pins()
