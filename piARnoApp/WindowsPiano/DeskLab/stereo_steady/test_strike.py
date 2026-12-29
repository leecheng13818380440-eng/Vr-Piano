"""振动传感器离线测试：串口解析、力度学习、配键，以及同一条模拟轨迹上与纯摄像头的比较。"""
import json, random
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import numpy as np
import piano as m, strike

def test_link():
    rng = random.Random(3); l = strike.Link(); got = []; seq, ms, pc, worst = 0, 2 ** 32 - 300, 50000., 0.
    def send(peak):
        nonlocal seq, worst
        s = f'V1,{seq},{ms % 2 ** 32},{peak},6\r\n'.encode(); at = pc + rng.uniform(1.5, 14); seq += 1
        k = l.feed(s[:5], at - .01) + l.feed(s[5:], at); got.extend(k)
        if k and seq > 60: worst = max(worst, abs(k[0].t - pc))
    for i in range(1500): send(300 if i % 7 == 3 else 0); ms += 20; pc += 20
    assert len(got) == 214 and not l.lost and not l.bad and worst < 4, (len(got), l.lost, l.bad, worst)
    seq += 3; send(0); assert l.lost == 3
    l.feed(b'x' * 200 + b'\nets Jun 8 2016\nR2,1,2,3,4\nV1,1,2,9999,3\n', pc); assert l.bad == 4, l.bad
    seq, ms, pc = 0, 300, pc + 900; send(500); assert abs(got[-1].t - pc) < 15
    assert l.alive(pc + 300) and not l.alive(pc + 500)
    v = strike.Level(); K = lambda p, f=5: strike.Knock(0, p, f)
    assert v.accept(K(100)) and not v.accept(K(60)) and not v.accept(K(100, 40)); v.learn()
    assert not any(v.accept(K(p)) for p in (900, 40, 700, 800, 3000)) and v.seen is None and v.line == 320
    print(f'串口与力度：半行、丢行、乱码、重启、计数回绕通过，时钟误差最大 {worst:.1f} 毫秒')

def play(gap, fps, seed, travel=.6, high=24, count=40):
    """一根手指按 gap 毫秒间隔弹随机键。返回 (按键真值, 传感器融合结果, 纯摄像头结果)。"""
    rng = np.random.default_rng(seed); keys = [60 + int(k) for k in rng.integers(0, 24, count)]; tap = m.Tap(1.5)
    def spot(k):
        k -= 60; g = m.WHITE.index(k) + .5 if k in m.WHITE else m.WHITE.index(k + 1)
        return np.array([297 - g * 297 / 14 + rng.normal(0, 2), 210 - (.8 if k in m.WHITE else .3) * 210 + rng.normal(0, 5)])
    spots = [spot(k) for k in keys]; hits = [1000. + gap * i for i in range(count)]
    def truth(t):
        i = int(np.searchsorted(hits, t)); a = spots[max(0, i - 1)]; b = spots[min(i, count - 1)]
        if i == 0: return b, min(high, (hits[0] - t) * .3)
        if i == count: return a, min(high, max(0, t - hits[-1] - 60) * .3)
        s = np.clip((t - hits[i - 1] - 50) / (gap * travel), 0, 1); s = s * s * (3 - 2 * s)
        return a + (b - a) * s, float(np.clip(min((t - hits[i - 1] - 50) * .3, (hits[i] - t) * .3), 0, high))
    frames, t = [], 300.
    while t < hits[-1] + 500:
        p, h = truth(t); stamp = t + rng.uniform(30, 45)                              # 曝光到取到帧
        frames.append((stamp + rng.uniform(70, 100), stamp, np.array([*(p + rng.normal(0, 1, 2)), h + rng.normal(0, 1.5)]))); t += 1000 / fps
    knocks = [(h + rng.uniform(4, 12), h) for h in hits]
    f, fusion = m.Finger(1.5), strike.Fusion(m.note, tap.near, tap.up); out, cam = [], []
    for now, kind, v in sorted([(a, 0, (s, x)) for a, s, x in frames] + [(a, 1, h) for a, h in knocks], key=lambda z: z[0]):
        if kind:
            k = fusion.knock(v)
            if k: out.append((v, k, now - v))
        else:
            r = f.step((v[0], v[1], 2., None, None), False)
            if r: cam.append((now, r[0]))
            if not f.reason: fusion.see(v[0], v[1], v[1][2])
        for tv, k, early, why in fusion.resolve(now):
            if k and early is None: out.append((tv, k, now - tv))
    return dict(zip(hits, keys)), out, cam

def score(gap, fps, **k):
    n = right = wrong = cr = cw = 0; delay, cd = [], []
    for seed in range(12):
        want, out, cam = play(gap, fps, seed, **k); n += len(want)
        assert len({t for t, *_ in out}) == len(out)                                # 一次敲击最多响一声
        for t, key, d in out: right += key == want[t]; wrong += key != want[t]; delay.append(d)
        for now, key in cam:
            t = min(want, key=lambda h: abs(now - 120 - h)); cr += key == want[t]; cw += key != want[t]; cd.append(now - t)
    print(f'  间隔 {gap} 毫秒，识别 {fps} 帧：振动+双摄 对 {right / n:.0%} 错 {wrong / n:.1%} 延迟中位 {np.median(delay):.0f}   |  纯双摄 对 {cr / n:.0%} 错 {cw / n:.1%} 延迟中位 {np.median(cd) if cd else 0:.0f}')
    return right / n, wrong / n, float(np.median(delay))

def test_fusion():
    print('模拟弹随机键（不代表真人准确率）：')
    for gap, fps, least, most in ((700, 20, .97, .02), (450, 20, .95, .04), (450, 40, .97, .03), (300, 20, .85, .08)):
        r, w, d = score(gap, fps); assert r >= least and w <= most, (gap, fps, r, w)
    f = lambda: strike.Fusion(m.note, 6., 9.)
    def run(heights, tv, x=10, end=2000):
        q = f(); early = None; done = []
        for i, h in enumerate(heights):
            t = 1000 + 50 * i
            if early is None and not q.pending and not done and t > tv: early = q.knock(tv)
            q.see(t, (x, 60), h); done += q.resolve(t + 90)
        return early, (done + q.resolve(end))[0]
    assert run([1] * 14, 1300)[1][3] == 'resting'                                    # 手指贴着纸，别人碰桌子
    assert run([30] * 14, 1300)[0] == 83          # 已知局限：手指停在琴键上方 3 厘米时碰桌子，会误响
    assert run([60] * 14, 1300) == (None, (1300, None, None, 'no_touch'))             # 手悬高
    q = f(); assert q.knock(1000) is None and q.resolve(1500)[0][3] == 'no_hand'
    assert run([20, 20, 20, 20, 20, 12, 1, 1, 1, 1], 1290)[1][1] == 83
    print('碰桌子：手指贴桌、手悬高、没有手时都不出声')

def test_app():
    a = m.App.__new__(m.App); a.fingers = []; a.goal = a.rec = None; a.watch = lambda: None; a.stage = 'play'; a.noise = 1.5
    a.glide = False; a.pair_log = []; a.hist = []; a.now3 = None; a.logged = a.count = 0; notes = []; a.synth = SimpleNamespace(play=notes.append)
    tap = m.Tap(1.5); a.fusion = strike.Fusion(m.note, tap.near, tap.up); state = SimpleNamespace(ok=True, q=[])
    a.sensor = SimpleNamespace(on=True, missing=False, level=strike.Level(), ready=lambda: state.ok, take=lambda: [state.q.pop() for _ in list(state.q)])
    real = m.time; now = SimpleNamespace(t=0.); m.time = SimpleNamespace(perf_counter=lambda: now.t / 1000, strftime=real.strftime)
    try:
        with TemporaryDirectory() as root:
            log = Path(root) / 'r.jsonl'
            with log.open('w', encoding='utf8') as a.log:
                def drive(knock, start):
                    for i, h in enumerate([18, 18, 16, 9, 1, 0, 0, 0, 0, 9, 16, 18]):
                        t = start + 40 * i; a.points = lambda: [(t, np.array([10., 60, h]), 2., [1, 1], [2, 2])]; now.t = t + 60
                        if knock and i == 3: state.q.append(strike.Knock(t + 30., 500, 5))
                        a.tick()
                drive(True, 1000); assert notes == [83], notes                       # 听见 + 看见：只响一次
                drive(False, 2000); assert notes == [83] and a.unheard == 1, notes     # 看见没听见：不响
                state.ok = False; drive(False, 3000); assert notes == [83, 83]         # 传感器掉线：回到摄像头判断
                state.ok = True; a.goal = 0; a.hold_step = lambda *_: None; drive(True, 4000); assert notes == [83, 83]; a.goal = None
                a.sensor.level.learn(); drive(True, 5000); assert notes == [83, 83] and len(a.sensor.level.seen) == 1
            kinds = {json.loads(l)['kind'] for l in log.read_text(encoding='utf8').splitlines()}
            assert {'knock', 'knock_end', 'strike', 'camera_tap', 'knock_skip'} <= kinds
    finally: m.time = real
    print('主程序：一次敲击只响一声，只看见不出声，掉线自动退回，标定和学力度时不出声')

if __name__ == '__main__': test_link(); test_fusion(); test_app()
