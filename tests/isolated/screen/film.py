"""Two ordered responders, one ordinary MP4 SourceBuffer. No remote URLs."""
from pathlib import Path
import base64,hashlib
HASH='41cf22be519eb05f1f212143dac12e470da2e2b9f54004608c68f1c19eaa1faf'
TAG='"lilt-'+HASH+'"'
BYTES,PIECES,W,H=81659,6,480,270
SCRIPT=Path(__file__).with_name('film.js').read_bytes()
SRI=b'sha256-'+base64.b64encode(hashlib.sha256(SCRIPT).digest())
BEGIN=b"""<!doctype html><html><head><meta charset="utf-8"><title>Waiting</title>
<style>
body{margin:0;background:#08101e}div{position:absolute;left:0;top:0}
#panel{left:124px;top:105px;width:552px;height:390px;background:#162338;border-radius:20px}
#glow{top:12px;left:12px;width:528px;height:318px;background:#273e55;border-radius:16px}
#screen{left:36px;top:36px;width:480px;height:270px}
video{display:block;width:480px;height:270px}
#rail{top:349px;left:60px;width:456px;height:8px;background:#2f425f;border-radius:4px}
#progress{width:0;height:8px;background:#99e3d1;border-radius:4px}
#signal{top:345px;left:36px;width:16px;height:16px;background:#5a6d82;border-radius:8px}
.ready #signal{background:#f8c077}
.blocked #signal{background:#ee454a}
.frame0 #signal,.frame1 #signal,.frame2 #signal,.frame3 #signal{background:#99e3d1}
.frame0 #progress{width:8px}.frame1 #progress{width:114px}
.frame2 #progress{width:228px}.frame3 #progress{width:342px}
.ended #signal{background:#be9af1}.ended #progress{width:456px}
</style></head><body>
<div id="panel" data-endpoint=\""""
END=b'''"><div id="glow"></div>
<div id="screen"><video id="film" controls muted width="480" height="270"></video></div>
<div id="rail"><div id="progress"></div></div><div id="signal"></div></div>
<script defer src="/film.js" integrity="'''+SRI+b'''"></script></body></html>'''
STREAM_HASH='0f3d79c4f7ccc9d5dc7d99e53f3d22fd9d168fce0e903d789f26b8278dffb04d'
STREAM_TAG='"lilt-'+STREAM_HASH+'"'
STREAM_BYTES=82368
def article(peer,progressive=False):
    return (BEGIN+peer+(b'/stream/' if progressive else b'/part/')+END,SCRIPT,
            b"default-src 'none'; script-src 'self'; style-src 'unsafe-inline'; base-uri 'none'; media-src blob:; connect-src "+peer)
def part(movie,n):
    return movie[n*len(movie)//PIECES:(n+1)*len(movie)//PIECES]
