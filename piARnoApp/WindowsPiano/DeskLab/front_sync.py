"""Local-only landmark logs. Export paired numeric windows after a guided take."""
import bisect, collections, hashlib, json, math, os, time, urllib.request
from pathlib import Path
from open_server import URL

def windows(lines):
    primary=set()
    side=[]
    net=[]
    events=[]
    stage=0
    segment=0
    start=None
    for line in lines:
        a=line.split()
        if not a:continue
        tag=a[0]
        if tag=='TEST_BEGIN':start=int(a[1])
        if tag in ('PAUSE','RESUME','RESET','TEST_STEP'):
            segment+=1
            if tag=='TEST_STEP':stage=int(a[2])
        if tag=='FRONT' and len(a)==67:
            t=int(a[1])
            if a[2]=='0':primary.add(t)
            else:
                v=list(map(float,a[4:]))
                # Relative index extension in the auxiliary view, in palm widths.
                width=math.hypot((v[15]-v[51])*float(a[3]),v[16]-v[52])
                if width>.035:side.append((t,segment,(v[25]-v[16])/width))
        if tag=='NET' and stage in (2,3,4,5) and len(a)==14:
            net.append((int(a[1]),segment,stage,int(a[3]),list(map(float,a[4:9])),int(a[13])))
        if tag=='VISION' and a[4]=='DOWN' or tag=='PROBE' and int(a[5]):
            events.append(int(a[1]))
    if start is None:return []
    side.sort()
    history=collections.deque(maxlen=12)
    last=-1
    group=-1
    candidates=[]
    for t,g,phase,key,reach,count in net:
        if count==1 or t-last>180 or g!=group or t not in primary:
            history.clear()
            rest=reach[:]
            floor=0
        last,group=t,g
        if t not in primary:continue
        y=[]
        for j,r in enumerate(reach):
            delta=80*(rest[j]-r)
            rest[j]+=(r-rest[j])*(.48 if delta<0 else .015)
            y.append(max(-20,min(60,delta)))
        m=min(y)
        others=y[:1]+y[2:]
        x=[max(-2,min(2,z/20)) for z in (y[1],y[1]-sum(others)/4,y[1]-min(others),y[1]-floor)]+[1]
        if m<35:floor+=(.48 if m<floor else .07)*(max(-10,min(22,m))-floor)
        i=bisect.bisect_right(side,(t,math.inf))-1
        aux=side[i] if i>=0 and side[i][1]==g and t-side[i][0]<=160 else None
        history.appendleft((x,aux))
        if len(history)<12 or not aux or key<0:continue
        valid=[b for _,b in history if b]
        if len(valid)<8 or len(set(b[0] for b in valid))<2:continue
        candidates.append(dict(ms=t-start,stage=phase,key=key,gap=t-aux[0],
            x=[round(v,6) for row,_ in history for v in row],
            side=[round(b[2],4) if b else None for _,b in history],
            rule=any(abs(e-t)<=85 for e in events),segment=g))
    return candidates

def sync(path):
    raw=path.read_bytes()
    if b'\nFRONT_BEGIN 1' not in raw or b'\nFRONT_END ' not in raw:return False
    rows=windows(raw.decode('utf8','replace').splitlines())
    payload=json.dumps(dict(id=hashlib.sha256(raw).hexdigest()[:20],frames=rows),allow_nan=False).encode()
    req=urllib.request.Request(URL+'front',data=payload,headers={'Origin':URL.rstrip('/'),'X-Center':'1'})
    with urllib.request.urlopen(req,timeout=60) as response:
        result=json.load(response)
    path.with_suffix('.front.json').write_text(json.dumps(result))
    return True

def locate(root,path=None):
    body=None
    if path:
        raw=path.read_bytes()
        fields=list(map(float,raw.split()))
        if len(fields)!=8:return
        body=json.dumps(dict(id=hashlib.sha256(path.name.encode()+raw).hexdigest()[:20],
                             view=int(fields[0]),error=fields[1],x=fields[2:])).encode()
    req=urllib.request.Request(URL+'position',data=body,headers={'Origin':URL.rstrip('/'),'X-Center':'1'})
    with urllib.request.urlopen(req,timeout=8) as r:model=json.load(r)
    weights=model['weights']
    if len(weights)!=6 or not all(math.isfinite(x) and abs(x)<100 for x in weights):raise ValueError('position model')
    temp=root/'position.tmp'
    dest=root/'position.txt'
    content=' '.join(map(str,weights))
    if not dest.exists() or dest.read_bytes()!=content.encode('ascii'):
        temp.write_text(content,encoding='ascii')
        temp.replace(dest)
    if path:path.rename(path.with_suffix('.sent'))

_seen={}
def sync_vision(root):
    path=root.parent/'VisionLab'/'vision-pending.json'
    if not path.is_file():return
    try:
        from vision_report import send
        send(path)
        if path.exists():path.replace(path.with_name('vision-sent.json'))
        (root/'vision-sync-status.txt').write_text('OK',encoding='utf8')
    except Exception as e:
        (root/'vision-sync-status.txt').write_text(str(e),encoding='utf8')

def watch(root):
    for path in root.glob('tip-*.label'):
        try:locate(root,path)
        except Exception as e:
            (root/'front-sync-status.txt').write_text(str(e),encoding='utf8')
            break
    # Retry completed, explicitly opted-in sessions if the tunnel reconnects.
    for path in sorted(root.glob('taps-*.log'),key=lambda f:f.stat().st_mtime,reverse=True)[:30]:
        if path.with_suffix('.front.json').exists() and path.with_suffix('.air.json').exists():continue
        if time.time()-path.stat().st_mtime>86400:continue
        try:
            stamp=path.stat().st_mtime_ns
            if _seen.get(path)==stamp:continue
            if not path.with_suffix('.air.json').exists():
                from air_report import report,send
                raw=path.read_bytes()
                if b'\nFRONT_END ' in raw and b'\nFRONT_BEGIN 1' in raw and b'\nAIM ' in raw:
                    data=report(raw)
                    if data:
                        send(URL,data)
                        path.with_suffix('.air.json').write_text(json.dumps(data))
            if path.with_suffix('.front.json').exists() or not sync(path):_seen[path]=stamp
        except Exception as e:(root/'front-sync-status.txt').write_text(str(e),encoding='utf8')

def keep_link():
    # Never replace a tunnel opened by another client.
    import socket,subprocess
    proc=getattr(keep_link,'proc',None)
    if proc and proc.poll() is None:return
    try:
        with socket.create_connection(('127.0.0.1',18766),timeout=1):return
    except OSError:pass
    keep_link.proc=subprocess.Popen(['ssh.exe','-N','-T','-o','BatchMode=yes',
        '-o','ConnectTimeout=30','-o','ExitOnForwardFailure=yes','-o','ServerAliveInterval=30',
        '-o','ServerAliveCountMax=8','-L','127.0.0.1:18766:127.0.0.1:18766','geist-windows'],
        creationflags=subprocess.CREATE_NO_WINDOW,stdin=subprocess.DEVNULL)

if __name__=='__main__':
    import sys,subprocess
    root=Path('D:/piARnoBuild/DeskHands')
    if '--watch-pid' in sys.argv:
        import ctypes
        kernel=ctypes.WinDLL('kernel32',use_last_error=True)
        kernel.OpenProcess.restype=ctypes.c_void_p
        handle=kernel.OpenProcess(0x100000,False,int(sys.argv[sys.argv.index('--watch-pid')+1]))
        if not handle:sys.exit(1)
        handle=ctypes.c_void_p(handle)
        while kernel.WaitForSingleObject(handle,0)==258:
            keep_link()
            sync_vision(root)
            watch(root)
            try:locate(root)
            except Exception as e:(root/'front-sync-status.txt').write_text(str(e),encoding='utf8')
            if kernel.WaitForSingleObject(handle,12000)!=258:break
        kernel.CloseHandle(handle)
    if '--launch' in sys.argv:
        import ctypes
        kernel=ctypes.WinDLL('kernel32',use_last_error=True)
        kernel.CreateMutexW.restype=ctypes.c_void_p
        mutex=kernel.CreateMutexW(None,False,'piARnoFrontCapture')
        if ctypes.get_last_error()==183:sys.exit()
        from open_server import open_center,connected
        try:
            if '--reuse-center' not in sys.argv or not connected():open_center()
        except Exception as e:(root/'front-sync-status.txt').write_text(str(e),encoding='utf8')
        try:locate(root)
        except Exception as e:(root/'front-sync-status.txt').write_text(str(e),encoding='utf8')
        proc=subprocess.Popen([root.parent/'PianoTable.exe','--desk-sim','--desk-front','--desk-trace'],cwd=root.parent)
        next_check=time.monotonic()+30
        while proc.poll() is None:
            watch(root)
            if time.monotonic()>=next_check:
                keep_link()
                sync_vision(root)
                try:locate(root)
                except Exception as e:(root/'front-sync-status.txt').write_text(str(e),encoding='utf8')
                next_check=time.monotonic()+30
            time.sleep(3)
    watch(root)
