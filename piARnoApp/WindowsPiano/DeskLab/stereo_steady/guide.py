"""引导测试：按提示敲 42 次，再各做 8 秒“只滑不敲”和“悬空移动”，按离镜头远近给出成绩。

只保存手部关节坐标和画面清晰度数字，不保存画面。文件留在本目录，可用 replay.py 重放比较算法。"""
import json, random, time
import numpy as np

ROWS = [('靠近镜头', .28), ('中间', .68), ('远离镜头', .9)]          # v：0 靠镜头，1 靠身体
WHITE = [0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19, 21, 23]
LEAD, TAP, QUIET = 5000., 1800., 8000.
IDLE = [('slide', '食指贴着纸慢慢滑，不要敲'), ('hover', '食指抬起约 3 厘米左右移动，不要碰纸')]

def plan(seed=5):
    """每行 7 个位置，各敲两遍，顺序固定打乱。返回 (音, 行, x 毫米, y 毫米)。"""
    out = []
    for r, (_, v) in enumerate(ROWS):
        for i in ((1, 2, 4, 6, 8, 11, 13) if r == 0 else (0, 2, 4, 6, 9, 11, 13)):
            u, n = (i, WHITE[i] - 1) if r == 0 else (i + .5, WHITE[i])
            out.append((60 + n, r, 297 - u * 297 / 14, 210 - v * 210))
    rng = random.Random(seed); a, b = out[:], out[:]; rng.shuffle(a); rng.shuffle(b)
    return a + b

class Guide:
    def __init__(self, now, meta, name=str):
        self.name = name; t = now + LEAD; self.meta, self.steps = meta, []
        for n, r, x, y in plan(): self.steps.append(dict(kind='tap', note=n, row=r, at=[x, y], start=t, end=t + TAP)); t += TAP
        for kind, _ in IDLE: self.steps.append(dict(kind=kind, start=t, end=t + QUIET)); t += QUIET
        self.start, self.end = now, t + 300.
        self.eyes, self.pairs, self.notes = [[], []], [], []          # 识别线程只往 eyes 里追加
    def step(self, now): return next((s for s in self.steps if s['start'] <= now < s['end']), None)
    def upcoming(self, now): return next((s for s in self.steps if now < s['end']), None)
    def hint(self, now):
        s = self.upcoming(now)
        if s is None: return '正在计算成绩'
        if now < s['start']: return '准备：把食指放到琴区上方，哪个键变橙色就敲哪个，每次只敲一下'
        if s['kind'] != 'tap': return f'{dict(IDLE)[s["kind"]]}，还剩 {(s["end"] - now) / 1000:.0f} 秒'
        i = self.steps.index(s); return f'第 {i + 1}/{len(plan())} 次：抬指敲一下 {self.name(s["note"])}（{ROWS[s["row"]][0]}）' + ('   已响' if any(n[1] >= s['start'] for n in self.notes[-3:]) else '')
    def countdown(self, now): return max(1, int((self.steps[0]['start'] - now) / 1000 + 1)) if now < self.steps[0]['start'] else None
    def progress(self, now): return min(1., max(0., (now - self.steps[0]['start']) / (self.steps[-1]['end'] - self.steps[0]['start'])))
    def data(self): return dict(self.meta, version=1, start=self.start, steps=self.steps, eyes=self.eyes, pairs=self.pairs, notes=self.notes)

def score(d):
    """notes 每项为 [发声指令时刻, 起音帧时刻, 音, 途径]，用起音时刻归到对应的一步。"""
    rows = [dict(row=name, n=0, ok=0, wrong=0, miss=0, extra=0) for name, _ in ROWS]; quiet = {}
    see, lost = [[[], []] for _ in ROWS], [[] for _ in ROWS]; lift = [[] for _ in ROWS]; sharp = [[[], []] for _ in ROWS]; why = [{} for _ in ROWS]; wait = []
    for s in d['steps']:
        mine = [n for n in d['notes'] if s['start'] <= n[1] < s['end']]
        if s['kind'] != 'tap': quiet[s['kind']] = len(mine); continue
        k = s['row']; r = rows[k]; r['n'] += 1; hit = [n for n in mine if n[2] == s['note']]
        r['ok' if hit else 'wrong' if mine else 'miss'] += 1; r['extra'] += max(0, len(mine) - 1); wait += [n[0] - n[1] for n in mine]
        for i in (0, 1):
            f = [e for e in d['eyes'][i] if s['start'] <= e[0] < s['end']]
            if f: see[k][i].append(sum(e[2] is not None for e in f) / len(f)); sharp[k][i] += [e[3] for e in f if e[2] is not None]
        p = [q for q in d['pairs'] if s['start'] <= q[0] < s['end']]
        for q in p:
            if q[5]: why[k][q[5]] = why[k].get(q[5], 0) + 1
        good = [q[3] for q in p if not q[5]]; lost[k].append(len(p))
        if len(good) > 4: lift[k].append(float(np.percentile(good, 95) - np.percentile(good, 5)))
    med = lambda v, nd=0: round(float(np.median(v)), nd) if len(v) else None
    for k, r in enumerate(rows):
        r.update(seen=[round(100 * float(np.mean(v))) if v else None for v in see[k]], paired_per_s=round(float(np.mean(lost[k])) / TAP * 1000, 1) if lost[k] else None,
                 lift_mm=med(lift[k], 1), sharp=[med(v) for v in sharp[k]], rejected=why[k])
    return dict(rows=rows, quiet=quiet, ok=sum(r['ok'] for r in rows), n=sum(r['n'] for r in rows), delay_ms=med(wait))

def line(s):
    parts = '，'.join(f"{r['row']} {r['ok']}/{r['n']}" for r in s['rows'])
    return f"敲对 {s['ok']}/{s['n']}：{parts}；漏 {sum(r['miss'] for r in s['rows'])}，错键 {sum(r['wrong'] for r in s['rows'])}；不敲时误响 {sum(s['quiet'].values())}"

def show(s):
    print(line(s)); print('起音画面到发声指令，中位', s['delay_ms'], '毫秒')
    for r in s['rows']:
        print(f"  {r['row']}：对 {r['ok']} 错 {r['wrong']} 漏 {r['miss']} 多响 {r['extra']}；看到手 左 {r['seen'][0]}% 右 {r['seen'][1]}%；每秒配对 {r['paired_per_s']}；抬指幅度 {r['lift_mm']} 毫米；指尖清晰度 {r['sharp']}；丢弃原因 {r['rejected']}")
    print('  不该响时：贴纸滑动响', s['quiet'].get('slide'), '次，悬空移动响', s['quiet'].get('hover'), '次')

def save(d, folder):
    import os
    path = os.path.join(folder, time.strftime('guide-%Y%m%d-%H%M%S.json'))
    with open(path, 'w', encoding='utf-8') as f: json.dump(d, f, ensure_ascii=False, separators=(',', ':'))
    return path
