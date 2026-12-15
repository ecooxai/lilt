"""Use the actual unchanged entry_policy and entry_source for the normal arm."""
import hashlib,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import keys
from check.cohort import ROOT
inputs={
    'page.c':'06177d028f0a8ea231375608364ca844878e6537c1021d14d29113b15469c5ac',
    'static.h':'9a83bd0a45b9ba45f59c81ec2a500a24fd8d6fef44fd78ea8f51d2f1f1ba74ef',
    'path.h':'f3fc5135851a248a2532f22f039d5664818922408faa18c85a4bab3ad30915c1',
    'flow_copy.py':'e4fbdd81c3712b9648cc6d994f3a5d29652a3a5aec0461e47170eb35cdb81bf5',
    'flow_marks.h':'7411f70dda1f8746ba53b5a0319d3f6df71e2ed8c12993879a739991ea5e5749'
}
def setup():
    if len(sys.argv)!=1:raise SystemExit('No arguments permitted')
    for path,digest in inputs.items():
        body=(Path('tests/isolated')/path).read_bytes()
        if hashlib.sha256(body).hexdigest()!=digest:raise SystemExit('Review pinned '+path)
        if path=='page.c':
            start=body.index(b'static int entry_policy(')
            stop=body.index(b'static unsigned document_issue(',start)
            snippet=body[start:stop]
    keys.generate(checked=True)
    (ROOT/'admit_policy.h').write_bytes(snippet)
if __name__=='__main__':setup()
