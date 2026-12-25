"""Score motion_replay rows. No frames, paths or landmarks in the report."""
import json, math, sys, hashlib, urllib.request
from pathlib import Path

def score(rows,k):
    x=7+4*k
    jumps=returns=miss=0
    steps=[];lags=[];history=[];window=[]
    prev=None
    for i,r in enumerate(rows):
        if prev is None or prev[0]!=r[0] or not 0<r[1]-prev[1]<=125:
            history=[];window=[]
        if window:
            d=math.hypot(r[x]-prev[x],.65*(r[x+1]-prev[x+1]))
            jumps+=d>.10
            window=window[-4:]
            # Same quiet windows for all variants, defined on unfiltered data.
            if len(window)==4 and all(max(v[j] for v in window+[r])-min(v[j] for v in window+[r])<.018 for j in (2,3)):
                steps.append(d*1000)
            if r[-1]!=prev[-1] and not prev[6] and prev[-1]>=0:
                # A seam crossing sustained for at least 150 ms.
                stable=[]
                for v in rows[i:i+20]:
                    if v[0]!=r[0] or v[6] or v[-1]!=r[-1] or (stable and not 0<v[1]-stable[-1][1]<=125):break
                    stable.append(v)
                    if v[1]-r[1]>=150:break
                if stable and stable[-1][1]-r[1]>=150:
                    lag=next((v[1]-r[1] for v in stable if v[x+2]==r[-1] and not v[x+3]),None)
                    if lag is None:miss+=1
                    else:lags.append(lag)
        if not r[x+3] and r[x+2]>=0:
            if not history or history[-1][0]!=r[x+2]:
                if len(history)>=2 and history[-2][0]==r[x+2] and r[1]-history[-1][1]<=180:returns+=1
                history.append((r[x+2],r[1]))
        window.append(r);prev=r
    def pct(a,q):return round(sorted(a)[int(q*(len(a)-1))],3) if a else None
    return [len(steps),pct(steps,.5),pct(steps,.95),jumps,returns,len(lags),miss,pct(lags,.5),pct(lags,.95),sum(int(r[x+3]) for r in rows)]

def report(folder):
    raw=(folder/'motion.txt').read_bytes()
    rows=[list(map(float,s.split())) for s in raw.splitlines()]
    assert rows and all(len(r)==20 for r in rows)
    runs={}
    for group in sorted(set(r[0] for r in rows)):
        subset=[r for r in rows if r[0]==group]
        runs[str(int(group))]=[len(subset),sum(int(r[4]) for r in subset),sum(int(r[5]) for r in subset),
                               *[score(subset,k) for k in range(3)]]
    return dict(id=hashlib.sha256(raw).hexdigest()[:16],runs=runs,timing=json.loads((folder/'timings.json').read_text()))

def send(path):
    from open_server import URL
    req=urllib.request.Request(URL+'vision',path.read_bytes(),{'Origin':URL.rstrip('/'),'X-Center':'1','Content-Type':'application/json'})
    with urllib.request.urlopen(req,timeout=45) as res:
        if json.load(res)['id']!=json.loads(path.read_bytes())['id']:raise ValueError('unexpected response')

if __name__=='__main__':
    folder=Path(sys.argv[1])
    d=report(folder)
    path=folder/'vision-pending.json'
    path.write_text(json.dumps(d))
    print(d)
    if '--send' in sys.argv:
        send(path)
        path.replace(folder/'vision-sent.json')
