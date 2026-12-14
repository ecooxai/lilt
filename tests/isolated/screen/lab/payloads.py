#!/usr/bin/python3
"""Build-time only. Seal the two project-owned synthetic movies and pages
into the private server. Never retrieve or embed a URL, trace or profile."""
import sys,hashlib
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import fixture,film,catalog
def fixture_file(path,expected):
    data=Path(path).read_bytes()
    if hashlib.sha256(data).hexdigest()!=expected: raise ValueError('wrong synthetic recording')
    return data
items={'catalog_home':catalog.begin,'catalog_results':catalog.results,
       'catalog_view':catalog.view,'catalog_model':catalog.model,
       'scene_a':fixture.BEGIN,'scene_b':fixture.END,'scene_js':fixture.SCRIPT,
       'film_a':film.BEGIN,'film_b':film.END,'film_js':film.SCRIPT,
       'sealed':fixture_file('tmp/movie86/fragmented.mp4',film.HASH),
       'progressive':fixture_file('tmp/live87/clock.mp4',film.STREAM_HASH)}
dest=Path('build/isolated/screen/lab-data.h')
with dest.open('w') as f:
    for name,blob in items.items():
        f.write('static const unsigned char '+name+'[]={\n')
        for n in range(0,len(blob),32):
            f.write(','.join(map(str,blob[n:n+32]))+',\n')
        f.write('};\n')
