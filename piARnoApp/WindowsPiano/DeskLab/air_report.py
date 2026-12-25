"""Aggregate same-event comparisons without uploading hand coordinates."""
import hashlib,json,urllib.request
from collections import defaultdict

def report(raw,replay=None):
    d=defaultdict(list)
    for line in raw.decode('utf8','replace').splitlines():
        a=line.split()
        if a:d[a[0]].append(a)
    if replay is not None:d['AIM']=[l.split() for l in replay.splitlines() if l.startswith('AIM ')]
    if not d['AIM'] or not d['TEST_RESULT'] or not d['FRONT_END']:return
    aim={a[1]:a for a in d['AIM']}
    held={a[1] for a in d['POINTER'] if a[5]=='1'}
    on={a[5]:a[4] for a in d['ON'] if len(a)>=8 and a[-1]=='CAMERA'}
    result=dict(x.split('=') for x in d['TEST_RESULT'][-1][2:])
    totals=[int(result.get(k,0)) for k in ('cancelled','missing_on','extra_on','median_us','p95_us','slide_ok')]
    probes=sum(int(a[5]) for a in d['PROBE'])
    totals.extend([probes,len(d['PROBE']),sum(int(a[4]) for a in aim.values()),len(aim)])
    models=[]
    for col in (2,7,8,9,3):
        keys=[];jumps=0
        for t,a in aim.items():
            if t in held:keys=[];continue
            if keys and not 0<int(t)-keys[-1][1]<=100:keys=[]
            k=int(a[col])
            if keys and k==keys[-1][0]:keys[-1][1]=int(t);continue
            if len(keys)>1 and keys[-2][0]==k and int(t)-keys[-1][2]<110:jumps+=1
            keys=(keys+[[k,int(t),int(t)]])[-2:]
        stats=[0,0,0,0,jumps,0,0]
        for a in d['TEST_TRIAL']:
            if a[-1]!='0' or a[2] not in ('3','4'):continue
            b=aim.get(on.get(a[1]))
            if not b:continue
            i=0 if a[2]=='3' else 2
            correct=b[col]==a[4]
            stats[i]+=correct;stats[i+1]+=1
            stats[5]+=correct and b[2]!=a[4]
            stats[6]+=not correct and b[2]==a[4]
        models.append(stats)
    return dict(id=hashlib.sha256(raw).hexdigest()[:20],live=int(replay is None),totals=totals,models=models)

def send(url,data):
    req=urllib.request.Request(url+'air',json.dumps(data).encode(),headers={'Origin':url.rstrip('/'),'X-Center':'1'})
    with urllib.request.urlopen(req,timeout=60) as r:
        if json.load(r)['id']!=data['id']:raise ValueError('unexpected session')

if __name__=='__main__':
    from pathlib import Path
    import sys
    d=report(Path(sys.argv[1]).read_bytes(),Path(sys.argv[2]).read_text())
    print(json.dumps(d))
