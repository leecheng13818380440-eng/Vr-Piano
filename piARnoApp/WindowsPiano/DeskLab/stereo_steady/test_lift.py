"""V3.1 lift and attack tests, no device use."""
import numpy as np
import piano

def press(samples, step=33, noise=2.51):
    f=piano.Finger(noise)
    notes=[]
    for i,raw in enumerate(samples):
        x,h,gap=raw if isinstance(raw,tuple) else (138.,raw,2.)
        out=f.step((1000+step*i,np.array([x,45.,h],float),gap,None,None),False)
        if out: notes.append((i,out[0],f.path))
    return notes

def test_lift():
    # Single high or low glitches on a stationary hand.
    assert press([18,18,15,13,0,14,14])==[]
    assert press([20,20,19,0,18,18])==[]
    assert press([18,16,10,3,1,0,16,0,0,0])==[(3,72,'direct')]
    assert not press([0,0,1,2,6,1,3,0,1])
    assert not press([22,20,14,(138,3,9),14,13])
    assert not press([20,19,14,(138,3,16),10,15])
    assert not press([20,19,14,(158,3,1),10,15])
    assert not press([20,19,14,2,17],step=90)
    assert press([20,19,14,2,1])==[(3,72,'direct')]
    # Repeat at the same key with one high frame and a rising shoulder.
    for step in (20,33,50,66):
        notes=press([20,16,9,3,0,6.3,12.1,6.,0,0],step)
        assert [n for i,n,p in notes]==[72,72],notes
        assert len(press([20,16,9,3,0,6.3,(138,12.1,10),6.,0,0],step))==1
        assert len(press([20,16,9,3,0,6.3,(138,12.1,17),6.,0,0],step))==1
        assert len(press([20,16,9,3,0,6.3,(114,12.1,1),6.,0,0],step))==1
        assert len(press([20,16,9,3,0,0,14,0,0],step))==1
    # Modest release, then a real return to the table.
    assert len(press([20,16,9,2,1,0,7,10.5,10.6,7,2,1]))==2
    for n in (1.,1.49,2.51,3.,4.,6.):
        tap=piano.Tap(n)
        assert tap.down<tap.near<tap.up and tap.up-tap.down>=3.9
    print('V3.1 isolated spikes, single peak with shoulder, clean attack, light taps, stale/inconsistent observations OK')
if __name__=='__main__':test_lift()
