#!/usr/bin/python3
"""Record only a synthetic local Cairo page; check video colors, format and lifecycle."""
from tempfile import TemporaryDirectory
from pathlib import Path
from subprocess import run, check_output
import time,os,json,stat,hashlib
start=time.monotonic()
with TemporaryDirectory(dir="tmp") as temp:
    root=Path(temp).resolve()
    fixture=root/"record.html"
    fixture.write_text("<title>Record fixture</title><body style='margin:0'>"
        "<div style='height:1300px; background:#e40800'></div>"
        "<div style='height:1300px; background:#0030e5'></div></body>")
    run(["./build/record-gui",str(fixture),str(root)],env={**os.environ,"NO_AT_BRIDGE":"1","G_DEBUG":"fatal-warnings"},
        check=True,timeout=30)
    assert not list(root.glob(".lilt-record-*"))
    for name in ("page","switch","close"):
        f=root/(name+".webm")
        assert stat.S_IMODE(f.stat().st_mode)==0o600
        streams=json.loads(check_output(["ffprobe","-loglevel","error","-show_streams","-of","json",str(f)],timeout=8))["streams"]
        assert len(streams)==1 and streams[0]["codec_name"]=="vp9"
        v=streams[0]
        assert v["codec_type"]=="video" and v["width"]<=1280 and v["height"]<=720 and v["r_frame_rate"]=="10/1",v
        pixels=check_output(["ffmpeg","-nostdin","-loglevel","error","-threads","1","-filter_threads","1","-i",str(f),
            "-vf","scale=1:1","-f","rawvideo","-pix_fmt","rgb24","-threads","1","pipe:1"],timeout=10)
        assert len(pixels)>=3
        first,last=list(pixels[:3]),list(pixels[-3:])
        print(f"{name}: VP9 {v['width']}×{v['height']} {len(pixels)//3} frames · first {first} last {last}")
        if name=="page":
            assert len(pixels)>=36 and first[0]>160 and first[2]<80 and last[0]<80 and last[2]>160,(first,last)
        if name=="switch":assert last[2]>160 and last[0]<80
print(f"Tab-only recording passed in {time.monotonic()-start:.3f}s")
