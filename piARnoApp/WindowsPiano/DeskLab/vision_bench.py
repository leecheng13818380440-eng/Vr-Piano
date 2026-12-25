"""OpenVINO landmark-only timing and optional in-memory paired ROI comparison."""
import argparse, json, time, threading, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np
import openvino as ov

def compile_net(core, root, device, rtm):
    model=core.read_model(root/('rtm.onnx' if rtm else 'hand_landmarks_detector.tflite'))
    if rtm:model.reshape([1,3,256,256])
    opts={'PERFORMANCE_HINT':'THROUGHPUT','NUM_STREAMS':'2'}
    if device=='CPU':opts['INFERENCE_NUM_THREADS']=4
    return core.compile_model(model,device,opts)

def bench(net):
    barrier=threading.Barrier(2,timeout=30)
    def run(seed):
        req=net.create_infer_request()
        x=np.random.default_rng(seed).random(net.input().shape,dtype=np.float32)
        for _ in range(4):req.infer([x])
        barrier.wait()
        start=time.perf_counter()
        ts=[start]
        while ts[-1]-start<4:
            req.infer([x])
            ts.append(time.perf_counter())
        return (len(ts)-1)/(ts[-1]-start),list(np.diff(ts)*1000)
    with ThreadPoolExecutor(2) as pool:
        a,b=pool.map(run,[0,1])
    return [round(float(x),2) for x in [a[0],b[0],*np.percentile(a[1]+b[1],[50,95])]]

def main():
    p=argparse.ArgumentParser()
    p.add_argument('root',type=Path)
    p.add_argument('--live',type=int,default=0,help='launch desk app and sample for this many seconds')
    p.add_argument('--device',default='CPU')
    args=p.parse_args()
    import os
    args.root=args.root.resolve()
    os.chdir(args.root)
    core=ov.Core()
    if args.live:return live(core,args)
    out={}
    for dev in core.available_devices:
        print(dev,core.get_property(dev,'FULL_DEVICE_NAME'),flush=True)
        for rtm in (False,True):
            name=('rtm_' if rtm else 'mp_')+dev
            try:
                out[name]=bench(compile_net(core,args.root,dev,rtm))
                print(name,out[name],flush=True)
                (args.root/'timings.json').write_text(json.dumps(out))
            except Exception as e:print(name,str(e)[:350],flush=True)

def compare(net,frame,pts):
    import cv2
    xy=pts[:,:2]*[640,360]
    low=xy.min(0);high=xy.max(0)
    size=max(high-low)*1.25
    if not 30<size<1100:return None
    origin=(low+high-size)/2
    transform=np.column_stack((np.eye(2),-origin))*256/size
    rgb=cv2.warpAffine(frame,transform,(256,256))[:,:,2::-1]
    x=(rgb.astype(np.float32)-[123.675,116.28,103.53])/[58.395,57.12,57.375]
    x=np.ascontiguousarray(x.transpose(2,0,1)[None],dtype=np.float32)
    start=time.perf_counter()
    result=net([x])
    ms=(time.perf_counter()-start)*1000
    sim=[result[net.output(j)][0,8] for j in (0,1)]
    tip=np.array([v.argmax() for v in sim])*size/512+origin
    return [round(float(v),3) for v in (ms,np.linalg.norm(tip-xy[8]),min(v.max() for v in sim))]

def live(core,args):
    import mmap,os,subprocess,struct,uuid
    net=compile_net(core,args.root,args.device,True)
    name='Local\\piARno_'+uuid.uuid4().hex
    maps=[mmap.mmap(-1,272+640*360*4,tagname=name+str(i)) for i in range(2)]
    root=args.root.resolve().parent
    if not (root/'PianoTable.exe').exists():raise FileNotFoundError('PianoTable.exe')
    proc=subprocess.Popen([root/'PianoTable.exe','--desk-sim','--desk-front','--desk-trace'],
                          cwd=root,env=dict(os.environ,PIARNO_PROBE=name))
    print('PID',proc.pid,flush=True)
    import shutil
    python=shutil.which('python.exe')
    if python and Path(python).resolve()!=Path(sys.executable).resolve():
        subprocess.Popen([python,Path(__file__).resolve().with_name('front_sync.py'),'--watch-pid',str(proc.pid)],
                         creationflags=subprocess.CREATE_NO_WINDOW)
    for m in maps:struct.pack_into('i',m,4,1)
    seen=[0,0]
    end=time.monotonic()+args.live
    try:
        with (args.root/f'paired-{proc.pid}.jsonl').open('w') as f:
            while proc.poll() is None and time.monotonic()<end:
                for i,m in enumerate(maps):
                    seq=m[:4]
                    if seq[0]&1 or seq==seen[i] or seq==bytes(4):continue
                    buf=m[:]
                    if seq!=m[:4]:continue
                    seen[i]=seq
                    pts=np.frombuffer(buf,'<f4',63,16).reshape(21,3)
                    image=np.frombuffer(buf,np.uint8,offset=272).reshape(360,640,4)
                    sample=compare(net,image,pts)
                    if sample:
                        print(json.dumps([struct.unpack_from('q',buf,8)[0],i,*sample]),file=f,flush=True)
                time.sleep(.025)
    finally:
        for m in maps:
            struct.pack_into('i',m,4,0)
            m[8:]=bytes(len(m)-8)
            m.close()

if __name__=='__main__':main()
