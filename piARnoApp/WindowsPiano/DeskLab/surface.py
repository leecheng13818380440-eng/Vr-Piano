"""Tabletop transfer benchmark. Never train on prompt timestamps."""
import operator, csv, math, random, struct
from pathlib import Path

def takes(folder):
    results=[]
    for path in sorted(Path(folder).glob('*.csv'),reverse=True):
        if not path.stem.isdecimal():continue
        try:
            with path.open() as f:
                rows=csv.reader(f)
                meta=next(rows)
                if meta[0]!='# desk_v1':continue
                beats=list(map(int,next(rows)[1:]))
                next(rows)
                seen=[[],[]]
                for row in rows:
                    if len(row)!=132:raise ValueError()
                    seen[int(row[1])].append(int(row[3])==2)
                results.append([path.stem,int(meta[2]),len(beats),[[sum(x),len(x)] for x in seen if x]])
        except (ValueError,IndexError,OSError,StopIteration):
            results.append([path.stem,-1,0,[]])
    return results

def scenarios(height,song,pose):
    # 30 Hz, 14 seconds. No key travel. Resting contact is not an attack.
    for mode,title in enumerate(['单指轻敲','邻指联动','双指齐敲','快速连敲','双手静止','贴桌滑动','整手移位']):
        beats=[90+i*(12 if mode==3 else 24) for i in range(10)]
        target=[6,7] if mode==2 else [6]
        refs=[(b,i) for b in beats for i in target] if mode<4 else []
        frames=[]
        for n in range(420):
            y=[0.]*10
            drift=0
            if mode<4:
                d=min((b-n for b in beats if b>=n),default=999)
                lift=height*math.sin(math.pi*d/8)**2 if d<8 else 0
                for i in target:y[i]=lift
                if mode==1:y[7]=.38*lift
            elif mode>4 and 90<=n<330:
                drift=40*math.sin((n-90)*math.pi/60)
                if mode==6:y[5:]=[height*math.sin((n-90)*math.pi/30)**2]*5
            frames.append([y,drift])
        yield title,frames,refs
    # Preserve recorded timing. Clip all points below a fixed surface before adding noise.
    frames=[]
    for n in range(420):
        coords=struct.unpack_from('<156h',pose,n*800)
        frames.append([[max(0,coords[78*(i//5)+15*(1+i%5)+1]/10) for i in range(10)],0])
    refs=[(round(t*30/1001),i) for t,i,_,_,_ in song['runs'][0]['events'] if 0<=t<14000]
    yield '月光 · 平面截断',frames,refs

def predict(frames,ai,noise):
    rng=random.Random(428)
    w=ai['weights']
    history=[[0.]*30 for _ in range(10)]
    floor=[0.,0.]
    last=[-10]*10
    hits=[]
    def scale(x):return max(-2,min(2,x/20))
    for n,(heights,_) in enumerate(frames):
        ys=[v+rng.gauss(0,noise) for v in heights]
        for i,y in enumerate(ys):
            h=i//5
            others=ys[h*5:h*5+5]
            others.pop(i%5)
            history[i]=[scale(y),scale(y-sum(others)/4),scale(y-min(others)),scale(y-floor[h]),1]+history[i][:25]
            x=history[i]+[int(i%5==j) for j in range(5)]+[1]
            z=w[0]
            for j in range(16):
                idx=17+j*36
                z+=w[1+j]*max(0,sum(map(operator.mul,x,w[idx:idx+36])))
            if z>=math.log(ai['cut']/(1-ai['cut'])) and n-last[i]>=4:
                last[i]=n
                hits.append((n,i))
        for h in range(2):
            low=min(ys[5*h:5*h+5])
            if low<35:floor[h]+=(.48 if low<floor[h] else .07)*(max(-10,min(22,low))-floor[h])
    return hits

def simulate(height,noise,r,pose):
    result=[]
    for name,frames,refs in scenarios(height,r['songs']['81'],pose):
        preds=predict(frames,r['ai'],noise)
        missing=sorted(refs)
        marks=[]
        for n,i in preds:
            matched=next((a for a in missing if a[1]==i and abs(n-a[0])<=2),None)
            if matched:missing.remove(matched)
            marks.append([n,i,int(bool(matched))])
        marks.extend([n,i,-1] for n,i in missing)
        result.append(dict(name=name,frames=frames,marks=marks,refs=refs))
    return result
