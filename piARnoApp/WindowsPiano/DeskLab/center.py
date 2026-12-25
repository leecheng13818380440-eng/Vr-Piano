"""Local training supervisor. Never installs a checkpoint into the live player."""
import os, json, sys, time, hashlib, threading, subprocess, urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import random, uuid
SERVER='--v3' in sys.argv
if SERVER:
    import front_review as review, front_position as position
    HERE=ROOT=Path(__file__).resolve().parent
    DATA=ROOT/'LabData'
    ASSETS=ROOT/'assets'
    def pack(obj):
        return json.dumps(obj,ensure_ascii=False,separators=(',',':')).encode()
else:
    from lab import ASSETS, DATA, ROOT, HERE, works, HELD, pack

HOME = DATA/('TrainingCenterV3' if SERVER else 'TrainingCenter')
FRONT=HOME/'front'
PORT=18766 if SERVER else 18765
HOST = f'127.0.0.1:{PORT}'
URL = 'http://'+HOST
lock = threading.RLock()
cancel = threading.Event()
active = False
running = {}
summary = {}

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
    if tag=='review':
        d.update(reviewed=int(v[0]),hard=int(v[1]))
    elif tag=='prior':
        d['prior']=float(v[0])
        d['baseline']=v[2] if len(v)>2 else 'V2'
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

def promote(d, folder, commit=True):
    if not d.get('top') or d.get('checked')!=d['top'] or len(d['tests'])!=4 or any(len(t)!=4 for t in d['tests'].values()):
        raise ValueError('Incomplete validation')
    row=d['epochs'][d['top']-1]
    path=folder/f"epoch-{d['top']}.txt"
    d.update(score=row[2],path=str(path),sha=digest(path),promoted=False)
    if commit and d['score']>d['prior'] and d['reason']!='stopped':
        save(HOME/'best.json',{k:d[k] for k in ('id','score','path','sha','top')})
        d['promoted']=True

def run_one(index,total,limit,seed,threads,group,baseline,labels):
    if cancel.is_set():return None
    ident=time.strftime('%Y%m%d-%H%M%S')+f'-{group}-{index:02}'
    folder=HOME/ident
    folder.mkdir()
    d=dict(id=ident,seed=seed,threads=threads,group=group,start=time.time(),index=index,total=total,limit=limit,
           phase='preparing',reason='limit',epochs=[],tests={},top=0)
    with lock:
        if cancel.is_set():return None
        running[ident]=d
        save(folder/'run.json',d)
    try:
        prev=baseline or best()
        if 'sha' in prev and digest(Path(prev['path']))!=prev['sha']:
            raise ValueError('Stored model checksum mismatch')
        args=[ROOT/'center.exe',ROOT/'DeskHands/tapnet-v1.txt',folder,prev['path'],str(seed),str(limit),'8']
        env=dict(os.environ, PIARNO_THREADS=str(threads))
        env.pop('PIARNO_REVIEW',None)
        if labels:
            snapshot_file=folder/'review.txt'
            snapshot_file.write_text(str(len(labels))+'\n'+'\n'.join(labels)+'\n',encoding='ascii')
            env['PIARNO_REVIEW']=str(snapshot_file)
        if SERVER:
            args.append('--v3')
            manifest=''.join(f'{k} {n} {h}\n' for k,n,h in json.loads((ROOT/'manifest.json').read_bytes()))
        else:
            manifest=''.join(f'{k} {n} {int(k in HELD)}\n' for k,(_,n,_) in works.items())
        with (folder/'source.txt').open('w') as f:
            f.write(manifest)
        with (folder/'source.txt').open() as src, (folder/'training.log').open('w',encoding='utf8') as log:
            with subprocess.Popen(args,cwd=ASSETS,stdin=src,stdout=subprocess.PIPE,stderr=log,
                                  env=env,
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
            promote(d,folder,commit=not SERVER)
            d.update(phase='done',end=time.time())
    except Exception as e:
        with lock:
            d.update(phase='error',error=str(e),end=time.time())
        cancel.set()
    finally:
        with lock:
            running.pop(ident,None)
            save(folder/'run.json',d)
            summary['completed']+=int(d['phase']=='done')
    return d

def select_batch(results, baseline):
    if cancel.is_set() or not results or any(not d or d['phase']!='done' for d in results):
        return
    winner=max(results,key=lambda d:(d['score'],-d['index']))
    if any(d['prior']!=winner['prior'] for d in results) or best()!=baseline:
        raise ValueError('Training baseline changed')
    if digest(Path(winner['path']))!=winner['sha']:
        raise ValueError('Checkpoint changed')
    promote(winner,HOME/winner['id'])
    save(HOME/winner['id']/'run.json',winner)
    summary.update(winner=winner['id'],promoted=winner['promoted'])

def batch(count,limit):
    global active
    try:
        baseline=best() if SERVER else None
        budget=min(os.cpu_count() or 1,24) if SERVER else 1
        jobs=min(count,budget)
        seeds=random.SystemRandom().sample(range(1000000),count)
        group=uuid.uuid4().hex[:10]
        with lock:
            labels=review.training_rows(FRONT) if SERVER else []
            summary.update(reviewed=len(labels),group=group,total=count,completed=0,jobs=jobs,budget=budget,start=time.time())
        with ThreadPoolExecutor(max_workers=jobs) as pool:
            futures=[pool.submit(run_one,i+1,count,limit,seed,
                                 budget//jobs+int(i%jobs<budget%jobs),group,baseline,labels)
                     for i,seed in enumerate(seeds)]
            results=[f.result() for f in futures]
        with lock:
            if SERVER:select_batch(results,baseline)
            summary['stopped']=cancel.is_set()
    except Exception as e:
        with lock:summary['error']=str(e)
    finally:
        with lock:
            summary['end']=time.time()
            active=False
            save(HOME/'batch.json',summary)

def start(count=1,limit=100):
    global active
    with lock:
        if active or count not in (1,3,10,50) or limit not in (12,50,100):
            return False
        summary.clear()
        active=True
        cancel.clear()
        threading.Thread(target=batch,args=(count,limit)).start()
        return True

def vision_result(data):
    import re,math
    def check(ok):
        if not ok:raise ValueError('invalid vision metrics')
    def number(x):return type(x) in (float,int) and 0<=x<=1e8 and math.isfinite(x)
    check(isinstance(data,dict) and set(data)=={'id','runs','timing'})
    check(re.fullmatch('[0-9a-f]{16}',data['id']))
    check(isinstance(data['timing'],dict))
    for name,values in data['timing'].items():
        check(re.fullmatch(r'(mp|rtm)_(CPU|GPU\.[0-9])',name))
        check(type(values)==list and len(values)==4 and all(map(number,values)))
    check(isinstance(data['runs'],dict) and 0<len(data['runs'])<=30)
    picks={}
    for name,row in data['runs'].items():
        check(re.fullmatch('[1-9][0-9]?',name))
        check(type(row)==list and len(row)==6 and all(map(number,row[:3])) and row[0]>=row[1]>=row[2])
        for v in row[3:]:
            check(type(v)==list and len(v)==10 and all(number(x) or (x is None and i in (1,2,7,8)) for i,x in enumerate(v)))
        base=row[3]
        # Pareto gate on missed transitions and response tails. Never install weights.
        eligible=[0]
        for i in range(1,3 if row[1] else 2):
            v=row[3+i]
            if all(v[j] is not None and base[j] is not None and v[j]<=base[j] for j in (1,3,4,6,8)):
                eligible.append(i)
        picks[name]=min(eligible,key=lambda i:tuple(row[i+3][j] for j in (4,6,3,1,8)))
    result=dict(data,picks=picks)
    with lock:
        folder=HOME/'vision'
        folder.mkdir(parents=True,exist_ok=True)
        save(folder/(data['id']+'.json'),result)
        save(HOME/'vision.json',result)
    return result

def air_result(data):
    import re
    if not isinstance(data,dict) or set(data)!={'id','live','totals','models'}:raise ValueError()
    if not re.fullmatch('[0-9a-f]{20}',data['id']) or type(data['live'])!=int or data['live'] not in (0,1):raise ValueError()
    def counts(a,n):
        if type(a)!=list or len(a)!=n or not all(type(x)==int and 0<=x<=100000000 for x in a):raise ValueError()
    counts(data['totals'],10)
    rows=data['models']
    if type(rows)!=list or len(rows)!=5:raise ValueError()
    for a in rows:
        counts(a,7)
        if a[0]>a[1] or a[2]>a[3] or a[1:4:2]!=rows[0][1:4:2]:raise ValueError()
    # Compare matched onsets only. A tie stays on the simpler policy.
    allowed=[i for i,a in enumerate(rows) if not a[6] and a[4]<=rows[0][4]]
    if not allowed:raise ValueError()
    pick=max(allowed,key=lambda i:rows[i][0]+rows[i][2])
    item=dict(data,pick=pick)
    with lock:
        folder=HOME/'air'
        folder.mkdir(parents=True,exist_ok=True)
        save(folder/(data['id']+'.json'),item)
        recent=load(HOME/'air.json',[])
        save(HOME/'air.json',[item]+[r for r in recent if r['id']!=data['id']][:7])
    return item

def snapshot():
    with lock:
        files=sorted(HOME.glob('*/run.json'),reverse=True)[:25]
        runs=[load(p) for p in files]
        for d in runs:
            if d['phase'] not in ('done','error') and not (active and d['id'] in running):
                d['phase']='interrupted'
        return pack(dict(air=load(HOME/"air.json",[]),vision=load(HOME/"vision.json"),batch=summary or load(HOME/"batch.json",{}),workers=len(running),active=active,stopping=active and cancel.is_set(),best=best(),runs=runs))

def position_model(sample=None):
    folder=HOME/'position'
    folder.mkdir(exist_ok=True,parents=True)
    source=folder/'labels.json'
    target=folder/'model.json'
    with lock:
        labels=load(source,{})
        if sample is not None:
            ident=review.check_id(sample['id'])
            labels[ident]=position.validate(sample)
            save(source,labels)
        model=load(target)
        if not model or model['labels']!=len(labels):
            model=position.train(labels)
            save(target,model)
        return model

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
        if self.path=='/':
            page=(HERE/'center.html').read_text(encoding='utf-8-sig')
            if SERVER:
                page=page.replace('TapNet V2','TapNet V3 · GEIST CPU').replace('本机已连接','GEIST 已连接').replace('本机训练库','GEIST 训练库').replace('连接本机中','连接 GEIST 中').replace('piARno · AI 训练中心','piARno · GEIST 训练中心')
                page=page.replace("V2:'本组最佳'","V3:'本组最佳'").replace('t.V2[','t.V3[').replace("k==='V2'","k==='V3'").replace("Previous:'训练前最佳'","Previous:'训练前最佳 '+(d.baseline||'V2')")
                page=page.replace("if(!d)return","if(!d)return; if(!b.top&&d.prior)text('score',pct(d.prior))")
            return self.send(page.encode(),'text/html')
        if SERVER and self.path=='/position':return self.send(pack(position_model()))
        if SERVER and self.path=='/front':
            with lock:
                files=sorted(FRONT.glob('*.json'),key=lambda f:f.stat().st_mtime,reverse=True)
                recent=[load(p) for p in files[:15]]
                return self.send(pack(dict(sessions=recent,confirmed=len(review.training_rows(FRONT)))))
        if self.path=='/state':return self.send(snapshot())
        self.send_error(404)
    def do_POST(self):
        if self.headers.get('Host')!=HOST or self.headers.get('Origin')!=URL or self.headers.get('X-Center')!='1':
            return self.send_error(403)
        if SERVER and self.path in ('/vision','/air'):
            try:
                n=int(self.headers['Content-Length'])
                if not 0<n<=32768:raise ValueError()
                body=json.loads(self.rfile.read(n))
                return self.send(pack(air_result(body) if self.path=='/air' else vision_result(body)))
            except (ValueError,KeyError,TypeError,OverflowError,RecursionError):return self.send_error(400)
        if SERVER and self.path=='/position':
            try:
                n=int(self.headers['Content-Length'])
                if not 0<n<=4096:raise ValueError()
                return self.send(pack(position_model(json.loads(self.rfile.read(n)))))
            except (ValueError,KeyError,TypeError):return self.send_error(400)
        if SERVER and self.path in ('/front','/label'):
            try:
                n=int(self.headers['Content-Length'])
                if not 0<n<=12000000:raise ValueError()
                body=json.loads(self.rfile.read(n))
                ident=review.check_id(body['id'])
                FRONT.mkdir(exist_ok=True)
                file=FRONT/(ident+'.json')
                with lock:
                    data=load(file)
                    if self.path=='/label':
                        label=body['label']
                        if label not in (0,1,None) or not data:raise ValueError()
                        item=next(f for f in data['items'] if f['ms']==body['ms'])
                        item['label']=label
                        save(file,data)
                    elif data is None:
                        data=review.mine(body,best()['path'])
                        save(file,data)
                return self.send(pack(dict(id=ident,paired=data['paired'],clips=len(data['items']))))
            except (KeyError,ValueError,TypeError,StopIteration,IndexError):
                return self.send_error(400)
        if self.path=='/stop':
            with lock:
                if active:
                    cancel.set()
                    for ident in running:(HOME/ident/'stop').touch()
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
    if SERVER and not (ROOT/'center.exe').exists():raise FileNotFoundError('center.exe')
    if not (ROOT/'center.exe').exists():
        subprocess.run(['cmd.exe','/c','build_center.cmd'],cwd=HERE,check=True,
                       env=dict(os.environ,OUT=str(ROOT)),creationflags=subprocess.CREATE_NO_WINDOW)
    ThreadingHTTPServer.allow_reuse_address=False
    try:
        server=ThreadingHTTPServer(('127.0.0.1',PORT),Handler)
    except OSError:
        if 'runs' not in json.load(urllib.request.urlopen(URL+'/state',timeout=3)):raise
        server=None
    if server and '--run' in sys.argv:start()
    if '--serve' not in sys.argv:
        edge=Path(os.environ['ProgramFiles(x86)'])/'Microsoft/Edge/Application/msedge.exe'
        if edge.exists():subprocess.Popen([str(edge),'--app='+URL,'--start-maximized'])
        else:os.startfile(URL)
    if server:server.serve_forever()
