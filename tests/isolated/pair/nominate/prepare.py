"""Generate a finite list of known bytes and project the unchanged private policies."""
import sys
from pathlib import Path
from examples import CASES,generate,digest,OUT,ordered
PINS={
    'page.c':'06177d028f0a8ea231375608364ca844878e6537c1021d14d29113b15469c5ac',
    'static.h':'9a83bd0a45b9ba45f59c81ec2a500a24fd8d6fef44fd78ea8f51d2f1f1ba74ef',
    'path.h':'f3fc5135851a248a2532f22f039d5664818922408faa18c85a4bab3ad30915c1',
    'pair/check/admit.h':'47b5242e11e8ccc7029995fde652aae08befaaad87d1f46a7e8eaa3d633f1bd5'
}
def setup():
    trial_only=sys.argv[1:]==['--ordered']
    if not trial_only and len(sys.argv)!=1:raise SystemExit('Only default or --ordered')
    inputs={}
    for path,pin in PINS.items():
        body=(Path('tests/isolated')/path).read_bytes()
        if digest(body)!=pin:raise SystemExit('Review '+path)
        inputs[path]=body.decode()
    source=inputs['page.c']
    old=inputs['pair/check/admit.h']
    snippet=source[source.index('static int entry_policy('):source.index('static unsigned document_issue(')]
    snippet+='#include "tests/isolated/static.h"\n'
    snippet+=old[old.index('static int field_snapshot('):old.index('/* Independent raw tag pass.')]
    entries=[]
    for key in ([None] if trial_only else CASES):
        trial=ordered() if trial_only else generate(key)
        entries.append('{%d,%d,"%s","%s","%s",{%s}},\n'%(len(trial.document),len(trial.assets),
                      digest(trial.document),digest(trial.assets),digest(trial.spans),','.join(map(str,trial.extents))))
    (OUT/('ordered_pins.h' if trial_only else 'nominate_pins.h')).write_text(snippet+'static const Pin pins[]={\n'+''.join(entries)+'};\n')
if __name__=='__main__':setup()
