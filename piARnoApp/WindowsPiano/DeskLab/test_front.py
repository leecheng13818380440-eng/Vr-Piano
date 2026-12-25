from pathlib import Path
import tempfile,json,sys
from front_sync import windows
from front_review import mine,training_rows

def simulated():
    log=['TEST_BEGIN 1000','TEST_STEP 1000 2 -1']
    for n in range(28):
        ms=1000+n*33
        coords=[.4]*63
        coords[51]=.6
        coords[25]=.3+n*.002
        for camera in [0,1] if n%3==0 else [0]:
            log.append(f'FRONT {ms} {camera} 1.7 '+' '.join(map(str,coords)))
        log.append(f'NET {ms} 1 60 .3 .3 .4 .4 .4 0 0 0 0 {n+1}')
        if n==18:log.append(f'PROBE {ms} .3 .4 60 1 0')
    return log

def test():
    lines=simulated()
    frames=windows(lines)
    assert frames and all(f['gap']<=160 and len(f['x'])==60 for f in frames)
    assert not windows([l for l in lines if not(l.startswith('FRONT ') and l.split()[2]=='1')])
    assert not windows(lines[:21]+['PAUSE 1300']+lines[21:42])
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        model=root/'model'
        model.write_text('TAP3-12x8x32 .8 '+'0 '*1368+'10')
        data=mine(dict(id='a'*20,frames=frames),model)
        assert data['items']
        file=root/'take.json'
        file.write_text(json.dumps(data))
        assert training_rows(root)==[]
        data['items'][0]['label']=0
        file.write_text(json.dumps(data))
        rows=training_rows(root)
        assert len(rows)==1 and rows[0].startswith('0 1 ')
        data['items'][0]['label']=None
        file.write_text(json.dumps(data))
        assert not training_rows(root)
    print('PASS paired, missing view, pause, unlabelled exclusion, hard negative, undo')
if __name__=='__main__':test()
