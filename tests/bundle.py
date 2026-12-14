#!/usr/bin/python3
"""Exercise the public local-only script bridge with bounded synthetic sources."""
from pathlib import Path
import re
import subprocess
import tempfile

from trial_network import large_fixture


def check(path, flags, title, expected):
    result = subprocess.run(
        ["build/lilt", "--dump", *flags, str(path.resolve())],
        check=True, capture_output=True, text=True, timeout=8,
    )
    stats = result.stdout.splitlines()[0]
    assert f'title="{title}"' in stats and "truncated=0" in stats, stats
    assert int(re.search(r"scripts=(-?\d+)", stats).group(1)) == expected, stats
    print(stats)


with tempfile.TemporaryDirectory(prefix="program-set-", dir="tmp") as stage:
    root = Path(stage)
    enabled = ["--enable-local-scripts"]
    target = root / "app.html"
    for step in range(7):
        code = f"if(external++!=={step})throw Error('external ordering');"
        if step == 0:
            code = "globalThis.external=0;" + code
        if step == 6:
            code += "document.title=[ord,units,external].join('/');"
        (root / f"bundle-{step}.js").write_text(code)
    for shape in [(40, 1421920, 859508), (32, 1211786, 861500)]:
        body, units = large_fixture(*shape)
        target.write_text("<title>inert</title><body>" + body.replace('src="/', 'src="'))
        check(target, [], "inert", 0)
        check(target, enabled, f"{shape[0]}/{units}/7", shape[0] + 7)
    target.write_text("<title>inert</title><body>" +
                      "<script>document.title='partial'</script>" * 97)
    check(target, enabled, "inert", -1)
print("Local bundles: sized scripts, sibling loading, order, disabled mode and overflow OK")
