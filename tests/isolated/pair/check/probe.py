#!/usr/bin/python3
"""Fixed-list offline comparison only; no CLI grant or variable material."""
from pathlib import Path
import ctypes,json,sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import run as pair
from cohort import CORPUS,SUCCESSES,ROOT,make,corpus_hash
from keys import PIN_CHECK
from box import require,iso,invocation

GUEST=(ROOT/'guest').resolve()
JUDGE=(ROOT/'judge').resolve()
STAGES={10:'packet',11:'document fields',12:'document parse',13:'original spans',
        14:'policy',15:'one contrast',16:'resource context and URL',17:'grant binding',
        18:'raw response fields',19:'body and SRI',20:'projection'}

def check(case,role,result):
    # Independent fixture oracle. Do not choose the consumer from either
    # case metadata or an expected dispatch rank in the actual assessor.
    phase=case.order()
    turns=[[v,0,0,0] for v in phase]
    turns[1][2]=3
    ready=read=False
    faults=started=0
    for q in (1,3,2):
        for i in range(1,8):
            if phase[i-1]!=q:continue
            row=turns[i-1]
            if role==1 and i==case.target:
                row[2]=3;continue
            started+=1
            fault=0
            if i==3 and case.mask=='before':fault=2
            if i==5:
                ready=case.provider!='no'
                if case.provider=='throw':fault=2
            if i==6 and case.mask=='added' and ready:fault=2
            if i==7:
                read=ready and case.read in ('indexed','decoy','named','accessor')
                if not read:fault=1 if case.read in ('indexed','decoy') else 2
            faults+=int(bool(fault))
            row[1:]=[started,2 if fault else 1,fault]
    data=[started,faults,0,2 if read else 1]+[v for row in turns for v in row]
    require(tuple(data)==result[4:],('slot mismatch',case.name,role,data,list(result[4:])))

def main():
    require(len(sys.argv)==1 and corpus_hash()==PIN_CHECK,'sealed inputs')
    require(ctypes.CDLL(None).prctl(36,1,0,0,0)==0,'launch supervision')
    sigs=json.loads((ROOT/'proof.json').read_text())
    ids={binary:iso.executable_id(binary) for binary in (GUEST,JUDGE,pair.CLEAN)}
    cmd=invocation(GUEST)
    images=(GUEST,JUDGE,CORPUS,make,check)
    rows=[]
    for i,sample in enumerate(CORPUS,1):
        row,_=pair.execute(cmd,ids,sigs,i,review=images)
        if sample.negative:
            require(row['rejection_stage'] in STAGES and not row['both_released'],'unvetted refusal')
        else:
            expect=7 if sample.read in ('indexed','decoy') else 0
            require(row['consumer']==expect and row['both_released'],('original slot attribution',sample.name))
        rows.append(row)
    require(all(iso.executable_id(k)==v for k,v in ids.items()),'image changed')
    stats={k:sum(r['verdict']==k for r in rows) for k in pair.NAMES}
    refused={v:sum(r['rejection_stage']==k for r in rows) for k,v in STAGES.items()}
    report=dict(scope='Authored signed packets only. No acquisition, authorization change, UI, site, device or media.',
        inputs=PIN_CHECK,identity={k.name:v for k,v in ids.items()},cases=rows,decisions=stats,refused=refused)
    Path('tmp/admit-report.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS',len(SUCCESSES),'paired checks;',len(CORPUS)-len(SUCCESSES),
        'staged refusals;',len(rows)*2,'guests reaped; original slot',rows[0]['consumer'],
        'A/B actual turns',rows[0]['armA'][33],rows[0]['armB'][33])
    print(stats)
if __name__=='__main__':main()
