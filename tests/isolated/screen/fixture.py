"""Pinned local CSS and controller. Emit a build-time digest, never payloads,
on the console. Tested servers use separately generated leafs for each run."""
from pathlib import Path
import base64,hashlib,sys
import film,catalog

HERE=Path(__file__).resolve().parent
BASE=(HERE.parent/'paint.html').read_bytes().split(b'<script nonce=',1)[0]
SCRIPT=(HERE/'actions.js').read_bytes()
SRI=b'sha256-'+base64.b64encode(hashlib.sha256(SCRIPT).digest())
CSS=b"""<style>
#gate{left:548px;top:498px;width:30px;height:26px}
#again{left:629px;top:498px;width:30px;height:26px}
#load,#reset{width:22px;height:22px}
#frame.idle #dash{background:#bec6db}
#frame.gold #dash{background:#ffc16e;width:360px}
#frame.mint #dash{background:#66edc1;width:360px}
#frame.mint #stage #sky{background:linear-gradient(#147796,#b8efcb)}
#frame.mint #tide{background:linear-gradient(#2daea7,#14385f)}
#frame.mint #sun{background:#fffecb;left:153px}
#frame.mint #knob{left:413px}#frame.mint #amount{width:420px}
#frame.blocked #dash{background:#ef6063}
#frame.blocked #ring{background:#772d47}
#frame.reset #dash{background:#bd97f7;width:76px}
#frame.reset #sun{background:#b898f1}
#frame.sleep #dash{background:#273247;width:76px}
#frame.sleep #stage #sky{background:#0f1321}
#frame.sleep #sun,#frame.sleep #ring{display:none}
</style>"""
BEGIN=BASE.replace(b'</head>',CSS+b'</head>')+b'<div id="gate" data-endpoint="'
END=b'''"><input id="load" type="checkbox" aria-label="Load palette"></div>
<div id="again"><input id="reset" type="checkbox" aria-label="Reset palette"></div>
<script defer src="/actions.js" integrity="'''+SRI+b'''"></script></body></html>'''
CSP=b"default-src 'none'; script-src 'self'; style-src 'unsafe-inline'; base-uri 'none'; connect-src "
MINT=b'{"palette":"mint"}'
GOLD=b'{"palette":"gold"}'

def article(peer,off=False):
    return (BEGIN+peer+b'/tone'+END,SCRIPT,CSP+(b"'none'" if off else peer))

def generate():
    # Split at the variable authority. Each side is pinned independently,
    # including the markup SRI, checked against exact TLS bytes in both roles.
    def constant(name,data):
        return ('#define '+name+'_SIZE '+str(len(data))+'u\n#define '+name+
                '_SHA "'+hashlib.sha256(data).hexdigest()+'"\n')
    return ''.join(constant(k,v) for k,v in [('PREFIX',BEGIN),('SUFFIX',END),('PROGRAM_BODY',SCRIPT),
        ('FILM_PREFIX',film.BEGIN),('FILM_SUFFIX',film.END),('FILM_PROGRAM',film.SCRIPT),
        ('CATALOG_ROOT',catalog.begin),('CATALOG_RESULTS',catalog.results),
        ('CATALOG_VIEW',catalog.view),('CATALOG_MODEL',catalog.model)])

if __name__=='__main__':
    if len(sys.argv)!=2 or sys.argv[1]!='build/isolated/screen/catalog.h':raise SystemExit(2)
    Path(sys.argv[1]).write_text(generate())
