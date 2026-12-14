#!/usr/bin/python3
"""Read the dedicated script worker's readiness record before any document."""
import os
from pathlib import Path
import select
import struct
import subprocess

for trial in (False, True):
    binary = Path("build") / ("lilt-js-trial" if trial else "lilt-js")
    for interactive in (False, True):
        args = [binary.resolve()] + (["--local-events"] if interactive else [])
        with subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              stderr=subprocess.DEVNULL, cwd="/", close_fds=True,
                              env={"LANG":"C", "TZ":"UTC"}) as proc:
            try:
                assert select.select([proc.stdout], [], [], 1.5)[0], "no readiness record"
                hello = os.read(proc.stdout.fileno(), 16)
                magic, abi, mode, capacity = struct.unpack("=IIII", hello)
                assert magic == 0x52445931 and abi != 0 and 0 < capacity <= 2**21
                assert mode == int(interactive) + 2 * int(trial)
                status = Path("/proc") / str(proc.pid) / "status"
                info = dict(line.split(":", 1) for line in status.read_text().splitlines())
                assert int(info["NoNewPrivs"]) == 1 and int(info["Seccomp"]) == 2
                assert {p.name for p in (status.parent / "fd").iterdir()} == {"0", "1", "2"}
                assert proc.poll() is None
                proc.stdin.close()
                assert proc.wait(timeout=1) == 2
                assert proc.stdout.read() == b""
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()
        print("Ready before document: mode", mode, "filters active, standard descriptors only")
