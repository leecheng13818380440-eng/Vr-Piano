"""Build Windows 73-key Czerny lessons locally. See Czerny.md for inputs and attribution."""
import itertools, json, re, sys, collections
from pathlib import Path
from xml.etree import ElementTree as ET

source, dest = map(Path, sys.argv[1:])
dest.mkdir(exist_ok=True)
supplement = {16,19,20,23,25,26,29,31,32,33,34,35,37,38,40}


def performance():
    # The local A5 Music Network performance has a tempo track and one running-status
    # piano track at 384 PPQ, 120 bpm. Only accept that particular layout.
    data = (source/'book.mid').read_bytes()
    if data[:14] != bytes.fromhex('4d54686400000006000100020180'):
        raise ValueError('Unexpected Op.299 MIDI header')
    i = data.rindex(b'MTrk') + 8
    t, notes, active = 0, [], {}
    while i < len(data):
        delta = 0
        while data[i] >= 128:
            delta = delta*128 + data[i]-128
            i += 1
        t += delta*128 + data[i]
        i += 1
        if data[i] >= 128:
            op = data[i]
            i += 1
        if op == 255:
            break
        if op not in (128,144,176):
            raise ValueError(op)
        key, velocity = data[i:i+2]
        i += 2
        if op == 144 and velocity:
            active[key] = len(notes)
            notes.append([t,key,t+90])
        elif op != 176 and key in active:
            notes[active.pop(key)][2] = t
    cuts = [0]+[i for i in range(1,len(notes)) if notes[i][0]-notes[i-1][0]>2000]+[len(notes)]
    if len(cuts)!=41 or len(notes)!=67720:
        raise ValueError('Check Op.299 movement boundaries')
    return [notes[a:b] for a,b in zip(cuts,cuts[1:])]


def score_digits(path):
    # Match printed finger numbers to the nearest notehead within the same bar.
    tree = ET.fromstring(b'<pages>'+path.read_bytes()+b'</pages>')
    digits = {}
    for bar in tree.iter():
        if bar.get('class')!='measure':
            continue
        heads, labels = [], []
        for item in bar.iter():
            if item.get('class')=='note':
                use = item.find('./{*}g[@class="notehead"]/{*}use')
                if use is None:
                    continue
                x,y = map(float,re.search(r'translate\(([^)]+)',use.get('transform'))[1].replace(',',' ').split())
                heads.append((x+110,y,item.get('id')))
            if item.get('class')=='fing':
                label = item.find('./{*}text')
                value = ''.join(item.itertext()).strip()
                if label is not None and re.fullmatch('[1-5]',value):
                    labels.append((float(label.get('x')),float(label.get('y')),int(value)))
        for x,y,d in labels:
            options = [(abs(x-u)*5+abs(y-v),key) for u,v,key in heads if abs(x-u)<115 and abs(y-v)<1650]
            if options:
                key = min(options)[1]
                digits[key] = d if digits.get(key,d)==d else 0
    return digits, re.findall(r'#E08([0-9AB])-',ET.tostring(next((e for e in tree.iter() if e.get('class')=='meterSig'),ET.Element('g')),encoding='unicode'))


def finger(groups,hand):
    # Dynamic programming across successive attack shapes; editorial digits
    # dominate the transition cost. A chord must use distinct ordered fingers.
    costs = {():0}
    path = []
    prev = []
    for group in groups:
        back, new = {}, {}
        for seq in itertools.combinations(range(1,6),len(group)):
            ds = seq if hand else seq[::-1]
            own = sum(1000*(d!=row[3]) if row[3] else (.15*abs(d-3)+
                      (d in (1,5) and row[1]%12 in (1,3,6,8,10))) for row,d in zip(group,ds))
            if len(ds)>1:
                own += abs(min(4,(group[-1][1]-group[0][1])*.6)-abs(ds[-1]-ds[0]))
            best = float('inf')
            for old,c in costs.items():
                if prev:
                    dist = (group[0][1]-prev[0][1])*(1 if hand else -1)
                    move = ds[0]-old[0]
                    if abs(dist)>10:
                        c += .4
                    elif not dist:
                        c += .6*(move!=0)
                    elif move*dist>0:
                        c += abs(abs(move)-abs(dist)*.58)
                    elif (dist>0 and ds[0]==1 and old[0] in (2,3,4)) or (dist<0 and old[0]==1 and ds[0] in (2,3,4)):
                        c += 1.6
                    else:
                        c += 5
                    for row,d in zip(group,ds):
                        if d in old and prev[old.index(d)][2]>row[0] and prev[old.index(d)][1]!=row[1]:
                            c += 6
                if c<best:
                    best,back[ds]=c,old
            new[ds]=best+own
        path.append(back)
        costs,prev=new,group
    ds=min(costs,key=costs.get)
    for group,back in zip(reversed(groups),reversed(path)):
        for row,d in zip(group,ds):
            row.append(d+hand*5)
        ds=back[ds]


def build(op,no,take=None):
    base='czerny-op%d-%03d'%(op,no)
    events=[]
    if take:
        bpm,num,den=80,4,4
        first=take[0][0]
        for t,k,e in take:
            events.append(((t-first)/384,k,(e-first)/384,0,int(k>=60)))
    else:
        music=json.loads((source/(base+'play.json')).read_bytes())
        digits,meter=score_digits(source/(base+'score-1100.svg'))
        num,den = (map(int,meter) if len(meter)==2 and all(x.isdigit() for x in meter) else (4,4))
        bpm=min(music['bpm'],{599:84,849:88,299:96}[op])
        for n in music['sound']:
            events.append((n['q'],n['p'],n['e'],digits.get(n.get('id'),0),2-n['s']))
    # Shift out-of-range notes into the 73-key viewport, preserving pitch class.
    shift=any(k<28 or k>100 for _,k,*_ in events)
    parts=[[],[]]
    anchors=[48,72]
    last=-100
    for t,k,e,d,h in sorted(events):
        start=round(t*3600/bpm)
        if start-last<3:
            start=last
        last=start
        end=max(start+2,round(e*3600/bpm))
        key=k+12 if k<28 else k-12 if k>100 else k
        parts[h].append([start,key,end,d])
    by_time=collections.defaultdict(dict)
    for h,part in enumerate(parts):
        for row in part:
            by_time[row[0]][row[1]]=(h,row)
    groups=[[],[]]
    for tick,chord in sorted(by_time.items()):
        items=sorted(chord.items())
        if len(items)>10:
            raise ValueError((base,tick,len(items)))
        hands=[[],[]]
        if take or any(sum(v[0]==h for v in chord.values())>5 for h in (0,1)):
            def cost(split):
                total=0
                for h,sub in enumerate((items[:split],items[split:])):
                    if sub:
                        total+=max(0,sub[-1][0]-sub[0][0]-12)*10
                        total+=sum(abs(k-anchors[h])+.35*abs(k-(48+24*h)) for k,_ in sub)
                return total
            split=min(range(max(0,len(items)-5),min(5,len(items))+1),key=cost)
            for i,(_,(_,row)) in enumerate(items):
                hands[int(i>=split)].append(row)
        else:
            for _,(h,row) in items:
                hands[h].append(row)
        for h,group in enumerate(hands):
            if group:
                groups[h].append(group)
                anchors[h]=sum(r[1] for r in group)/len(group)
    for h in range(2):
        finger(groups[h],h)
    rows=sorted(r for part in groups for g in part for r in g)
    prev={}
    for r in rows:
        for k in (r[1],r[4]):
            if k in prev:
                prev[k][2]=min(prev[k][2],r[0]-1)
            prev[k]=r
    matched=sum(d and (f-1)%5+1==d for _,_,_,d,f in rows)
    text='%d %d %d %d %d %d %d\n'%(bpm,num,den,len(rows),matched,shift,bool(take))
    text+=''.join('%d %d %d %d\n'%(t,e,k,f) for t,k,e,d,f in rows)
    (dest/('%d-%d.study'%(op,no))).write_text(text,encoding='ascii')
    print(op,no,len(rows),matched,int(shift),num,den,len(by_time),flush=True)


if __name__=='__main__':
    takes=performance()
    for op,count in [(599,100),(849,30),(299,40)]:
        for no in range(1,count+1):
            build(op,no,takes[no-1] if op==299 and no in supplement else None)
