"""Rank unlabelled windows. Only explicit reviewer labels enter training."""
import math,re,json
from pathlib import Path

def check_id(v):
    if not isinstance(v,str) or not re.fullmatch('[0-9a-f]{20}',v):raise ValueError('id')
    return v

def score(values,x):
    z=[]
    for b in range(4):
        for k in range(8):
            h=sum(x[15*b+i]*values[15*k+i] for i in range(15))
            z.append(max(h,.05*h))
    z.extend([0,1,0,0,0,1])
    s=values[-1]
    for j in range(32):
        h=sum(z[i]*values[120+38*j+i] for i in range(38))
        s+=values[1336+j]*max(h,.05*h)
    return 1/(1+math.exp(-max(-18,min(18,s))))

def mine(data,model):
    ident=check_id(data['id'])
    tag,cut,*w=Path(model).read_text().split()
    if tag!='TAP3-12x8x32' or len(w)!=1369:raise ValueError('V3 required')
    weights=list(map(float,w))
    frames=data['frames']
    if not isinstance(frames,list) or len(frames)>15000:raise ValueError('frames')
    choices=[]
    for f in frames:
        x=f['x']
        side=f['side']
        if (len(x)!=60 or len(side)!=12 or any(not abs(v)<=2 for v in x)
            or any(not abs(v)<100 for v in side if v is not None)
            or any(type(f[k])!=int for k in ['ms','stage','key','gap','segment'])
            or not 0<=f['gap']<=160 or not 0<=f['key']<=127 or f['stage'] not in [2,3,4,5]):
            raise ValueError('bad observation')
        f['p']=round(score(weights,x),5)
        f['hit']=f['p']>=float(cut)
        f['rule']=bool(f['rule'])
        # A falling and settling trace may have been missed by both detectors.
        fall=max(x[5:41:5])-x[0]
        if f['stage']==2:
            if not f['hit'] and not f['rule']:continue
            kind='悬空疑似误触'
        elif f['rule']!=f['hit']:kind='两路判断不同'
        elif not f['hit'] and fall>.38:kind='回落未触发'
        elif f['hit']:kind='起音复核'
        else:continue
        f['kind']=kind
        choices.append(f)
    picks=[]
    for f in sorted(choices,key=lambda f:(f['kind']=='起音复核',-f['p'] if f['hit'] else f['x'][0]-max(f['x'][5:41:5]))):
        if any(abs(f['ms']-p['ms'])<210 for p in picks):continue
        if sum(p['stage']==f['stage'] for p in picks)>=18:continue
        picks.append(f)
    return dict(id=ident,paired=len(frames),items=sorted(picks,key=lambda f:f['ms']))

def training_rows(folder):
    rows=[]
    for file in sorted(folder.glob('*.json'),reverse=True):
        for f in json.loads(file.read_bytes())['items']:
            if f.get('label') in (0,1):
                label=f['label']
                hard=int(f['hit']!=bool(label))
                rows.append(' '.join(map(str,[label,hard,*f['x']])))
    return rows[:4096]
