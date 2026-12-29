"""重放引导测试：把记录的指尖坐标重新送进同一套配对、选键、敲击代码，不需要相机。用法：python replay.py guide-*.json"""
import collections, glob, json, sys
from types import SimpleNamespace as N
import numpy as np
import guide, piano as m

def rebuild(d, module=m):
    a = module.App.__new__(module.App); s = module.Stereo(*d['corners']); s.zero = np.array(d['zero'], float)
    a.st, a.fix, a.noise, a.glide = s, None if d['fix'] is None else np.array(d['fix'], float), d['noise'], d['glide']
    a.eyes = [N(tips=collections.deque(maxlen=40)) for _ in '12']; a.stage, a.goal, a.rec, a.used, a.now3 = 'play', None, None, d['used'], None
    a.fingers, a.pair_log, a.hist, a.logged, a.count = [], [], collections.deque(maxlen=300), 0, 0
    a.write = lambda *_, **__: None; a.watch = lambda: None; return a

def run(d, module=m, quick=True):
    """返回与现场同格式的结果。只重放双摄判断，不含振动传感器。"""
    module.Finger.quick = quick; a = rebuild(d, module); notes, pairs = [], []; now = N(t=0.)
    a.sound = lambda n, why, p, onset, path: notes.append([now.t, onset, n, path]); a.pair = pairs.append
    for done, i, e in sorted(((e[1], i, e) for i in (0, 1) for e in d['eyes'][i]), key=lambda z: z[:2]):
        if e[2] is None: continue
        now.t = done; a.eyes[i].tips.append((e[0], [np.array(e[2][8], float)])); a.tick()
    module.Finger.quick = True; return dict(d, notes=notes, pairs=pairs)

if __name__ == '__main__':
    for path in sys.argv[1:] or sorted(glob.glob('guide-*.json')):
        with open(path, encoding='utf-8') as f: d = json.load(f)
        print('==', path, '现场成绩'); guide.show(guide.score(d)); print('-- 重放：V3.1 的判断'); guide.show(guide.score(run(d, quick=False))); print('-- 重放：加上快速弹起'); guide.show(guide.score(run(d)))
