"""Independent reference.json to C++ stream parity test with generated five-finger input."""
import json, math, subprocess, sys, tempfile
from pathlib import Path

root = Path(sys.argv[1] if len(sys.argv)>1 else "D:/piARnoBuild")
ai = json.loads((root/"LabData/reference.json").read_bytes())["ai"]
weights = ai["weights"]

def lane():
    rest, history, floor, fired = [], [0.]*30, 0., -10000
    for n, t in enumerate(range(0, 3300, 33)):
        fingers = yield
        if not rest:
            rest = fingers[:]
        y = []
        for i, f in enumerate(fingers):
            d = (rest[i]-f)*80
            rest[i] += (f-rest[i])*(.48 if d<0 else .015)
            y.append(max(-20,min(60,d)))
        v = y[1]
        others = y[:1]+y[2:] or [v]
        x = [v,v-sum(others)/len(others),v-min(others),v-floor]
        history = [max(-2,min(2,k/20)) for k in x]+[1]+history[:25]
        z = min(y)
        if z<35:
            floor += (.48 if z<floor else .07)*(max(-10,min(22,z))-floor)
        data = history+[0,1,0,0,0,1]
        logit = weights[0]
        for j,out in enumerate(weights[1:17]):
            logit += out*max(0,sum(a*b for a,b in zip(data,weights[17+j*36:])))
        score = 1/(1+math.exp(-max(-18,min(18,logit))))
        edge = n>=5 and score>=ai["cut"] and t-fired>=125
        if edge:
            fired = t
        yield score,int(edge)

with tempfile.TemporaryDirectory() as tmp:
    log = Path(tmp)/"generated.log"
    model = root/"DeskHands/tapnet-v1.txt"
    with log.open("w") as f:
        print("# TAPNET",model.read_text().split()[1],file=f)
        for start in [1000,5000]:
            full,proxy = lane(),lane()
            for n in range(100):
                v = [.4+.02*math.sin(n+i) for i in range(5)]
                v[1] -= .35*max(0,math.sin(n*.4))
                next(full)
                next(proxy)
                print("NET",start+33*n,1,60,*v,*full.send(v),*proxy.send([v[1],v[1]]),n+1,file=f)
    subprocess.run([root/"shadow.exe",model,log],check=True)
    bad = Path(tmp)/"truncated.txt"
    bad.write_text(model.read_text()[:100])
    assert subprocess.run([root/"shadow.exe",bad,log]).returncode==2
