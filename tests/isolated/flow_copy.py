#!/usr/bin/python3
"""Instrument only a private, pinned C interpreter copy. No live inputs."""
import hashlib, re
from pathlib import Path

BASE = Path('build/deps/quickjs-policy.c')
OUT = Path('build/isolated/quickjs-flow.c')
src = BASE.read_bytes()
if hashlib.sha256(src).hexdigest() != 'ae7fccb7137baa8bf0e4fe5a73f994da925533a7c210492c7a96b5f6064724a1':
    raise SystemExit('Review the interpreter version before tracing')
lines = src.decode().splitlines(keepends=True)

def insert_before(n, code):
    lines[n-1] = code + '\n' + lines[n-1]

def insert_after(n, code):
    lines[n-1] += code + '\n'

def replace(n, old, new):
    if lines[n-1].count(old) != 1:
        raise SystemExit('Instruction no longer matches at ' + str(n))
    lines[n-1] = lines[n-1].replace(old, new)

header, = [i+1 for i,s in enumerate(lines) if s.startswith('JSValue JS_Throw(JSContext *ctx, JSValue obj)')]
insert_before(header, '#include "flow_marks.h"')
insert_before(7359, '    lilt_flow_record(0);')
insert_before(17787, '''    LiltMark *lmark=NULL;
    unsigned lprev=OP_nop, lcurrent=OP_nop, lsrc=0, lout=0, lerr=0;
#define L_INPUT (lsrc ? lsrc : flow_default(lprev))
#define L_TAG (JS_IsUndefined(sp[-1]) ? L_INPUT : 0)''')
for n in (17788,17803):
    replace(n,'opcode = *pc++','(lprev=lcurrent,lsrc=lout,lout=0,lcurrent=opcode=*pc++)')
insert_before(17899,'    lmark=flow_enter(sf,b->var_count,argc,argv);')
insert_after(18001,'                    if(lmark)lmark->mapped=1;')
for n in (18217,18253):
    insert_before(n,'                flow_call(lmark,call_argv,call_argc,L_INPUT);')
    insert_after(n+1,'                lout=flow_after(lmark,ret_val);')
    insert_before(n+4,'                if(opcode==OP_tail_call||opcode==OP_tail_call_method)flow_return(lmark,lout);')
dup, = [i+1 for i,s in enumerate(lines) if 18040<i<18149 and 'CASE(OP_dup):' in s]
insert_after(dup,'            lout=L_TAG;')
insert_before(18293,'            flow_return(lmark,L_TAG);')
insert_before(18296,'            flow_return(lmark,F_LITERAL);')
def hook(op,kind,i):
    if kind == 'var_ref':
        if op=='get':return f'lout=flow_ref(var_refs[{i}]->pvalue,0,0);'
        return f'flow_ref(var_refs[{i}]->pvalue,1,{"(lout=L_TAG)" if op=="set" else "L_TAG"});'
    arg=int(kind=='arg')
    if op=='get':return f'lout=flow_get(lmark,{arg},{i});'
    return f'flow_put(lmark,{arg},{i},{"(lout=L_TAG)" if op=="set" else "L_TAG"});'

for n in range(18611,18651):
    if not lines[n-1].strip():continue
    m=re.search(r'CASE\(OP_(get|set|put)_(loc|arg|var_ref)([01238])\): ',lines[n-1])
    if not m:raise SystemExit('short assignment changed')
    op,kind,idx=m.groups()
    replace(n,m.group(0),m.group(0)+hook(op,kind,'*pc' if idx=='8' else idx)+' ')
for n,kind in ((18562,'loc'),(18588,'arg'),(18659,'var_ref'),(18687,'var_ref'),(18739,'loc'),(18752,'loc')):
    insert_before(n,'                '+hook('get',kind,'idx'))
for n in (18571,18580,18597,18606,18669,18678,18705,18718,18765,18778,18790):
    kind='arg' if n in (18597,18606) else 'var_ref' if 18669<=n<=18718 else 'loc'
    op='set' if 'JS_DupValue' in lines[n-1] else 'put'
    insert_before(n,'                '+hook(op,kind,'idx'))
insert_before(18727,'                flow_put(lmark,0,idx,0);')
insert_after(18805,'            flow_escape();')
insert_before(19148,'                unsigned lkind=F_SLOW; \\')
insert_before(19157,'                            lkind=F_DATA; \\')
insert_before(19169,'                            lkind=flow_missing(ctx,sp[-1],atom); \\')
insert_before(19180,'                if(JS_IsUndefined(val))lout=lkind; \\')
for n in (19190,19194):
    insert_before(n,'''            if(JS_IsUndefined(sp[-1])&&get_u32(pc)==JS_ATOM_prototype)
                lerr=(flow_operand(lprev)<<8)|L_INPUT;''')
insert_after(20545,'''    lout=0;
    if(lerr){lilt_flow_record(lerr);lerr=0;}''')
insert_before(20592,'''    flow_leave(lmark);
#undef L_TAG
#undef L_INPUT''')
OUT.write_text(''.join(lines))
