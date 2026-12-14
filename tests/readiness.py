#!/usr/bin/python3
"""One-response, numeric-only readiness check. Never evaluate page source."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import Thread
import subprocess,json,os
test=b"""<!doctype html><title>private-marker</title>
<script nonce="nonce123">document.title="secret-source"</script>
<script src="/forbidden.js"></script><script type=module src="https://example.org/mod.js"></script>
<script type="application/ld+json">{"title": "private"}</script>
<form><input name="a"></form><video></video><img src="/no.png">"""
requests=[]
class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        requests.append(self.path)
        self.send_response(200)
        self.send_header("Content-Type","text/html")
        self.send_header("Content-Security-Policy","default-src 'none'; script-src 'self' 'nonce-nonce123'")
        self.send_header("Content-Length",str(len(test)))
        self.end_headers()
        self.wfile.write(test)
with ThreadingHTTPServer(("127.0.0.1",0),Handler) as server:
    Thread(target=server.serve_forever,args=(.1,),daemon=True).start()
    try:
        path=f'http://127.0.0.1:{server.server_port}/fixture?do-not-store'
        def call(*args):
            return subprocess.run(['./build/lilt','--readiness',*args],capture_output=True,
                                  text=True,timeout=5,env={**os.environ,'no_proxy':'127.0.0.1','NO_PROXY':'127.0.0.1'})
        assert call('file:///not-allowed').returncode==2
        assert call('--enable-local-scripts',path).returncode==2
        p=call(path)
        assert p.returncode==0 and not p.stderr,(p.returncode,p.stderr)
        r=json.loads(p.stdout)
        assert all(type(v) in (int,bool) for v in r.values())
        assert requests==['/fixture?do-not-store']
        assert r['status']==200 and r['complete'] and r['has_policy']
        assert r['same_entry_origin']==1 and r['response_bytes']==len(test)
        assert r['classic']==2 and r['module']==1 and r['data_or_other']==1
        assert r['inline']==r['inline_policy_matches']==1 and r['inline_bytes']==len('document.title="secret-source"')
        assert r['same_origin']==r['other_origin']==r['same_origin_policy_matches']==1
        assert r['external']==2 and r['nonce_or_sri']==1
        assert r['forms']==r['inputs']==r['video_tags']==1
        assert not r['scripts_run'] and not r['subresource_loads'] and not r['remote_execution']
        print("Readiness: one document, no subresources or page execution; numeric output only")
    finally:
        server.shutdown()
