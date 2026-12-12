"""Extract a short noncommercial study from the official FürElise visualizer.
Point at a local copy of data/100/motion.json and assets/mano_faces.json.
Only derived piano-relative landmarks and key events are exported.
"""
import argparse
from collections import Counter
import heapq
import json
import numpy as np

def landmarks(vertices, faces):
    # Surface distances averaged over several poses, independent of finger crossings.
    edges = Counter(tuple(sorted(pair)) for a,b,c in faces for pair in ((a,b),(b,c),(c,a)))
    wrist = sorted({i for e,n in edges.items() if n==1 for i in e})
    assert len(wrist)==16
    graph=[[] for _ in vertices[0]]
    for a,b in edges:
        cost=np.linalg.norm(vertices[::12,a]-vertices[::12,b],axis=1).mean()
        graph[a].append((b,cost))
        graph[b].append((a,cost))
    def distance(src):
        dist=np.full(len(graph),np.inf)
        dist[src]=0
        q=[(0,src)]
        while q:
            d,i=heapq.heappop(q)
            if d>dist[i]: continue
            for j,c in graph[i]:
                if d+c<dist[j]:
                    dist[j]=d+c
                    heapq.heappush(q,(dist[j],j))
        return dist
    out=np.zeros((len(vertices),26,3))
    out[:,1]=vertices[:,wrist].mean(1)
    # Landmark seeds on this sample's fingertips. Estimate bone centres from
    # neighbourhoods in surface space instead of using a single skin vertex.
    distances=np.stack([distance(i) for i in (745,317,444,556,673)])
    for f,d in enumerate(distances):
        tip=5+5*f
        radii=((.009,.030,.056,.085),(.008,.024,.048,.083),
               (.008,.026,.054,.091),(.008,.025,.050,.084),(.007,.022,.042,.071))[f]
        for j,r in enumerate(radii):
            w=np.exp(-.5*((d-r)/.005)**2)*(distances.argmin(0)==f)
            assert w.sum()>.01
            out[:,tip-j]=np.einsum('nvc,v->nc',vertices,w/w.sum())
        if f: out[:,tip-4]=.72*out[:,1]+.28*out[:,tip-3]
    out[:,0]=.46*out[:,1]+.54*out[:,[7,12,17,22]].mean(1)
    return out

def extract(source,topology,dest):
    verts=[]; keys=[]
    with open(source) as stream:
        for i,line in enumerate(stream):
            if i<1430: continue
            if i>=1790: break
            frame=json.loads(line)
            verts.append([frame['left_vertices'],frame['right_vertices']])
            keys.append([j+21 for j,v in enumerate(frame['pressed_keys']) if float(v)>0])
    assert len(verts)==360
    with open(topology) as stream:
        faces=json.load(stream)
    v=np.asarray(verts,dtype=float)
    points=np.stack([landmarks(v[:,i],faces[name+'_faces']) for i,name in enumerate(('left','right'))],axis=1)
    # Sample keyboard C4 and C5 white-key centres 0.556371 and 0.7218645 m.
    # Map the 155 mm deck to a nominal 136 mm deck, leaving wrists uncompressed.
    p=points[:,:,:,[1,2,0]].copy()
    p[:,:,:,0]=(p[:,:,:,0]-.556371)*(.0236*7/.1654935)
    p[:,:,:,1]+=.000823
    z=p[:,:,:,2]-.069981
    p[:,:,:,2]=z-np.clip(z/ .0775,-1,1)*.0095
    p[1:-1]=.2*p[:-2]+.6*p[1:-1]+.2*p[2:]
    # Keep the centre of each fingertip above the key surface.
    p[:,:,5::5,1]=np.maximum(p[:,:,5::5,1],.005)
    assert np.isfinite(p).all() and abs(p).max()<1
    assert all(all(28<=n<=100 for n in chord) for chord in keys)
    with open(dest,'w',encoding='ascii',newline='\n') as stream:
        print('FE1 360',file=stream)
        for pose,chord in zip(p,keys):
            print(len(chord),*chord,*np.rint(pose.flatten()*10000).astype(int),file=stream)
    print('wrist x range (m)',p[:,:,1,0].min(0),p[:,:,1,0].max(0))
    print('bone lengths mm')
    for f in range(5):
        a=np.linalg.norm(np.diff(p[:,:,2+5*f:6+5*f],axis=2),axis=3)*1000
        print(f+1,a.min().round(2),a.mean((0,1)).round(2),a.max().round(2))
    for i in range(0,len(p),30): print(i, np.round(p[i,:,1]*1000).astype(int).tolist(),keys[i])

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    for name in ('source','topology','dest'): parser.add_argument(name)
    extract(**vars(parser.parse_args()))
