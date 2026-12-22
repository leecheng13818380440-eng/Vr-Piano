from pathlib import Path
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
import surface
from urllib.parse import parse_qs
import csv,io,json,os,re,struct,subprocess,sys,threading,time,webbrowser
from urllib.parse import urlsplit
HERE=Path(__file__).resolve().parent
ROOT=Path(os.environ.get("PIARNO_BUILD","D:/piARnoBuild"))
DATA=ROOT/"LabData"
ASSETS=ROOT/"assets"
SRC=HERE.parents[1]/"XrSamples/XrPassthrough/Src"
HELD={81,107,8,91,109,115}
works={}
for k,name,frames,notes in re.findall(r'\{(\d+),"([^"]+)","[^"]+",(\d+),(\d+)\}',(SRC/"Repertoire.h").read_text(encoding="utf8")):
    works[int(k)]=(name,int(frames),int(notes))
works[105]=("音阶 · 琶音 · 和弦",951,185)
works[100]=("肖邦第二奏鸣曲",360,-1)

def vam():
    def rows(f):
        with f.open(encoding='utf-8-sig') as src:
            return list(csv.DictReader(src,delimiter='\t'))
    out=[]
    for f in sorted(DATA.glob("Fingering_GT_*.tsv")):
        name=f.stem[13:]
        a=rows(f)
        b=rows(DATA/("Fingering_"+name+".tsv"))
        mat=[[0]*11 for _ in range(10)]
        def idx(r):
            return 10 if r["finger"]=="Noinfo" else int(r["finger"])-1+5*(r["hand"]=="R")
        assert len(b)>=len(a)
        for m,n in zip(a,b):
            assert m["note"]==n["note"] and abs(float(m["onset"])-float(n["onset"]))<.001
            mat[idx(m)][idx(n)]+=1
        out.append([name,mat])
    return out

def evaluate(params):
    fps,angle,noise,drop,lag=params
    start=time.monotonic()
    manifest=''.join(f'{k} {n} {int(k in HELD)} {expected}\n' for k,(_,n,expected) in works.items())
    args=[ROOT/"ReplayLab.exe",str(60//fps),str(angle),str(noise),str(drop),str(lag)]
    raw=subprocess.run(args,cwd=ASSETS,text=True,input=manifest,capture_output=True,timeout=150,creationflags=0x08000000,check=True)
    r=dict(grid=[],songs={},vam=vam(),params=params)
    for line in raw.stdout.splitlines():
        tag,*v=line.split()
        if tag=='N':
            r['ai']=dict(positive=int(v[0]),samples=int(v[1]),epochs=int(v[2]),loss=list(map(float,v[3:])))
        if tag=='P':r['ai']['weights']=list(map(float,v))
        if tag=='T':r['ai']['cut']=float(v[0])
        if tag=='G':r["grid"].append(list(map(float,v)))
        if tag=='W':r["win"]=int(v[0])
        if tag=='R':
            k,mode,u,tp,fp,fn=map(int,v)
            song=r['songs'].setdefault(k,dict(id=k,title=works[k][0],frames=works[k][1],hold=k in HELD,unknown=u,runs=[]))
            events=[]
            song['runs'].append(dict(count=[tp,fp,fn],events=events))
        if tag=='E':events.append(list(map(int,v)))
    assert len(r["songs"])==len(works) and len(r['grid'])==295
    for k,song in r["songs"].items():
        for run in song["runs"]:
            tp,fp,fn=run["count"]
            assert len(run["events"])==tp+fp+fn
            assert works[k][2]<0 or tp+fn+song["unknown"]==works[k][2]
    r['elapsed']=round(time.monotonic()-start,2)
    return r

def pose(k):
    n=works[k][1]
    if k==100:
        buf=bytearray()
        for l in (ASSETS/'chopin.leap').read_text().splitlines()[1:]:
            if l.strip():buf+=struct.pack("<156h",*map(int,l.split()[-156:]))+bytes(88)
        return buf
    with (ASSETS/('moon81.bin' if k==81 else 'study105.bin' if k==105 else f'piece{k}.bin')).open('rb') as f:
        f.seek(4 if k in (81,105) else 12)
        return f.read(n*400)

def pack(r):
    return json.dumps(r,ensure_ascii=False,separators=(',',':')).encode()
default=(30,30,2,0,0)
def summary(r):
    for h in (False,True):
        for mode in (0,1,2):
            a,b,c=map(sum,zip(*(s['runs'][mode]['count'] for s in r['songs'].values() if s['hold']==h)))
            print(h,mode,a,b,c,2*a/(2*a+b+c))
    print(r['elapsed'],len(works),r['grid'][r['win']],len(r['vam']))
if __name__=='__main__' and '--test' in sys.argv:
    r=evaluate(default)
    summary(r)
    for k,(_,n,_) in works.items():assert len(pose(k))==400*n
    print(r['ai']['cut'],r['ai']['loss'])
    (DATA/'reference.json').write_bytes(pack(r))
    sys.exit()

PORT=18764
HOST=f"127.0.0.1:{PORT}"
busy=threading.Lock()
class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def send(self,data,kind="application/json"):
        self.send_response(200)
        self.send_header("Content-Type",kind)
        self.send_header("Cache-Control","no-store")
        self.send_header("X-Content-Type-Options","nosniff")
        self.send_header("Content-Length",str(len(data)))
        self.end_headers()
        self.wfile.write(data)
    def do_GET(self):
        if self.headers.get('Host')!=HOST:return self.send_error(403)
        path=urlsplit(self.path).path
        if path=='/':return self.send((HERE/'report.html').read_bytes(),'text/html; charset=utf-8')
        if path=='/takes':return self.send(pack(surface.takes(DATA/'takes')))
        if path=='/surface':
            q=parse_qs(urlsplit(self.path).query)
            try:
                height=int(q['height'][0])
                noise=int(q['noise'][0])
                if height not in (5,10,15,20,25) or noise not in (0,1,2,4):raise ValueError()
            except (KeyError,ValueError):return self.send_error(400)
            if not busy.acquire(False):return self.send_error(409)
            try:
                report=json.loads((DATA/'reference.json').read_bytes())
                return self.send(pack(surface.simulate(height,noise,report,pose(81))))
            finally:busy.release()
        if path=='/report':return self.send((DATA/'latest-ai.json').read_bytes())
        if path=='/reference':return self.send((DATA/'reference.json').read_bytes())
        if path=='/favicon.ico':return self.send(b'', 'image/x-icon')
        if path.startswith('/pose/') and path[6:].isdigit() and int(path[6:]) in works:
            return self.send(pose(int(path[6:])),'application/octet-stream')
        self.send_error(404)
    def do_POST(self):
        if self.headers.get("Origin")!="http://"+HOST or self.headers.get("Host")!=HOST:return self.send_error(403)
        if self.path!='/run' or not 0<int(self.headers.get('Content-Length','0'))<160:return self.send_error(400)
        try:
            params=json.loads(self.rfile.read(int(self.headers['Content-Length'])))
            assert len(params)==5 and all(type(x)==int and x in y for x,y in zip(params,[(15,30,60),(15,30,45,60),(0,1,2,4,6),(0,5,10,20),(0,1,2)]))
        except Exception:return self.send_error(400)
        if not busy.acquire(False):return self.send_error(409)
        try:
            data=pack(evaluate(params))
            tmp=DATA/'latest-ai.tmp'
            tmp.write_bytes(data);tmp.replace(DATA/'latest-ai.json')
            self.send(data)
        except Exception as ex:
            self.send_error(500,str(ex))
        finally:busy.release()

if __name__=='__main__':
    import urllib.request
    url="http://"+HOST+"/"
    def show():
        page=url+("#desk" if "--desk" in sys.argv else "")
        exe=Path(os.environ["ProgramFiles(x86)"])/"Microsoft/Edge/Application/msedge.exe"
        if exe.exists():subprocess.Popen([str(exe),"--app="+page,"--start-maximized"])
        else:webbrowser.open(page)
    ThreadingHTTPServer.allow_reuse_address=False
    try:server=ThreadingHTTPServer(("127.0.0.1",PORT),Handler)
    except OSError:
        if b'piARno' not in urllib.request.urlopen(url,timeout=3).read():raise
        show();sys.exit()
    def compatible(name):
        path=DATA/name
        return path.exists() and 'ai' in json.loads(path.read_bytes())
    if not compatible('reference.json'):
        (DATA/'reference.json').write_bytes(pack(evaluate(default)))
    if not compatible('latest-ai.json'):
        (DATA/'latest-ai.json').write_bytes((DATA/'reference.json').read_bytes())
    if '--serve' not in sys.argv:show()
    server.serve_forever()
