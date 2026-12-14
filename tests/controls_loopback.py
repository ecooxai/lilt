#!/usr/bin/python3
"""Test only a temporary, allowlisted loopback origin. Never open physical devices."""
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from pathlib import Path
from threading import Thread
import os,subprocess,time
seen=[]
root=Path('build/media-player')
class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        seen.append(self.path)
        if self.path=="/":
            body=Path("examples/controls.html").read_bytes()
            mime="text/html"
        elif self.path=="/fixture.mp4":
            body=(root/"fixture.mp4").read_bytes()
            mime="video/mp4; codecs=avc1.42E01E"
        elif self.path.startswith("/results?"):
            body=b"<title>Submission received</title><form action='/search'><textarea name='q'></textarea></form>"
            mime="text/html"
        elif self.path=="/search?q=C+programming":
            body=b"<title>Multiline received</title><p>OK</p>"
            mime="text/html"
        elif self.path=="/start":
            body=b"<title>Refresh source</title><noscript><meta http-equiv=refresh content='0; URL=/header'></noscript>"
            mime="text/html"
        elif self.path=="/header":
            body=b"<title>Refresh header</title>"
            mime="text/html"
        elif self.path=="/done":
            body=b"<title>Refresh destination</title><meta http-equiv=refresh content='5; URL=/never'>"
            mime="text/html"
        else:self.send_error(404);return
        self.send_response(200);self.send_header("Content-Type",mime)
        if self.path=="/header":self.send_header("Refresh","0;url=/done")
        self.send_header("Content-Length",str(len(body)));self.end_headers()
        self.wfile.write(body)
    def log_message(self,*args):pass

if not (root/"fixture.mp4").exists():raise SystemExit("Run sh media/tests/player.sh first")
start=time.monotonic()
with ThreadingHTTPServer(("127.0.0.1",0),Handler) as server:
    Thread(target=server.serve_forever,daemon=True).start()
    p=subprocess.run(["./build/controls-gui",f"http://127.0.0.1:{server.server_port}/"],
      timeout=30,env={**os.environ,"NO_AT_BRIDGE":"1","no_proxy":"127.0.0.1","NO_PROXY":"127.0.0.1",
                      "SDL_AUDIODRIVER":"dummy","G_DEBUG":"fatal-warnings"})
    server.shutdown()
assert not p.returncode,(p.returncode,seen)
assert seen==["/","/results?q=C%2B%2B+%2F+%CE%B1&format=film&cc=yes&mode=search&source=lilt","/",
"/fixture.mp4","/fixture.mp4","/results?q=second&format=all&source=lilt","/search?q=C+programming","/start","/header","/done"],seen
print(f"19 GUI states, 10 verified requests (no video preload), {time.monotonic()-start:.3f}s")
