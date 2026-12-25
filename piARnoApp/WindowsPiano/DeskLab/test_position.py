import tempfile,sys,threading,json,urllib.request
from pathlib import Path
import front_sync
sys.argv.append('--v3')
import center

def test():
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        center.HOME=root
        http=center.ThreadingHTTPServer(('127.0.0.1',0),center.Handler)
        center.HOST='127.0.0.1:%d'%http.server_port
        center.URL='http://'+center.HOST
        front_sync.URL=center.URL+'/'
        threading.Thread(target=http.serve_forever,daemon=True).start()
        try:
            front_sync.locate(root)
            def status():
                with urllib.request.urlopen(front_sync.URL+'position') as f:return json.load(f)
            a=status()
            assert a['labels']==0 and a['accepted_bad']<a['bad']*.25
            sample=root/'tip-1.label'
            sample.write_text('0 .53 1 .15 .03 .12 .1 .04')
            front_sync.locate(root,sample)
            b=status()
            assert b['labels']==1 and b['weights']!=a['weights'] and not sample.exists()
            assert len((root/'position.txt').read_text().split())==6
            print('PASS isolated model, label, retraining and download')
        finally:http.shutdown();http.server_close()
if __name__=='__main__':test()
