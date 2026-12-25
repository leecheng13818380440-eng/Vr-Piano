"""Local training supervisor. Never installs a checkpoint into the live player."""
import os, json, sys, time, hashlib, threading, subprocess, urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from lab import ASSETS, DATA, ROOT, HERE, works, HELD, pack

HOME = DATA/'TrainingCenter'
HOST = '127.0.0.1:18765'
URL = 'http://'+HOST
lock = threading.RLock()
cancel = threading.Event()
active = False
current = None

def save(path, obj):
    tmp = path.with_suffix('.new')
    tmp.write_bytes(pack(obj))
    tmp.replace(path)

def load(path, default=None):
    return json.loads(path.read_bytes()) if path.exists() else default

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def best():
    return load(HOME/'best.json',dict(path=str(DATA/'tapnet-v2.txt'),id='V2',score=None))

def record(d, line):
    tag,*v=line.split()
    if tag=='prior':
        d['prior']=float(v[0])
        d['phase']='training'
    elif tag=='epoch':
        n,rows,loss,score,cut,cap,desk,top=v
        d['epochs'].append([int(n),float(loss),float(score),float(cut),float(cap),float(desk)])
        d.update(rows=int(rows),top=int(top))
    elif tag in ('early','stopped'):
        d['reason']=tag
    elif tag=='testing':
        d['phase']='testing'
    elif tag=='metric':
        d['tests'].setdefault(v[0],{})[v[1]]=list(map(float,v[2:]))
    elif tag=='finished':
        d['checked']=int(v[0])

def promote(d, folder):
    if not d.get('top') or d.get('checked')!=d['top'] or len(d['tests'])!=4 or any(len(t)!=4 for t in d['tests'].values()):
        raise ValueError('Incomplete validation')
    row=d['epochs'][d['top']-1]
    path=folder/f"epoch-{d['top']}.txt"
    d.update(score=row[2],path=str(path),sha=digest(path),promoted=False)
    if d['score']>d['prior'] and d['reason']!='stopped':
        save(HOME/'best.json',{k:d[k] for k in ('id','score','path','sha','top')})
        d['promoted']=True

def run_one(index,total,limit):
    global current
    seed=time.time_ns()%1000000
    ident=time.strftime('%Y%m%d-%H%M%S')+f'-{seed:06}'
    folder=HOME/ident
    folder.mkdir()
    d=dict(id=ident,seed=seed,start=time.time(),index=index,total=total,limit=limit,
           phase='preparing',reason='limit',epochs=[],tests={},top=0)
    with lock:
        current=d
        save(folder/'run.json',d)
    try:
        prev=best()
        if 'sha' in prev and digest(Path(prev['path']))!=prev['sha']:
            raise ValueError('Stored model checksum mismatch')
        args=[ROOT/'center.exe',ROOT/'DeskHands/tapnet-v1.txt',folder,prev['path'],str(seed),str(limit),'8']
        manifest=''.join(f'{k} {n} {int(k in HELD)}\n' for k,(_,n,_) in works.items())
        with (folder/'source.txt').open('w') as f:
            f.write(manifest)
        with (folder/'source.txt').open() as src, (folder/'training.log').open('w',encoding='utf8') as log:
            with subprocess.Popen(args,cwd=ASSETS,stdin=src,stdout=subprocess.PIPE,stderr=log,
                                  text=True,encoding='ascii',creationflags=subprocess.CREATE_NO_WINDOW|subprocess.BELOW_NORMAL_PRIORITY_CLASS) as proc:
                for line in proc.stdout:
                    log.write(line)
                    log.flush()
                    if line.startswith('geometry '):
                        continue
                    with lock:
                        record(d,line)
                        save(folder/'run.json',d)
                if proc.wait():
                    raise RuntimeError(f'Trainer exit {proc.returncode}')
        with lock:
            if cancel.is_set():
                d['reason']='stopped'
            promote(d,folder)
            d.update(phase='done',end=time.time())
    except Exception as e:
        with lock:
            d.update(phase='error',error=str(e),end=time.time())
        cancel.set()
    finally:
        with lock:
            save(folder/'run.json',d)

def batch(count,limit):
    global active
    try:
        for i in range(count):
            if cancel.is_set():
                break
            run_one(i+1,count,limit)
    finally:
        with lock:
            active=False

def start(count=1,limit=100):
    global active
    with lock:
        if active or count not in (1,3,10,50) or limit not in (12,50,100):
            return False
        active=True
        cancel.clear()
        threading.Thread(target=batch,args=(count,limit)).start()
        return True

def snapshot():
    with lock:
        files=sorted(HOME.glob('*/run.json'),reverse=True)[:25]
        runs=[load(p) for p in files]
        for d in runs:
            if d['phase'] not in ('done','error') and not (active and current and d['id']==current['id']):
                d['phase']='interrupted'
        return pack(dict(active=active,stopping=active and cancel.is_set(),best=best(),runs=runs))

class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def send(self,body,kind='application/json'):
        self.send_response(200)
        self.send_header('Content-Type',kind+'; charset=utf-8')
        self.send_header('Cache-Control','no-store')
        self.send_header('Content-Length',str(len(body)))
        self.end_headers()
        self.wfile.write(body)
    def do_GET(self):
        if self.headers.get('Host')!=HOST:return self.send_error(403)
        if self.path=='/':return self.send((HERE/'center.html').read_bytes(),'text/html')
        if self.path=='/state':return self.send(snapshot())
        self.send_error(404)
    def do_POST(self):
        if self.headers.get('Host')!=HOST or self.headers.get('Origin')!=URL or self.headers.get('X-Center')!='1':
            return self.send_error(403)
        if self.path=='/stop':
            with lock:
                if active:
                    cancel.set()
                    if current:(HOME/current['id']/'stop').touch()
            return self.send(b'{}')
        if self.path=='/start':
            try:
                n=int(self.headers['Content-Length'])
                if not 0<n<=128:raise ValueError()
                cfg=json.loads(self.rfile.read(n))
                ok=start(int(cfg['count']),int(cfg['limit']))
            except (KeyError,ValueError,TypeError):
                return self.send_error(400)
            return self.send(pack({'ok':ok}))
        self.send_error(404)

if __name__=='__main__':
    HOME.mkdir(parents=True,exist_ok=True)
    if not (ROOT/'center.exe').exists():
        subprocess.run(['cmd.exe','/c','build_center.cmd'],cwd=HERE,check=True,
                       env=dict(os.environ,OUT=str(ROOT)),creationflags=subprocess.CREATE_NO_WINDOW)
    ThreadingHTTPServer.allow_reuse_address=False
    try:
        server=ThreadingHTTPServer(('127.0.0.1',18765),Handler)
    except OSError:
        if 'runs' not in json.load(urllib.request.urlopen(URL+'/state',timeout=3)):raise
        server=None
    if server and '--run' in sys.argv:start()
    if '--serve' not in sys.argv:
        edge=Path(os.environ['ProgramFiles(x86)'])/'Microsoft/Edge/Application/msedge.exe'
        if edge.exists():subprocess.Popen([str(edge),'--app='+URL,'--start-maximized'])
        else:os.startfile(URL)
    if server:server.serve_forever()
