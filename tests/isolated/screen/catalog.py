"""Build-only, original private search screens. No fetched assets."""
from pathlib import Path
import base64,hashlib
here=Path(__file__).resolve().parent
view=(here/'catalog-view.js').read_bytes()
model=(here/'catalog-model.js').read_bytes()
def tag(path,source,defer):
    sri=b'sha256-'+base64.b64encode(hashlib.sha256(source).digest())
    return b'<script '+(b'defer ' if defer else b'')+b'src="'+path+b'" integrity="'+sri+b'"></script>'
# The first tag needs model.js, which comes *after* it in HTML but has
# no defer attribute. The visible title and seal require a real execution.
top=b"""<!doctype html><html><head><meta charset="utf-8"><title>Field Notes</title>
<style>
body{margin:0;background:#0b1222;color:#eef8ff;font-size:20px}
div,form{margin:0;position:absolute;left:0;top:0}
#shell{left:64px;top:56px;width:672px;height:488px;background:#17253c;border-radius:24px;overflow:hidden}
#art{width:672px;height:148px;background:linear-gradient(#273865,#93d5e3);overflow:hidden}
#sun{left:465px;top:42px;width:80px;height:80px;border-radius:40px;background:#ffecbc}
#far{left:-45px;top:85px;width:462px;height:194px;border-radius:96px;background:#44708a}
#near{left:178px;top:114px;width:520px;height:175px;border-radius:86px;background:#193456}
#water{top:133px;width:672px;height:15px;background:#204463}
#tag{left:42px;top:44px;width:200px;height:20px;color:#f3f8ff}
#signal{left:42px;top:181px;width:12px;height:12px;border-radius:6px;background:#e75577}
#shell.ready #signal{background:#87efd0}
#name{left:68px;top:178px;width:525px;height:18px;font-size:16px;color:#9fbad8}
#heading{left:42px;top:226px;width:592px;height:48px;font-size:36px}
#search{left:42px;top:298px;width:588px;height:54px}
input{width:588px;height:54px;border-radius:10px;background:#f0f7fc;color:#132b46;font-size:24px}
#card{left:42px;top:298px;width:588px;height:76px;background:#254565;border-radius:12px}
#result{left:22px;top:20px;width:536px;height:38px;font-size:26px;color:#92efce}
a{color:#92efce}
#hint{left:42px;top:407px;color:#a7bddd;font-size:16px;width:587px;height:32px}
</style>"""
top+=tag(b'/view.js',view,True)+tag(b'/model.js',model,False)
top+=b"""</head><body><div id="shell"><div id="art"><div id="sun"></div><div id="far"></div><div id="near"></div><div id="water"></div><div id="tag">FIELD NOTES</div></div>
<div id="signal"></div><div id="name">LOADING</div>"""
begin=top+b"""<div id="heading">Find a short film</div>
<form id="search" action="/results" method="get"><input type="search" name="q" placeholder="Search films" required></form>
<div id="hint">TYPE LIGHT AND PRESS ENTER</div></div></body></html>"""
results=top+b"""<div id="heading">Results for light</div>
<div id="card"><div id="result"><a href="/film">Light study</a></div></div>
<div id="hint">1 RESULT  /  SELECT A FILM TO WATCH</div></div></body></html>"""
