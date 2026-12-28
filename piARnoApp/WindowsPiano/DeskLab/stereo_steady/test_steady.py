"""V3 deterministic play tests. Does not use camera or sound hardware."""
import json
from pathlib import Path
import numpy as np
import piano as m
from types import SimpleNamespace
from tempfile import TemporaryDirectory
from collections import Counter

def seq(samples, step=33, glide=False, module=m):
    f=module.Finger(1.49)
    out=[]; decisions=[]
    for i,s in enumerate(samples):
        x,y,h=s[:3]
        r=f.step((1000+i*step, np.array([x,y,h],float), s[3] if len(s)>3 else 2.,None,None),glide)
        if r: out.append((i,*r))
        decisions.append((getattr(f,'reason',''), f.ptr.key))
    return out, decisions

def b5(heights):
    return [(10,60,h) for h in heights]

def test_contacts():
    for step in (17,33,50,80,100):
        rep,_=seq(b5([16,14,9,2,0,1]*10),step)
        assert [e[1:] for e in rep]==[(83,'tap')]*10,(step,rep)
        switch=[(x,60,h) for x in [10,32]*5 for h in (18,14,8,2,1,1)]
        assert [r[1] for r in seq(switch,step)[0]]==[83,81]*5
    rep,_=seq(b5([13,12,7,1,1]))
    assert rep==[(3,83,'tap')],rep
    assert seq(b5([14,14,0,14,14,0,16,15,2,1,0,0,16,0,0]),glide=True)[0]==[(9,83,'tap')]
    assert not seq(b5([1,1,1,1]),glide=True)[0]
    assert not seq(b5([18,16,2,2]),step=170)[0]
    boundary=[(14,60,15),(16,60,14),(17,60,9),(23,60,1),(24,60,1),(24,60,1)]
    assert [q[1:] for q in seq(boundary,glide=True)[0]]==[(83,'tap')]
    assert [q[1:] for q in seq(boundary[:3]+[(30,60,1)]*3,glide=True)[0]]==[(81,'tap')]
    assert [q[1] for q in seq([(21,140,h) for h in (19,15,9,2,1,1)])[0]]==[82]
    assert not seq([(x,60,1) for x in [10]*5+[33]+[10]*4],glide=True)[0]
    assert [q[1] for q in seq([(x,60,1) for x in [10]*5+[33]*4+[55]*4],glide=True)[0]]==[81,79]
    print('Synthetic B5 x10 and B5/A5 x10 per step at 17/33/50/80/100 ms, boundary lock, black key, bounce, glide and loss OK')

def test_tracking():
    for bad,why in [((100,60,0),'jump'),((10,60,-41),'height'),((10,-129,0),'outside'),((10,60,0,16),'rays'),((np.nan,60,0),'nonfinite')]:
        out,history=seq(b5([15,13])+[bad]+b5([14,16,16]),glide=True)
        assert not out and history[2]==(why,83),(why,history)
    out,h=seq(b5([16,14])+[(190,60,2)]*6,glide=True)
    assert not out and h[2][0]=='jump' and h[3][1]==69,(out,h)
    pre=m.Preview()
    for t,x,expected in [(100,5,5),(130,310,5),(130,310,5),(160,7,7),(190,400,7),(220,410,410)]:
        assert pre.point(t,[(x,200)])[1][0]==expected
    assert pre.point(250,()) is None
    print('Outliers, reacquisition and per-camera preview OK')

def test_app():
    # Exercise the same tick, note dispatch and diagnostics as a live window.
    a=m.App.__new__(m.App)
    a.fingers=[];a.goal=a.rec=None;a.watch=lambda:None;a.stage='play';a.noise=1.49
    a.glide=False;a.pair_log=[];a.hist=[];a.now3=None;a.logged=0;a.count=0
    notes=[];a.synth=SimpleNamespace(play=notes.append)
    with TemporaryDirectory() as root:
        log=Path(root)/'results.jsonl'
        with log.open('w', encoding='utf8') as a.log:
            for i,(x,y,h) in enumerate([(10,-145,-35)]+b5([16,12,7,2,1,0])*10):
                a.points=lambda:[(1000+i*33,np.array([x,y,h],float),2.,[120,90],[320,140])]
                a.tick()
                if i==0: assert not a.live()
            a.flush_pairs()
        events=[json.loads(l) for l in log.read_text(encoding='utf8').splitlines()]
        pairs=[p for d in events if d['kind']=='pairs_v3' for p in d['samples']]
        assert len(pairs)==61 and pairs[0][9]=='outside' and len(pairs[1])==12
        assert notes==[83]*10 and len([e for e in events if e['kind']=='tap'])==10
        print('App.tick through note dispatch and replay log OK')
if __name__=='__main__':
    test_contacts()
    test_tracking()
    test_app()
