#!/usr/bin/python3
"""Run the unmodified private trial brokers against a dedicated V8 test worker.
No public URL input; no change to production binaries or package contents.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

root = Path.cwd()
ap = argparse.ArgumentParser()
ap.add_argument("case", choices=("network", "gtk", "scale", "viewport"))
args = ap.parse_args()
with tempfile.TemporaryDirectory(dir="tmp", prefix="fixture-v8-") as d:
    base = Path(d).resolve()
    (base / "build").mkdir()
    (base / "tmp").mkdir()
    (base / "media").symlink_to(root / "media", target_is_directory=True)
    profile = base / "config"
    (profile / "lilt").mkdir(parents=True)
    (profile / "lilt/js-engine").write_text("v8")
    # local_worker_path deliberately rejects symlinks. Keep the expected
    # broker filename in a disposable directory, and prove inode identity.
    files = ("lilt", "lilt-js-v8", "lilt-js-v8-trial", "lilt-raster", "lilt-markup",
             "trial-loader", "trial-gtk", "lilt-media", "lilt-dual", "lilt-progress")
    for name in files:
        src = root / "build" / name
        if name in ("lilt-media", "lilt-dual", "lilt-progress") and not src.exists():
            if args.case != "network":raise RuntimeError(f"{name} required by GTK media trial")
            continue
        dest = base / "build" / ("lilt-js-trial" if name == "lilt-js-v8-trial" else name)
        os.link(src, dest)
        if not dest.samefile(src):raise RuntimeError(f"Unexpected {name} in test directory")
    env = dict(os.environ, XDG_CONFIG_HOME=str(profile), NO_AT_BRIDGE="1",
               SDL_AUDIODRIVER="dummy", LP_NUM_THREADS="2")
    if subprocess.check_output(["./build/lilt","--js-worker"],cwd=base,env=env).strip()!=b"lilt-js-v8":
        raise RuntimeError("Wrong engine on production control")
    print("Private trial: lilt-js-v8-trial. Production controls: lilt-js-v8.", flush=True)
    script = "trial_network.py" if args.case=="network" else "trial_gtk.py"
    cmd = ["/usr/bin/python3", "-B", str(root / "tests" / script)]
    if args.case in ("scale", "viewport"):cmd.append("--"+args.case)
    if args.case!="network":
        cmd = ["xvfb-run", "-a", "-n", "255", "-s", "-screen 0 1280x900x24 +extension GLX"] + cmd
    subprocess.run(cmd, env=env, cwd=base, timeout=90, check=True)
