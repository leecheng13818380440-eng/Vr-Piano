"""引导测试的离线检查：用模拟双摄走完整个流程，核对成绩，并确认保存的记录重放后结果相同。"""
import collections, json, math, tempfile, time
from types import SimpleNamespace as N
import numpy as np
import guide, piano as m, replay

def cam(x):
    eye = np.array([148.5 + x, 440., -200.]); f = np.array([148.5, 105, 0]) - eye; f /= np.linalg.norm(f); r = np.cross(f, [0, 0, -1.]); r /= np.linalg.norm(r)
    R = np.stack([r, np.cross(f, r), f]); v = m.View.__new__(m.View); v.K = np.array([[m.focal(67.2), 0, 640], [0, m.focal(67.2), 360], [0, 0, 1]]); v.R, v.t, v.eye = R, -R @ eye, eye; return v

def simulate(skip=(), wrong=(), dwell=120):
    """按提示敲键的模拟手。skip 不敲，wrong 敲到隔壁白键，dwell 是停在桌上的毫秒数。"""
    rng = np.random.default_rng(4); cams = [cam(-100), cam(100)]; now = N(t=5000.); real = m.time; keep = m.HERE
    m.time = N(perf_counter=lambda: now.t / 1000, strftime=time.strftime)
    a = m.App.__new__(m.App); a.st = m.Stereo(*[[c.project(p) for p in m.A4] for c in cams]); a.fix = a.goal = a.rec = a.now3 = a.org = None; a.noise, a.glide, a.used, a.stage = 1.5, False, 0, 'play'
    a.eyes = [N(tips=collections.deque(maxlen=40), sink=None) for _ in '12']; a.fingers, a.pair_log, a.hist = [], [], collections.deque(maxlen=300); a.logged = a.count = 0; a.moved = [False] * 2
    a.watch = lambda: None; a.synth = N(play=lambda n: None); logged = {}; a.write = lambda k, **d: logged.setdefault(k, []).append(d); a.note = ('', 0)
    try:
        with tempfile.TemporaryDirectory() as m.HERE:
            a.start_guide('key'); a.key(ord('e')); g = a.guide; taps = [s for s in g.steps if s['kind'] == 'tap']; home = np.array(taps[0]['at'])
            def truth(t):
                s = g.step(t)
                if s is None: return home, 25.
                if s['kind'] == 'slide': return np.array([150 + 100 * math.sin(t / 900), 60.]), 0.
                if s['kind'] == 'hover': return np.array([150 + 100 * math.sin(t / 900), 60.]), 30.
                i = taps.index(s); to = np.array(s['at']) - ([297 / 14, 0] if i in wrong else [0, 0]); frm = np.array(taps[i - 1]['at']) if i else home
                q = np.clip((t - s['start'] - 200) / 500, 0, 1); high = 25.
                h = high if i in skip else min(high, max(0, abs(t - s['start'] - 1100) - dwell / 2) * .25)
                return frm + (to - frm) * q * q * (3 - 2 * q), h if q == 1 or i in skip else 25.
            queue = []
            for i in (0, 1):
                t = now.t + 7 * i
                while t < g.end + 200:
                    p, h = truth(t); px = cams[i].project([*p, -h]) + rng.normal(0, .8, 2); tip = [[0., 0.]] * 8 + [np.round(px, 1).tolist()] + [[0., 0.]] * 12
                    queue.append((t + 80 + rng.uniform(0, 8), i, [round(t + 35, 1), 0., tip, 200, 120])); t += 48 + 3 * i
            for done, i, e in sorted(queue, key=lambda z: z[:2]):
                now.t = done; e[1] = round(done, 1); a.eyes[i].tips.append((e[0], [np.array(e[2][8])]))
                if a.eyes[i].sink is not None: a.eyes[i].sink.append(e)
                a.tick()
            assert a.guide is None and all(e.sink is None for e in a.eyes)
            files = replay.glob.glob(m.HERE + '/guide-*.json'); assert len(files) == 1
            with open(files[0], encoding='utf-8') as f: d = json.load(f)
        return dict(d, log=logged), logged['guide'][0], a
    finally: m.time, m.HERE = real, keep

def test_bounce():
    """碰一下就弹起，20 帧。新判断要多抓到，又不能在滑动和悬空时乱响。"""
    def run(quick, height, sec, seed):
        m.Finger.quick = quick; r = np.random.default_rng(seed); f = m.Finger(1.8); out, t = [], 300.
        while t < sec * 1000:
            x = np.array([222 + r.normal(0, .6), 40 + r.normal(0, 3), height(t) + r.normal(0, 1.8)]); o = f.step((t, x, 2., None, None), False)
            if o: out.append(f.onset)
            t += 50 + r.normal(0, 4)
        m.Finger.quick = True; return out
    tap = lambda t: min(25., abs((t - 1000 + 300) % 600 - 300) * .25); hits = [1000 + 600 * i for i in range(98)]
    rate = lambda out: np.mean([any(-80 <= o - h <= 120 for o in out) for h in hits])
    old, new = (np.mean([rate(run(q, tap, 60, s)) for s in range(3)]) for q in (False, True))
    quiet = [len(run(True, h, 60, 9)) for h in (lambda t: 0., lambda t: 30 + 8 * math.sin(t / 150))]
    print(f'碰一下就弹起：原判断 {old:.0%}，新判断 {new:.0%}；滑动和悬空各 1 分钟误响 {quiet}'); assert new > .72 and new > old + .2 and quiet == [0, 0]

def test_dot():
    """红圈：停住时少抖，移动时不拖后；小画面用的是识别所用的那一帧。"""
    r = np.random.default_rng(1); s = m.Steady(); raw = r.normal(0, 1.5, (200, 2)) + 300; out = np.array([s.step(50. * i, q) for i, q in enumerate(raw)])[20:]
    s = m.Steady(); lag = [abs(300 + .4 * 50 * i - s.step(50. * i, [300 + .4 * 50 * i, 200.])[0]) for i in range(20)]
    still, moving = out.std() / raw.std(), float(np.mean(lag[8:])); assert still < .6 and moving < 8, (still, moving)
    a = m.App.__new__(m.App); a.st = m.Stereo(*[[c.project(p) for p in m.A4] for c in (cam(-100), cam(100))]); a.fingers, a.moved, a.goal = [], [False] * 2, None
    a.preview, a.dots = [m.Preview(), m.Preview()], (m.Steady(), m.Steady()); a.costs, a.measured_stamp, a.shown_stamp = [[], []], [0., 0.], [0., 0., 0.]
    old, new = np.full((720, 1280, 3), 200, np.uint8), np.zeros((720, 1280, 3), np.uint8); now, real = 9000., m.time; m.time = N(perf_counter=lambda: now / 1000)
    eye = lambda stamp: N(frame=new, result=(stamp, (np.array([100., 100.]),), 40., old)); a.eyes = [eye(now - 60), eye(now - 900)]
    assert a.pane(0, 640, 360)[5, 5, 0] == 200 and a.pane(1, 640, 360)[5, 5, 0] == 0                 # 新鲜用识别帧，过期用最新帧
    ys, xs = np.nonzero((a.pane(0, 640, 360) == (60, 60, 255)).all(-1)); m.time = real; assert abs(xs.mean() - 50) < 1 and abs(ys.mean() - 50) < 1
    print(f'红圈：停住时抖动降到 {still:.0%}，每秒 400 像素移动时落后 {moving:.1f} 像素')

if __name__ == '__main__':
    test_dot()
    test_bounce()
    p = guide.plan(); assert len(p) == 42 and all(m.note(x, y) == n for n, _, x, y in p) and [sum(r == k for _, r, *_ in p) for k in range(3)] == [14] * 3
    d, s, a = simulate(); assert s['ok'] == s['n'] == 42 and not any(s['quiet'].values()), s
    skip = {3, 10, 20}; wrong = set([i for i in range(42) if p[i][1] == 2 and p[i][0] > 60 and i not in skip][:4])
    d, s, a = simulate(skip, wrong); assert wrong and s['ok'] == 42 - 3 - len(wrong) and sum(r['miss'] for r in s['rows']) == 3 and s['rows'][2]['wrong'] == len(wrong), s
    log = d.pop('log'); assert len(log['guide_start']) == len(log['guide_ignored']) == 1 and log['guide_end'] == [dict(why='done', step=None)]
    again = replay.run(d); assert [n[1:] for n in again['notes']] == [n[1:] for n in d['notes']] and guide.score(again)['ok'] == s['ok']
    size = len(json.dumps(d)) / 1e6; guide.show(s); print(f'成绩、漏敲、错键、安静段和重放一致通过，记录约 {size:.1f} MB')
    a.guide = None; a.synth = None; a.sensor = None; bx, by, bw, bh = a.BUTTON; seen = []; a.write = lambda k, **v: seen.append((k, v.get('via') or v.get('why')))
    press = lambda: a.click(m.cv2.EVENT_LBUTTONDOWN, bx + 5, by + 5); a.click(m.cv2.EVENT_LBUTTONDOWN, bx - 5, by); assert a.guide is None
    press(); assert a.guide and a.aim() is None and a.guide.countdown(a.guide.start + 100) == 5 and a.guide.countdown(a.guide.steps[0]['start']) is None
    press(); assert a.guide is None; a.key(ord('e')); a.key(ord('e')); assert a.guide; a.key(27); assert a.guide is None; a.stop_guide('quit')
    seen = [q for q in seen if q[0].startswith('guide')]
    assert seen == [('guide_start', 'button'), ('guide_end', 'button'), ('guide_start', 'key'), ('guide_ignored', 'key'), ('guide_end', 'esc')], seen
    print('按钮、重复按 E、Esc 取消和日志通过')
    a.write = lambda *_, **__: None; a.exposure = None; a.remember = lambda: None; a.eyes = [N(exposure_ok=True), N(exposure_ok=False)]; seen = []
    for k in '---=0': a.expose(ord(k)); seen.append(a.exposure)
    assert seen == [-7, -8, -9, -8, None]; print('曝光按键通过')
