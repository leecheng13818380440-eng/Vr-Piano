"""Bake a piano-relative surface clip from the same sample as ExtractLeap.py.
Usage: python MidiTests/BakeSurface.py motion.json mano_faces.json output.skin
"""
import json, sys
from pathlib import Path
import numpy as np

def bake(v, faces):
    # Split each triangle at its centroid and flip interior edges (sqrt(3)
    # refinement). Smooth the old corners, keeping the wrist boundary.
    neighbors=[set() for _ in range(v.shape[1])]
    sides={}
    for i,(a,b,c) in enumerate(faces):
        for j,k in ((a,b),(b,c),(c,a)):
            neighbors[j].add(k)
            neighbors[k].add(j)
            sides[j,k]=v.shape[1]+i
    triangles=[]
    rim={}
    for (a,b),c in sides.items():
        if (b,a) in sides:
            triangles.append((a,sides[b,a],c))
        else:
            triangles.append((a,b,c))
            rim[a]=b
    points=np.concatenate((v,v[:,faces].mean(2)),axis=1)
    for i,adj in enumerate(neighbors):
        weight=.18 if i in rim else (4-2*np.cos(2*np.pi/len(adj)))/9
        points[:,i]+=weight*(v[:,sorted(adj)].mean(1)-v[:,i])
    # Extend the wrist in its own plane normal, away from the palm.
    edge=[min(rim)]
    for _ in range(15): edge.append(rim[edge[-1]])
    assert len(rim)==16 and rim[edge[-1]]==edge[0]
    ring=points[:,edge]
    center=ring.mean(1,keepdims=True)
    radial=ring-center
    axis=np.cross(radial,np.roll(radial,-1,axis=1)).sum(1,keepdims=True)
    axis/=np.linalg.norm(axis,axis=-1,keepdims=True)
    axis*=np.sign(((center-v.mean(1,keepdims=True))*axis).sum(2,keepdims=True))
    for dist,scale in ((.012,1.01),(.035,1.04),(.080,1.13),(.115,1.17)):
        new=list(range(points.shape[1],points.shape[1]+16))
        for j in range(16):
            triangles.extend([(edge[j],edge[j-1],new[j]),(edge[j-1],new[j-1],new[j])])
        points=np.concatenate((points,center+axis*dist+scale*radial),axis=1)
        edge=new
    return points,np.array(triangles,dtype='<u2')

def main(src,top,dest):
    frames=[]
    with open(src) as f:
        for i,line in enumerate(f):
            if i<1430: continue
            if i>=1790: break
            row=json.loads(line)
            frames.append([row['left_vertices'],row['right_vertices']])
    v=np.asarray(frames,dtype=float)[:,:,:,[1,2,0]]
    v[:,:,:,0]=(v[:,:,:,0]-.556371)*(.0236*7/.1654935)
    v[:,:,:,1]+=.000823
    z=v[:,:,:,2]-.069981
    v[:,:,:,2]=z-np.clip(z/.0775,-1,1)*.0095
    v[1:-1]=.2*v[:-2]+.6*v[1:-1]+.2*v[2:]
    source=json.loads(Path(top).read_text())
    with open(dest,'wb') as out:
        out.write(b'SKN1')
        for h,key in enumerate(('left_faces','right_faces')):
            p,t=bake(v[:,h],np.asarray(source[key]))
            # Replace the source key travel below the white key plane with
            # shallow compression at contact. Never clip an entire fingertip.
            y=p[:,:,1]
            y[:]=.0004+np.logaddexp(0,(y-.001)/.002)*.002
            assert p.shape==(360,2380,3) and t.shape==(4742,3)
            assert np.isfinite(p).all() and abs(p).max()<1
            out.write(t.tobytes())
            out.write(np.rint(p*10000).astype('<i2').tobytes())

if __name__=='__main__': main(*sys.argv[1:])
