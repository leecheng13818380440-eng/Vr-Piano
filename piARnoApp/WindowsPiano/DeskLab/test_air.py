import json,sys,threading,tempfile,urllib.error,urllib.request
from pathlib import Path
import air_report
sys.argv.append('--v3')
import center

with tempfile.TemporaryDirectory() as tmp:
    center.HOME=Path(tmp)
    with center.ThreadingHTTPServer(('127.0.0.1',0),center.Handler) as http:
        center.HOST='127.0.0.1:%d'%http.server_port
        center.URL='http://'+center.HOST
        threading.Thread(target=http.serve_forever,daemon=True).start()
        try:
            item=dict(id='b'*20,live=0,totals=[0]*10,models=[[7,10,4,10,10,0,0]]*4+[[9,10,5,10,9,3,0]])
            url=center.URL+'/'
            for _ in range(2):air_report.send(url,item)
            with urllib.request.urlopen(url+'state') as f:r=json.load(f)['air']
            assert len(r)==1 and r[0]['pick']==4 and not (center.HOME/'best.json').exists()
            item['models'][-1][-1]=1
            assert center.air_result(item)['pick']==0
            item['extra']='bad'
            try:air_report.send(url,item)
            except urllib.error.HTTPError as e:assert e.code==400
            else:raise AssertionError('invalid data accepted')
            print('PASS air report, no regression, retry, invalid payload')
        finally:http.shutdown()
