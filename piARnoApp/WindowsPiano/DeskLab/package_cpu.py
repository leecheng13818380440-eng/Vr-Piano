# Package only the 400-byte movement records used by ReplayCore.
from lab import works, HELD, ROOT, DATA, ASSETS, pack
import hashlib, json, zipfile

def build():
    best=json.loads((DATA/'TrainingCenter/best.json').read_bytes())
    weights=open(best['path'],'rb').read()
    assert hashlib.sha256(weights).hexdigest()==best['sha']
    with zipfile.ZipFile(ROOT/'cpu-data.zip','w',zipfile.ZIP_DEFLATED,compresslevel=1) as z:
        z.writestr('manifest.json',pack([[k,n,int(k in HELD)] for k,(_,n,_) in works.items()]))
        z.writestr('LabData/tapnet-v2.txt',weights)
        z.write(ROOT/'DeskHands/tapnet-v1.txt','DeskHands/tapnet-v1.txt')
        for k,(_,n,_) in works.items():
            if k==100:
                z.write(ASSETS/'chopin.leap','assets/chopin.leap')
                continue
            name={81:'moon81.bin',105:'study105.bin'}.get(k,f'piece{k}.bin')
            size=(4 if k in (81,105) else 12)+400*n
            with (ASSETS/name).open('rb') as f:
                data=f.read(size)
            assert len(data)==size
            z.writestr('assets/'+name,data)
if __name__=='__main__':build()
