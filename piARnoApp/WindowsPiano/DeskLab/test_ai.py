"""Run after lab.py --test. Removing all held pieces must not change the fit."""
import json
import lab
from unittest.mock import patch

def check():
    full=json.loads((lab.DATA/'reference.json').read_bytes())
    train={k:v for k,v in lab.works.items() if k not in lab.HELD}
    assert len(train)==15 and len(full['songs'])==21
    with patch.object(lab,'works',train):
        fit=lab.evaluate(lab.default)
    for key in ('ai','grid','win'):
        assert fit[key]==full[key],key
    for s in full['songs'].values():
        runs=s['runs']
        assert len({r['count'][0]+r['count'][2] for r in runs})==1
        for r in runs:
            events=r['events']
            assert [sum(e[4]==v for e in events) for v in (1,0,-1)]==r['count']
            assert all(abs(e[0]-e[3])<=85 for e in events if e[4]==1)
    print('PASS: identical weights, threshold and rule selection without held pieces; event counts and timing verified')

if __name__=='__main__':
    check()
