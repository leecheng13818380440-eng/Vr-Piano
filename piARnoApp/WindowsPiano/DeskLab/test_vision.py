"""Isolated V3 round-trip; never connect to the training host."""
import json,sys,threading,tempfile,urllib.request,urllib.error
from pathlib import Path
from unittest.mock import patch
import open_server,vision_report
sys.argv.append('--v3')
import center

with tempfile.TemporaryDirectory() as tmp:
    center.HOME=Path(tmp)
    with center.ThreadingHTTPServer(('127.0.0.1',0),center.Handler) as http:
        center.HOST='127.0.0.1:%d'%http.server_port
        center.URL='http://'+center.HOST
        threading.Thread(target=http.serve_forever,daemon=True).start()
        try:
            base=[20,2,3,4,5,10,0,33,66,1]
            alt=[20,1,2,1,2,10,0,33,66,1]
            d=dict(id='a'*16,runs={'1':[42,0,0,base,alt,alt]},timing={'mp_CPU':[20,21,41,60]})
            if len(sys.argv)>2:d=json.loads(Path(sys.argv[1]).read_bytes())
            path=center.HOME/'payload.json'
            path.write_text(json.dumps(d))
            with patch.object(open_server,'URL',center.URL+'/'),patch.object(open_server,'connected',return_value=True):
                vision_report.send(path)
                with urllib.request.urlopen(center.URL+'/state') as f:v=json.load(f)['vision']
                assert v['runs']==d['runs'] and not (center.HOME/'best.json').exists()
                print('PASS V3 metrics and per-session candidates',v['picks'])
                d['timing']['raw']=[0]*4
                path.write_text(json.dumps(d))
                try:vision_report.send(path)
                except urllib.error.HTTPError as e:assert e.code==400
                else:raise AssertionError('unexpected field accepted')
        finally:http.shutdown()
