"""Two-script fixture assembled from the original local sailboat geometry."""
from pathlib import Path
import base64, hashlib, struct, sys
sys.path.insert(0,str(Path(__file__).resolve().parent.parent/'observer'))
from synthetic import POLICY, response

SOURCE=Path(__file__).with_name('session.js').read_bytes()
VIEW=Path(__file__).with_name('paint.html').read_bytes().split(b'<script nonce=',1)[0]
SRI=b'sha256-'+base64.b64encode(hashlib.sha256(SOURCE).digest())
START=b"""<script nonce="Qmx1ZQ==" src="/controller.js" defer integrity="INTEGRITY"></script>
<script nonce="Qmx1ZQ==">
window.PanelModel = class {
    constructor() { this.order='started'; this.count=0; this.phase=0; }
    commit(frame, view, title) {
        frame.className=view;
        document.title=title;
        this.order='waiting';
    }
};
</script>""".replace(b'INTEGRITY',SRI)
CSS=b"""<style>
#input-box{left:629px;top:498px;width:30px;height:26px}
#switch{width:22px;height:22px}
.idle #dash{width:60px;background-color:#ffb084}
.ready #dash{width:180px;background-color:#a3f1df}
.back #dash{width:91px;background-color:#ba9aff}
.back #ring{background-color:#332250}
.dim #stage #sky{background-color:#141e3d}
.dim #led{background-color:#9bacd3}
.dim #ring{display:none}
.dim #sun{width:26px;height:26px;left:339px;top:185px;background-color:#fff4b6;border-radius:13px}
</style>"""
BASE=VIEW.replace(b'</head>',CSS+b'</head>')+b'<div id="input-box"><input id="switch" type="checkbox" aria-label="Change scene"></div>'
HTML=BASE+START+b'</body></html>'
PAYLOAD=(response('lesson',HTML,'text/html',POLICY+"; style-src 'unsafe-inline'")+
          response('controller.js',SOURCE,'text/javascript'))
HEADER=struct.pack('=4I',0x4f424931,5,len(PAYLOAD),2)

def state(view,checked):
    body=BASE.replace(b'id="frame"',b'id="frame" class="'+view.encode()+b'"',1)
    if checked:body=body.replace(b'id="switch"',b'id="switch" checked',1)
    return body+b'</body></html>'

STATES=[('',False),('idle',False),('ready',True),('dim',True),('back',False)]
