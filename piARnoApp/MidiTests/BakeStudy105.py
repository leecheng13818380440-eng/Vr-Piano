"""Build optional FürElise #105 from local files without unpickling downloads."""
import hashlib
import json
from pathlib import Path
import sys
import numpy as np
from ExtractLeap import landmarks
from BakeSurface import bake
from Contacts import assign

folder = Path(sys.argv[1])
# Offsets below are specific to this release. Reject changed input layouts.
for name, expected in [
    ('motion105.bin','3a48753254a24d3cb43b32c8a6f991af19a181ca637dc1e74ca2625e6fadad9a'),
    ('keys105.bin','796fe7db05758618bbd13cab335f49877678b3ed92f516490fb593545a0cbe2a'),
    ('81faces.json','953502ad30fb7cff20177b29b4bf6e7997f46f98573648bf1fab15c6768ba4c3'),
]:
    digest = hashlib.sha256()
    with (folder/name).open('rb') as source:
        for block in iter(lambda: source.read(1024*1024), b''):
            digest.update(block)
    if digest.hexdigest()!=expected:
        raise ValueError('Unexpected source file: '+name)

# The final keyboard sample has no matching pose. Use only complete phrases.
clips = [(0,465),(465,701),(2245,2495)]
idx = np.concatenate([np.arange(a,b) for a,b in clips])
N = len(idx)
keys = np.memmap(folder/'keys105.bin','<f4','r',offset=148,shape=(28340,88))[idx]
assert np.isin(keys,[0,1]).all()
for a,b in clips:
    assert not keys[idx==a].any() and not keys[idx==b-1].any()
faces = json.loads((folder/'81faces.json').read_text())
poses = np.empty((N,2,26,3))
dest = folder/'assets/study105.bin'
dest.parent.mkdir(exist_ok=True)
with dest.with_suffix('.tmp').open('wb') as out:
    out.seek(4+N*400)
    for side,offset in enumerate([13603226,291779182]):
        raw = np.memmap(folder/'motion105.bin','<f4','r',offset=offset,shape=(28339,778,3))[idx]
        topology = faces[['left_faces','right_faces'][side]]
        v = raw[:,:,[1,2,0]].copy()
        v[:,:,0] = (v[:,:,0]-.556371)*(.0236*7/.1654935)
        v[:,:,1] += .000823
        z = v[:,:,2]-.069981
        v[:,:,2] = z-np.clip(z/.0775,-1,1)*.0095
        for a,b in clips:
            u=v[np.searchsorted(idx,a):np.searchsorted(idx,b)]
            u[1:-1] = .2*u[:-2]+.6*u[1:-1]+.2*u[2:]
        poses[:,side] = landmarks(v,topology)
        for start in range(0,N,384):
            p,t = bake(v[start:start+384],np.asarray(topology))
            y = p[:,:,1]
            y[:] = .0004+np.logaddexp(0,(y-.001)/.002)*.002
            assert p.shape[1:]==(2380,3) and t.shape==(4742,3)
            assert np.isfinite(p).all() and abs(p).max()<1
            if not start:
                out.write(t.tobytes())
            out.write(np.rint(p*10000).astype('<i2').tobytes())
        print('Surface',side,flush=True)
    chords = [set(np.flatnonzero(k)+21) for k in keys]
    tips = poses[:,:,5::5].reshape(N,10,3)*1000
    events = assign(chords,tips,hide_uncertain=True)
    assert len(events)==185
    digits = np.zeros((N,88),dtype='u1')
    for i,k,f in events:
        while i<N and keys[i,k-21]:
            digits[i,k-21] = f+1
            i += 1
    assert np.array_equal(digits>0,keys)
    out.seek(0)
    out.write(b'S105')
    for pose,row in zip(poses,digits):
        out.write(np.rint(pose*10000).astype('<i2').tobytes())
        out.write(row.tobytes())
dest.with_suffix('.tmp').replace(dest)
print(dest,N,len(events),dest.stat().st_size)
