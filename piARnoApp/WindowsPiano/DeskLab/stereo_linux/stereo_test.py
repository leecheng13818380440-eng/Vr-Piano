"""双目桌面测试：A4 纸标定，测食指离桌高度，再试弹。图像只在内存里处理，不保存。"""
import argparse, collections, json, math, os, subprocess, sys, threading, time
import cv2
import numpy as np

W, H = 1280, 720
A4 = np.array([[0, 0, 0], [297, 0, 0], [297, 210, 0], [0, 210, 0]], float)
HERE = os.path.dirname(os.path.abspath(__file__))
MODEL = os.environ.get('HAND_MODEL') or os.path.join(HERE, 'hand_landmarker.task')
FONT = '/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc'

# ---------- 几何。纸面 X 向画面右，Y 向镜头，Z 朝桌下，所以高度 = -Z ----------
def order(pts):
    p = np.array(pts, float); c = p.mean(0)
    p = p[np.argsort(np.arctan2(p[:, 1] - c[1], p[:, 0] - c[0]))]
    q = (p - p.min(0)) / np.maximum(1, np.ptp(p, axis=0))      # 先按外框归一：低机位时纸面很扁，直接比 x+y 会认错角
    return np.roll(p, -int(np.argmin(q.sum(1))), axis=0)      # 左上 右上 右下 左下

def focal(fov): return W / 2 / math.tan(math.radians(fov / 2))

class View:
    def __init__(self, pts, fov):
        self.K = np.array([[focal(fov), 0, W / 2], [0, focal(fov), H / 2], [0, 0, 1]])
        n, rv, tv, _ = cv2.solvePnPGeneric(A4, np.array(pts, float), self.K, None, flags=cv2.SOLVEPNP_IPPE)
        best = None
        for r, t in zip(rv, tv):
            R = cv2.Rodrigues(r)[0]; eye = (-R.T @ t).ravel()
            q = cv2.projectPoints(A4, r, t, self.K, None)[0].reshape(-1, 2)
            e = float(np.sqrt(((q - pts) ** 2).sum(1).mean()))
            if eye[2] < 0 and (best is None or e < best[0]): best = (e, R, t.ravel(), eye)
        if best is None: raise ValueError('四角顺序或位置不对')
        self.err, self.R, self.t, self.eye = best
    def ray(self, uv):
        d = self.R.T @ np.linalg.solve(self.K, [uv[0], uv[1], 1.0]); return d / np.linalg.norm(d)
    def project(self, p):
        q = self.K @ (self.R @ np.asarray(p, float) + self.t); return q[:2] / q[2]

def assign(pts, fov):
    """四种对应都试：长短边认反误差会大几十倍；转 180° 误差相同，靠“相机在 Y 大的一侧”区分。"""
    best = None
    for k in range(4):
        try: v = View(np.roll(pts, -k, axis=0), fov)
        except (ValueError, cv2.error): continue
        if v.eye[1] > 105 and (best is None or v.err < best.err): best = v; v.pts = np.roll(pts, -k, axis=0)
    if best is None: raise ValueError('四角位置不对')
    return best

class Stereo:
    def __init__(self, a, b, default=67.2):
        self.v = []
        for p in (order(a), order(b)):
            v, fov, tries = assign(p, default), default, []
            if v.err > 3:                     # 对焦会改变视角；只有明显更吻合才用反算值
                for f in np.arange(56, 80.1, .5):
                    try: tries.append((assign(p, f).err, float(f)))
                    except ValueError: pass
                if tries and min(tries)[0] < v.err * .5: fov = min(tries)[1]; v = assign(p, fov)
            v.fov = fov; self.v.append(v)
        self.pts = [v.pts for v in self.v]; self.fov = [v.fov for v in self.v]
        if max(v.err for v in self.v) > 10: raise ValueError('四角和 A4 纸对不上')
        self.base = float(np.linalg.norm(self.v[0].eye - self.v[1].eye)); self.zero = np.zeros(3)
        if self.base < 15: raise ValueError('两个镜头算出来几乎重合，请检查四角')
    def raw(self, p, q):
        d1, d2 = self.v[0].ray(p), self.v[1].ray(q); w = self.v[0].eye - self.v[1].eye
        b = d1 @ d2; den = 1 - b * b
        s = (b * (d2 @ w) - d1 @ w) / den; t = (d2 @ w - b * (d1 @ w)) / den
        x, y = self.v[0].eye + s * d1, self.v[1].eye + t * d2
        m = (x + y) / 2; return np.array([m[0], m[1], -m[2]]), float(np.linalg.norm(x - y))
    def tip(self, p, q):
        x, gap = self.raw(p, q); x[2] -= self.zero @ [1, x[0] / 100, x[1] / 100]; return x, gap
    def learn_zero(self, pts):
        p = np.array(pts); A = np.column_stack([np.ones(len(p)), p[:, 0] / 100, p[:, 1] / 100]); keep = np.ones(len(p), bool)
        for _ in range(4):
            z = np.linalg.lstsq(A[keep], p[keep, 2], rcond=None)[0]; r = p[:, 2] - A @ z
            keep = np.abs(r) < max(1.5, 2.5 * 1.4826 * np.median(np.abs(r)))
        self.zero = z; return float(r[keep].std()), float(np.abs(r).max())

def near(seq, t, p, gap=90, jump=140):
    """同一只手在前后两帧之间插值；两帧里位置最近的才算同一只手。"""
    for (t0, a), (t1, b) in zip(seq, list(seq)[1:]):
        if t0 <= t <= t1 and t1 - t0 <= gap:
            out = []
            for u in a:
                v = min(b, key=lambda z: np.hypot(*(z - u)), default=None)
                if v is not None and np.hypot(*(v - u)) < jump: out.append(u + (v - u) * ((t - t0) / max(1e-6, t1 - t0)))
            return out
    return None

WHITE = [0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19, 21, 23]
BLACK_DEPTH, BLACK_HALF = .59, .33
def uv(x, y):
    """演奏者视角：u 向右 0..14 个白键，v 从远端 0 到靠身体 1。演奏者坐在镜头对面。"""
    return (297 - x) / 297 * 14, (210 - y) / 210
def inside(k, u, v, m=0.):
    i = WHITE.index(k) if k in WHITE else None
    if i is not None: return i - m <= u < i + 1 + m
    g = WHITE.index(k + 1); return abs(u - g) < BLACK_HALF + m and v < BLACK_DEPTH + m * .1
def note(x, y):
    u, v = uv(x, y)
    if not 0 <= u < 14 or not -.12 <= v <= 1.12: return None
    g = int(u + .5)
    if 0 < g < 14 and WHITE[g] - WHITE[g - 1] == 2 and inside(WHITE[g] - 1, u, v): return 60 + WHITE[g] - 1
    return 60 + WHITE[int(u)]
def name(n): return 'C C# D D# E F F# G G# A A# B'.split()[n % 12] + str(n // 12 - 1)

class Pointer:
    """光标：慢时稳、快时跟手；跨过键缝约 1 毫米才换键，避免在缝上来回跳。"""
    def __init__(self): self.reset()
    def reset(self): self.t = None; self.p = self.d = None; self.key = None
    def step(self, t, xy):
        xy = np.asarray(xy, float)
        if self.t is None or not 0 < t - self.t < 200: self.p, self.d = xy.copy(), np.zeros(2)
        else:
            dt = (t - self.t) / 1000; k = lambda f: 1 / (1 + 1 / (2 * math.pi * f * dt))
            self.d += k(2.) * ((xy - self.p) / dt - self.d); self.p += k(1.5 + .035 * float(np.hypot(*self.d))) * (xy - self.p)
        self.t = t; n = note(*self.p)
        if n is None or self.key is None: self.key = n
        elif n != self.key:
            u, v = uv(*self.p)
            if self.key in range(60, 84) and not (inside(self.key - 60, u, v, .045) and not ((self.key - 60) in WHITE and inside_black(u, v, -.045))): self.key = n
        return self.key
def inside_black(u, v, m):
    g = int(u + .5); return 0 < g < 14 and WHITE[g] - WHITE[g - 1] == 2 and inside(WHITE[g] - 1, u, v, m)

GOALS = [('左上角', '远离你、靠左', (297, 210)), ('右上角', '远离你、靠右', (0, 210)), ('右下角', '靠近你、靠右', (0, 0)), ('左下角', '靠近你、靠左', (297, 0))]
def learn_fix(seen):
    """食指摸过四个纸角后，求“识别点 -> 真实接触点”的修正。返回修正、修正前后的情况。"""
    a = np.array(seen, float); b = np.array([g[2] for g in GOALS], float); A = np.column_stack([a, np.ones(4)])
    M = np.linalg.lstsq(A, b, rcond=None)[0].T; left = A @ M.T - b; d = lambda i, j: float(np.linalg.norm(a[i] - a[j]))
    info = {'width_mm': [round(d(0, 1), 1), round(d(3, 2), 1)], 'depth_mm': [round(d(0, 3), 1), round(d(1, 2), 1)], 'offset_mm': np.round((a - b).mean(0), 1).tolist(),
            'before_mm': round(float(np.linalg.norm(a - b, axis=1).max()), 1), 'after_mm': round(float(np.linalg.norm(left, axis=1).max()), 1)}
    sv = np.linalg.svd(M[:, :2])[1]
    if sv.max() > 1.2 or sv.min() < .8 or info['before_mm'] > 45: return None, info
    return M, info

class Finger:
    """一根食指自己的光标、落键和滑音状态。左右手各一根，互不影响。"""
    def __init__(self, noise): self.ptr, self.tap = Pointer(), Tap(noise); self.recent = collections.deque(maxlen=3); self.trail = collections.deque(maxlen=30); self.touch = False; self.sung = None; self.since = 0; self.pt = None; self.active = 0
    def step(self, p, glide):
        """返回要响的 (音, 原因)；音为 None 表示敲在琴键外。"""
        t, x = p[0], p[1]; self.pt = p; self.recent.append(x[:2]); k = self.ptr.step(t, x[:2]); self.trail.append((t, self.ptr.p.copy()))
        if x[2] > 8 or np.hypot(*(self.trail[0][1] - self.ptr.p)) > 8: self.active = t
        hit = self.tap.step(t, x[2]); was = self.touch; self.touch = x[2] < (8 if was else 5)
        if not self.touch: self.sung = None
        elif not was: self.since = t
        if hit:
            n = note(*np.median(np.array(self.recent), 0)); self.ptr.key = n; self.touch = True; old, self.sung = self.sung, n
            return None if n is not None and n == old else (n, 'tap')          # 同一次落下已由滑音响过就不再响
        if glide and self.touch and k and k != self.sung and t - self.since > 60: self.sung = k; return k, 'glide'
        return None

class Drift:
    """盯住纸前面那块桌面（手不会挡到），发现相机相对桌面移动就报警。"""
    def __init__(self, frame, view):
        self.ref = self.prep(frame); self.view = view; self.bad = self.lost = 0; self.shift = None
        m = np.zeros(self.ref.shape, np.uint8); near_y = min(400, view.eye[1] - 60)
        q = [view.project([x, y, 0]) / 2 for x, y in ((-60, 218), (357, 218), (357, near_y), (-60, near_y))]
        if near_y > 235: cv2.fillPoly(m, [np.int32(np.clip(q, -4000, 4000))], 255)
        for c in A4: cv2.circle(m, tuple(int(v) for v in np.clip(view.project(c) / 2, -4000, 4000)), 12, 0, -1)
        self.p = cv2.goodFeaturesToTrack(self.ref, 120, .02, 7, mask=m); self.mid = np.array([*view.project([148, 210, 0]) / 2, 1])
    @staticmethod
    def prep(f):
        g = cv2.cvtColor(f, cv2.COLOR_BGR2GRAY); g = cv2.resize(g, (W // 2, H // 2), interpolation=cv2.INTER_AREA) if g.shape[1] == W else g
        return cv2.createCLAHE(3, (8, 8)).apply(g)
    def check(self, frame):
        self.shift = None
        if self.p is None or len(self.p) < 8: return False
        g = self.prep(frame); kw = dict(winSize=(31, 31), maxLevel=4)
        q, a, _ = cv2.calcOpticalFlowPyrLK(self.ref, g, self.p, None, **kw); b, c, _ = cv2.calcOpticalFlowPyrLK(g, self.ref, q, None, **kw)
        ok = (a.ravel() == 1) & (c.ravel() == 1) & (np.abs(b - self.p).reshape(-1, 2).max(1) < 1)
        if ok.sum() >= 8:
            M, inl = cv2.estimateAffinePartial2D(self.p[ok], q[ok], ransacReprojThreshold=1.5)
            if M is not None and inl.sum() >= max(8, .4 * ok.sum()): self.shift = 2 * float(np.hypot(*(M @ self.mid - self.mid[:2])))
        if self.shift is None: self.lost += 1                # 一下子挪太远会跟丢，连续跟丢也要提醒
        else: self.lost = 0; self.bad = 0 if self.shift < 7 else self.bad + 1
        return self.bad >= 3 or self.lost >= 6

class Tap:
    """先明显抬起，再快速下降到接近桌面。阈值随实测抖动放宽。"""
    def __init__(self, noise=1.0): self.up = max(8, 4.5 * noise); self.down = max(3.5, 2.2 * noise); self.reset()
    def reset(self): self.armed = self.held = False; self.last = None; self.v = 0
    def step(self, t, h):
        if self.last and t - self.last[0] > 200: self.reset()
        if self.last: self.v = (h - self.last[1]) / max(1, t - self.last[0]) * 1000
        old, self.last = self.last, (t, h)
        if h > self.up: self.armed, self.held = True, False
        if self.armed and h < self.down and old and (old[1] - h > 1.5 or self.v < -40):
            self.armed, self.held = False, True; return True
        return False

# ---------- 采集和识别 ----------
class Eye:
    def __init__(self, dev):
        self.dev, self.stop, self.frame, self.stamp = dev, False, None, 0
        self.tips, self.seen, self.fps, self.error = collections.deque(maxlen=40), 0, 0, ''
        self.cond = threading.Condition(); self.th = [threading.Thread(target=f, daemon=True) for f in (self.grab, self.infer)]
        for t in self.th: t.start()
    def grab(self):
        c = cv2.VideoCapture(self.dev, cv2.CAP_V4L2); c.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc(*'MJPG'))
        c.set(3, W); c.set(4, H); c.set(5, 60); bad = 0
        while not self.stop:
            ok, f = c.read()
            if not ok or f.shape[:2] != (H, W):
                bad += 1; self.error = '没有画面'; time.sleep(.05)
                if bad > 100: break
                continue
            bad = 0; self.error = ''; now = time.monotonic() * 1000; t = c.get(cv2.CAP_PROP_POS_MSEC)
            with self.cond: self.frame, self.stamp = f, t if 0 <= now - t < 500 else now; self.cond.notify()
        c.release()
    def infer(self):
        import mediapipe as mp
        from mediapipe.tasks.python import BaseOptions, vision
        net = vision.HandLandmarker.create_from_options(vision.HandLandmarkerOptions(
            base_options=BaseOptions(model_asset_path=MODEL), running_mode=vision.RunningMode.VIDEO, num_hands=2))
        last, mark, n = 0, time.monotonic(), 0
        while not self.stop:
            with self.cond:
                if self.stamp <= last: self.cond.wait(.2)
                if self.stamp <= last: continue
                f, t = self.frame, self.stamp
            t = max(t, last + 1); last = t
            r = net.detect_for_video(mp.Image(image_format=mp.ImageFormat.SRGB, data=cv2.cvtColor(f, cv2.COLOR_BGR2RGB)), int(t))
            c = [np.array([h[8].x * W, h[8].y * H]) for h in r.hand_landmarks if 0 < h[8].x < 1 and 0 < h[8].y < 1]
            if c: self.tips.append((t, c)); self.seen = t
            n += 1
            if time.monotonic() - mark > 1: self.fps = n / (time.monotonic() - mark); n, mark = 0, time.monotonic()
        net.close()
    def close(self):
        self.stop = True
        with self.cond: self.cond.notify_all()
        for t in self.th: t.join(3)

class Synth:
    RATE = 44100
    def __init__(self):
        self.voices, self.lock, self.run = [], threading.Lock(), True
        try: self.out = subprocess.Popen(['pacat', '--raw', '--format=s16le', '--channels=1', f'--rate={self.RATE}', '--latency-msec=30'], stdin=subprocess.PIPE, stderr=subprocess.DEVNULL)
        except OSError: self.out = None; return
        threading.Thread(target=self.loop, daemon=True).start()
    def play(self, n):
        t = np.arange(int(self.RATE * 1.4)) / self.RATE; f = 440 * 2 ** ((n - 69) / 12)
        s = sum(a * np.sin(2 * np.pi * f * k * t) * np.exp(-t * (2.5 + 1.5 * k)) for k, a in ((1, 1), (2, .5), (3, .25), (4, .12)))
        with self.lock: self.voices = self.voices[-7:] + [[s * np.minimum(1, t / .004) * .22, 0]]
    def loop(self):
        n = 441
        while self.run:
            m = np.zeros(n)
            with self.lock:
                for v in self.voices: c = v[0][v[1]:v[1] + n]; m[:len(c)] += c; v[1] += n
                self.voices = [v for v in self.voices if v[1] < len(v[0])]
            try: self.out.stdin.write((np.clip(m, -1, 1) * 32000).astype('<i2').tobytes()); self.out.stdin.flush()
            except (OSError, ValueError): break
    def close(self):
        self.run = False
        if self.out: self.out.terminate()

# ---------- 界面 ----------
_text = {}
def text(img, x, y, s, size=22, color=(255, 255, 255)):
    from PIL import Image, ImageDraw, ImageFont
    k = (s, size, color)
    if k not in _text:
        if len(_text) > 300: _text.clear()
        f = ImageFont.truetype(FONT, size); b = f.getbbox(s); m = Image.new('L', (max(1, b[2] + 2), b[3] + 4)); ImageDraw.Draw(m).text((0, 0), s, 255, font=f)
        _text[k] = np.asarray(m, np.float32)[..., None] / 255
    a = _text[k]; h, w = min(a.shape[0], img.shape[0] - y), min(a.shape[1], img.shape[1] - x)
    if h > 0 and w > 0:
        r = img[y:y + h, x:x + w]; r[:] = (r * (1 - a[:h, :w]) + np.array(color[::-1], np.float32) * a[:h, :w]).astype(np.uint8)

GREEN, YELLOW, RED, GRAY = (120, 230, 140), (255, 210, 80), (255, 110, 100), (170, 180, 190)
LEVELS = {'1': '贴着纸面', '2': '隔一部手机', '3': '隔手机再加一本书'}
VW, VH = 640, 360

class App:
    def __init__(self, devs):
        self.eyes = [Eye(d) for d in devs]; self.stage = 'place'; self.clicks = [[], []]; self.mouse = (0, 0)
        self.st = None; self.msg = ''; self.used = 0; self.now3 = None; self.hist = collections.deque(maxlen=300)
        self.rec = None; self.results = {}; self.noise = 1.5; self.tap = Tap(1.5); self.synth = None; self.lit = (None, 0); self.count = 0
        self.fingers = []; self.org = None; self.glide = True; self.bg = None
        self.fix = None; self.goal = None; self.seen = []; self.hold = {}; self.note = ('', 0)
        self.drift = []; self.moved = [False, False]; self.look = 0; self.logged = 0
        self.log = open(os.path.join(HERE, 'results.jsonl'), 'a', encoding='utf-8')
    def watch(self):
        """每秒查一次相机有没有动。"""
        if not self.st or time.monotonic() - self.look < 1: return
        self.look = time.monotonic()
        if not self.drift:
            f = [e.frame for e in self.eyes]
            if all(x is not None for x in f): self.drift = [Drift(x, v) for x, v in zip(f, self.st.v)]
            return
        for i, (e, d) in enumerate(zip(self.eyes, self.drift)):
            was = self.moved[i]; self.moved[i] = d.check(e.frame)
            if self.moved[i] and not was: self.write('camera_moved', side='左右'[i], shift_px=d.shift and round(d.shift, 1))
    def write(self, kind, **d):
        self.log.write(json.dumps({'time': time.strftime('%F %T'), 'kind': kind, **d}, ensure_ascii=False) + '\n'); self.log.flush()
    def click(self, ev, x, y, *_):
        self.mouse = (x, y)
        if ev != cv2.EVENT_LBUTTONDOWN or self.stage != 'corner' or y >= VH: return
        i = 0 if len(self.clicks[0]) < 4 else 1
        if x // VW != i: self.msg = '请点' + ('左' if i == 0 else '右') + '边画面'; return
        self.clicks[i].append([(x % VW) * W / VW, y * H / VH]); self.msg = ''
        if len(self.clicks[1]) == 4: self.solve()
    def last(self, kind):
        """最近一次标定之后的校零或位移修正；标定更新过就作废。"""
        out = None
        with open(os.path.join(HERE, 'results.jsonl'), encoding='utf-8') as f:
            for d in map(json.loads, f): out = None if d['kind'] == 'calib' else d if d['kind'] == kind else out
        return out
    def last_corners(self):
        with open(os.path.join(HERE, 'results.jsonl'), encoding='utf-8') as f: c = [json.loads(l) for l in f if '"calib"' in l]
        return c[-1]['corners'] if c else None
    def solve(self):
        try: self.st = Stereo(*self.clicks)
        except (ValueError, cv2.error) as e:
            self.msg = f'标定失败：{e}。请重点四角'; self.clicks = [[], []]; self.write('calib_fail', why=str(e)); return
        e = [round(v.err, 2) for v in self.st.v]
        self.write('calib', corners=[p.tolist() for p in self.st.pts], err_px=e, fov=self.st.fov, baseline_mm=self.st.base, eyes=[v.eye.tolist() for v in self.st.v])
        self.drift, self.moved = [], [False, False]; self.fix = self.goal = None
        self.stage = 'zero'; self.msg = '四角误差偏大，建议按 C 重点' if max(e) > 4 else ''
    def points(self):
        out = []
        if not self.st: return out
        a, b = (list(e.tips) for e in self.eyes)
        for t, q in b:
            if t <= self.used: continue
            p = near(a, t, None)
            if p is None:
                if a and a[-1][0] > t: self.used = t
                continue
            self.used = t; c = []
            for i, u in enumerate(p):         # 两条视线最接近的才是同一个指尖；每只手各配一次
                for j, v in enumerate(q):
                    x, gap = self.st.tip(u, v)
                    if self.fix is not None: x[:2] = self.fix @ [x[0], x[1], 1]
                    if gap < 25 and -60 < x[2] < 250: c.append((gap + min([12.] + [.1 * float(np.hypot(*(x[:2] - f.pt[1][:2]))) for f in self.fingers if t - f.pt[0] < 250]), i, j, x, gap, u, v))
            left, right = set(), set()
            for _, i, j, x, gap, u, v in sorted(c, key=lambda z: z[0]):
                if i not in left and j not in right: left.add(i); right.add(j); out.append((t, x, gap, u, v))
        return out
    def begin(self, name, sec): self.rec = {'name': name, 'end': time.monotonic() + sec, 'pts': [], 'sec': sec}
    def finish(self):
        r, self.rec = self.rec, None; n = len(r['pts'])
        if n < 15: self.msg = f'只采到 {n} 个点，两边画面都要看到手，请重来'; self.write('short', name=r['name'], n=n); return
        x = np.array([p[1] for p in r['pts']])
        if r['name'] == 'zero':
            sd, worst = self.st.learn_zero(x); span = np.ptp(x[:, :2], 0)
            if sd > 6 or span[0] < 120 or span[1] < 60:
                self.st.zero = np.zeros(3); self.write('zero_bad', n=n, sd_mm=sd, span=span.tolist())
                self.msg = f'高度抖动 {sd:.0f} 毫米，太大。确认手指全程贴纸、纸角点准，再按空格' if sd > 6 else '滑动范围太小，请滑到整张纸，再按空格'; return
            self.noise = sd; self.tap = Tap(sd); self.hist.clear(); self.play(); self.learn()
            self.write('zero', n=n, sd_mm=sd, worst_mm=worst, plane=self.st.zero.tolist(), span=np.ptp(x[:, :2], 0).tolist()); return
        px = [np.array([p[k] for p in r['pts']]) for k in (3, 4)]
        d = {'n': n, 'mean': float(np.median(x[:, 2])), 'sd': float(x[:, 2].std()), 'p10': float(np.percentile(x[:, 2], 10)), 'p90': float(np.percentile(x[:, 2], 90)),
             'x': float(np.median(x[:, 0])), 'y': float(np.median(x[:, 1])), 'gap': float(np.median([p[2] for p in r['pts']])), 'px_sd': [np.round(p.std(0), 2).tolist() for p in px]}
        self.results[r['name']] = d; self.write('level', name=LEVELS[r['name']], **d); self.msg = f"{LEVELS[r['name']]}：{d['mean']:.1f} 毫米，抖动 ±{d['sd']:.1f}"
    def play(self):
        self.stage = 'play'; self.msg = ''; self.fingers = []; self.org = None; self.count = 0
        self.synth = self.synth or Synth(); self.write('play', noise=self.noise)
    def learn(self, on=True):
        """依次摸四个纸角。中途取消就沿用原来的修正。"""
        if on: self.goal, self.seen, self.kept, self.fix, self.hold = 0, [], self.fix, None, {}
        elif self.goal is not None: self.goal, self.fix = None, self.kept
        self.fingers = []; self.org = None
    def hold_step(self, f, p):
        """手指贴着桌面停稳 0.7 秒就自动记下这个角。"""
        want = np.array(GOALS[self.goal][2], float); h = self.hold.setdefault(id(f), collections.deque()); h.append((p[0], p[1][:2].copy(), p[1][2]))
        while h and p[0] - h[0][0] > 700: h.popleft()
        q = np.array([z[1] for z in h]); mid = np.median(q, 0)
        if len(h) < 10 or p[0] - h[0][0] < 560 or max(abs(z[2]) for z in h) > 14 or np.hypot(*(mid - want)) > 60 or np.percentile(np.hypot(*(q - mid).T), 90) > 3.5: return
        self.seen.append(mid.tolist()); self.goal += 1; self.hold = {}; self.synth.play(84)
        if self.goal < 4: return
        self.goal = None; M, d = learn_fix(self.seen); self.write('fix' if M is not None else 'fix_bad', seen=np.round(self.seen, 1).tolist(), matrix=None if M is None else M.tolist(), **d); self.fingers = []
        if M is None: self.fix = self.kept; self.note = (f"偏差有 {d['before_mm']:.0f} 毫米，太大了：纸或相机动过，请按 C 重新点角", time.monotonic() + 15); return
        self.fix = M; self.note = (f"位移已校准：左右 29.7 厘米测得 {np.mean(d['width_mm']) / 10:.1f}，前后 21.0 厘米测得 {np.mean(d['depth_mm']) / 10:.1f}；最大偏差 {d['before_mm']:.0f} → {d['after_mm']:.0f} 毫米", time.monotonic() + 20)
    def main(self):
        """读数跟着正在动的那根手指。"""
        now = time.monotonic() * 1000; f = [f for f in self.fingers if now - f.pt[0] < 300]; return max(f, key=lambda f: f.active) if f else None
    def sound(self, n, why, p):
        self.write('tap', why=why, note=n, xyz=np.round(p[1], 1).tolist(), gap=round(p[2], 1), age_ms=round(time.monotonic() * 1000 - p[0]))
        if n: self.synth.play(n); self.lit = (n, time.monotonic()); self.count += 1
    def key(self, k):
        if k == ord('c'): self.stage, self.clicks, self.st, self.rec, self.results, self.msg = 'corner', [[], []], None, None, {}, ''
        elif k == ord('l') and self.stage in ('place', 'corner'):
            old = self.last_corners()
            if old:
                self.stage = 'corner'; self.clicks = old; self.msg = ''; z, m = self.last('zero'), self.last('fix'); self.solve()
                if z and self.st:
                    self.st.zero = np.array(z['plane']); self.noise = z['sd_mm']; self.tap = Tap(self.noise); self.write('zero', reused=True, sd_mm=self.noise, plane=z['plane']); self.play()
                    if m: self.fix = np.array(m['matrix']); self.write('fix', reused=True, matrix=m['matrix'])
                    else: self.learn()
            else: self.msg = '没有可用的旧点位'
        elif k in (8, 127) and self.stage == 'corner':
            i = 1 if self.clicks[1] else 0
            if self.clicks[i]: self.clicks[i].pop()
        elif k == 32:
            if self.stage == 'place': self.stage = 'corner'
            elif self.stage == 'zero' and not self.rec: self.msg = ''; self.begin('zero', 8)
        elif k == ord('z') and self.st and not self.rec: self.learn(False); self.st.zero = np.zeros(3); self.stage = 'zero'; self.msg = ''
        elif chr(k & 255) in LEVELS and self.stage == 'test' and not self.rec: self.msg = ''; self.begin(chr(k & 255), 3)
        elif k == ord('p') and self.stage in ('test', 'play') and not self.rec: self.play()
        elif k == ord('t') and self.stage == 'play': self.learn(False); self.stage = 'test'; self.msg = ''
        elif k == ord('m') and self.stage == 'play': self.learn(self.goal is None)
        elif k == ord('g') and self.stage == 'play': self.glide = not self.glide
        elif k == ord('r') and self.stage == 'play' and self.goal is None and self.main():
            p = self.main().ptr.p.copy()
            if self.org is not None: self.write('moved', right_mm=round(float(self.org[0] - p[0]), 1), away_mm=round(float(p[1] - self.org[1]), 1))
            self.org = p
    def tick(self):
        self.watch()
        for p in self.points():
            self.now3 = p; t, x = p[0], p[1]; self.hist.append((t, x[2]))
            if self.rec: self.rec['pts'].append(p)
            if self.stage != 'play': continue
            self.fingers = [f for f in self.fingers if t - f.pt[0] < 400]
            free = [f for f in self.fingers if f.pt[0] < t and np.hypot(*(f.pt[1][:2] - x[:2])) < 90]
            f = min(free, key=lambda f: np.hypot(*(f.pt[1][:2] - x[:2])), default=None)
            if f is None: f = Finger(self.noise); self.fingers.append(f)
            r = f.step(p, self.glide)
            if self.goal is not None: self.hold_step(f, p); continue
            if t - self.logged > 200: self.logged = t; self.write('track', xyh=np.round([*f.ptr.p, x[2]], 1).tolist(), gap=round(p[2], 1), key=f.ptr.key, hands=len(self.fingers))
            if r: self.sound(r[0], r[1], p)
        if self.rec and time.monotonic() > self.rec['end']: self.finish()
    def pane(self, i, w, h):
        """相机画面，叠加贴在桌面上的琴键。"""
        f = self.eyes[i].frame; v = self.st.v[i]; k = w / W
        img = np.zeros((h, w, 3), np.uint8) if f is None else cv2.resize(f, (w, h), interpolation=cv2.INTER_LINEAR)
        P = lambda u, d: [int(c) for c in np.clip(v.project([297 - u * 297 / 14, 210 - d * 210, 0]) * k, -4000, 4000)]
        Q = lambda a, b, d: np.array([P(a, 0), P(b, 0), P(b, d), P(a, d)], np.int32); over = img.copy()
        live = self.live(); hots = {f.ptr.key for f in live}
        blacks = [g for g in range(1, 14) if WHITE[g] - WHITE[g - 1] == 2]
        for g in range(14):
            if 60 + WHITE[g] in hots: cv2.fillPoly(over, [Q(g, g + 1, 1)], (70, 189, 255))
        for g in blacks: cv2.fillPoly(over, [Q(g - BLACK_HALF, g + BLACK_HALF, BLACK_DEPTH)], (70, 189, 255) if 59 + WHITE[g] in hots else (34, 19, 7))
        img = cv2.addWeighted(over, .55, img, .45, 0)
        for g in range(15): cv2.line(img, P(g, 0), P(g, 1), (218, 239, 255), 1, cv2.LINE_AA)
        for d in (0, 1): cv2.line(img, P(0, d), P(14, d), (218, 239, 255), 1, cv2.LINE_AA)
        if self.goal is not None: cv2.circle(img, tuple(int(c) for c in v.project([*GOALS[self.goal][2], 0]) * k), 12, (0, 190, 255), 3, cv2.LINE_AA)
        for f in live: cv2.circle(img, tuple(int(c * k) for c in f.pt[3 + i]), 5, (60, 60, 255), 2, cv2.LINE_AA)
        return img
    def live(self): now = time.monotonic() * 1000; return [f for f in self.fingers if now - f.pt[0] < 300]
    def keys(self, X0, Y0, KW, KH, hots, lit):
        img = np.full((760, 1280, 3), 28, np.uint8); col = lambda n, base: (140, 230, 120) if lit == n else (90, 200, 255) if n in hots else base
        for g in range(14):
            a, b = int(X0 + g * KW / 14), int(X0 + (g + 1) * KW / 14); n = 60 + WHITE[g]
            cv2.rectangle(img, (a + 1, Y0), (b - 1, Y0 + KH), col(n, (244, 240, 236)), -1); text(img, (a + b) // 2 - 14, Y0 + KH - 34, name(n), 20, (54, 82, 108))
        for g in range(1, 14):
            if WHITE[g] - WHITE[g - 1] == 2: cv2.rectangle(img, (int(X0 + (g - BLACK_HALF) * KW / 14), Y0), (int(X0 + (g + BLACK_HALF) * KW / 14), int(Y0 + BLACK_DEPTH * KH)), col(59 + WHITE[g], (57, 36, 20)), -1)
        return img
    def piano(self):
        w, h = 448, 252; now = time.monotonic() * 1000; X0, Y0, KW, KH = 20, 312, 1240, 400; m = self.main(); hot = m.ptr.key if m else None
        lit = self.lit[0] if time.monotonic() - self.lit[1] < .35 else None; state = (frozenset(f.ptr.key for f in self.live()), lit)
        if not self.bg or self.bg[0] != state: self.bg = (state, self.keys(X0, Y0, KW, KH, *state))      # 琴键变了才重画
        img = self.bg[1].copy(); S = lambda x, y: (X0 + (297 - x) / 297 * KW, Y0 + (210 - y) / 210 * KH)
        for i in (0, 1):
            img[8:8 + h, 8 + i * (w + 8):8 + i * (w + 8) + w] = self.pane(i, w, h); live = now - self.eyes[i].seen < 250
            text(img, 16 + i * (w + 8), 12, ('左' if i == 0 else '右') + ('画面  看到手' if live else '画面  没看到手'), 17, GREEN if live else YELLOW)
        if self.org is not None: cv2.drawMarker(img, tuple(int(c) for c in S(*self.org)), (200, 90, 200), cv2.MARKER_CROSS, 26, 2, cv2.LINE_AA)
        if self.goal is not None:
            for i, g in enumerate(GOALS):
                c = tuple(int(v) for v in S(*g[2])); done = i < self.goal
                cv2.circle(img, c, 26 if i == self.goal else 12, (90, 200, 60) if done else (0, 190, 255) if i == self.goal else (150, 150, 150), -1 if done else 4, cv2.LINE_AA)
        for f in self.live():
            tr = [S(*q) for t, q in f.trail if now - t < 900]
            for a, b in zip(tr, tr[1:]): cv2.line(img, tuple(map(int, a)), tuple(map(int, b)), (255, 170, 60), 2, cv2.LINE_AA)
            sx, sy = S(*f.ptr.p); c = int(np.clip(sx, X0, X0 + KW)), int(np.clip(sy, Y0, Y0 + KH))
            cv2.circle(img, c, int(14 + min(40, max(0, f.pt[1][2]) * 1.2)), (60, 60, 255), 2, cv2.LINE_AA); cv2.circle(img, c, 8, (90, 200, 60) if f.touch else (60, 60, 255), -1, cv2.LINE_AA)
        x = 930; text(img, x, 8, name(hot) if hot else '—', 54, YELLOW if hot else GRAY)
        text(img, x + 130, 20, ('碰到桌面' if m.touch else f'离桌 {max(0, m.pt[1][2]):.0f} 毫米') if m else '等两边都看到手', 24, GREEN if m and m.touch else GRAY)
        if self.org is not None and m:
            a, b = float(self.org[0] - m.ptr.p[0]) / 10, float(m.ptr.p[1] - self.org[1]) / 10
            text(img, x, 88, f"{'向右' if a >= 0 else '向左'} {abs(a):.1f} 厘米", 30); text(img, x, 128, f"{'向前' if b >= 0 else '向后'} {abs(b):.1f} 厘米", 30)
        else: text(img, x, 92, '按 R 从这里开始量移动距离', 20)
        text(img, x, 176, f"G 滑动出声：{'开' if self.glide else '关'}      R 重新量", 18, GRAY); text(img, x, 204, 'M 位移校准   Z 贴纸校零', 18, GRAY); text(img, x, 232, 'C 重新点角   T 测高度   Q 退出', 18, GRAY)
        if any(self.moved): text(img, 20, 270, '  '.join(n + '边相机可能动过' for n, m in zip('左右', self.moved) if m) + '，位置已经不准，请按 C 重新点角', 26, RED)
        elif self.goal is not None: text(img, 20, 270, f'位移校准 {self.goal + 1}/4：食指按住纸的{GOALS[self.goal][0]}（{GOALS[self.goal][1]}），停住别动，听到“叮”换下一个', 25, YELLOW)
        elif time.monotonic() < self.note[1]: text(img, 20, 272, self.note[0], 23, RED if self.fix is None else GREEN)
        else: text(img, 20, 274, '你坐的方向：左边低音，右边高音；上方是远离你的一侧', 20, GRAY)
        text(img, 20, 724, f'已响 {self.count} 次      镜头间距 {self.st.base / 10:.1f} 厘米      四角误差 {self.st.v[0].err:.1f} / {self.st.v[1].err:.1f} 像素', 18, GRAY)
        return img
    def draw(self):
        if self.stage == 'play': return self.piano()
        img = np.full((VH + 300, VW * 2, 3), 28, np.uint8); now = time.monotonic() * 1000; live = [now - e.seen < 250 for e in self.eyes]
        for i, e in enumerate(self.eyes):
            f = e.frame
            if f is not None: img[:VH, i * VW:(i + 1) * VW] = cv2.resize(f, (VW, VH), interpolation=cv2.INTER_AREA)
            at = lambda p: (int(np.clip(p[0], -3000, 3000) * VW / W) + i * VW, int(np.clip(p[1], -3000, 3000) * VH / H))
            pane = img[:VH, i * VW:(i + 1) * VW]; loc = lambda p: (at(p)[0] - i * VW, at(p)[1])
            if self.st:
                v = self.st.v[i]; cv2.polylines(pane, [np.array([loc(v.project(c)) for c in A4])], True, (80, 220, 120), 1, cv2.LINE_AA)
            for c in self.clicks[i]: cv2.drawMarker(pane, loc(c), (0, 200, 255), cv2.MARKER_CROSS, 16, 2)
            if e.tips and live[i]: cv2.circle(pane, loc(e.tips[-1][1][0]), 7, (60, 60, 255), 2, cv2.LINE_AA)
            text(img, i * VW + 10, 6, ('左' if i == 0 else '右') + f'画面   识别 {e.fps:.0f} 帧/秒   ' + (e.error or ('看到手' if live[i] else '没看到手')), 18, GREEN if live[i] and not e.error else YELLOW)
        if self.stage == 'corner' and self.mouse[1] < VH:   # 放大镜
            i, (mx, my) = min(1, self.mouse[0] // VW), self.mouse; f = self.eyes[i].frame
            if f is not None:
                x, y = int((mx % VW) * W / VW), int(my * H / VH); z = cv2.getRectSubPix(f, (60, 44), (float(x), float(y))); z = cv2.resize(z, (300, 220), interpolation=cv2.INTER_CUBIC)
                cv2.drawMarker(z, (150, 110), (0, 200, 255), cv2.MARKER_CROSS, 40, 1); img[VH + 40:VH + 260, VW * 2 - 320:VW * 2 - 20] = z
        y = VH + 14; T = lambda s, size=24, c=(255, 255, 255): text(img, 20, y, s, size, c)
        if self.stage == 'place':
            T('第 1 步  摆好相机，桌上平放一张 A4 纸，长边横着', 28, YELLOW); y += 50
            T('两个镜头相距约 12 厘米，离桌面 5 厘米以上，离纸中心约 40 厘米，对着纸。固定好，之后不能再碰。', 20); y += 34
            T('两边都要看到整张纸，伸手时上方都显示「看到手」。摆好后按空格。', 20); y += 34
            T('相机和纸都没动过，可以按 L 直接用上次的点位。', 20, GREEN)
        elif self.stage == 'corner':
            i = 0 if len(self.clicks[0]) < 4 else 1
            T(f'第 2 步  点{"左" if i == 0 else "右"}边画面里 A4 纸的四个角（{len(self.clicks[i])}/4）', 28, YELLOW); y += 50
            T('先把手拿开。右下角有放大镜，十字对准纸角再点。', 20); y += 34; T('点错按退格键。相机和纸都没动过，可以按 L 直接用上次的点位。', 20)
        elif self.stage == 'zero':
            T('第 3 步  食指贴着纸，慢慢滑过整张纸', 28, YELLOW); y += 50
            T('先把食指贴在纸上，按空格开始，8 秒内不要抬起，四角和中间都滑到。', 20); y += 34
        elif self.stage == 'test':
            fresh = self.now3 and now - self.now3[0] < 300
            T('测高度', 28, YELLOW)
            text(img, 330, VH + 2, f'{self.now3[1][2]:6.1f} 毫米' if fresh else '等待两边都看到手', 46, GREEN if fresh else GRAY); y += 54
            T('食指放稳后按键，各停 3 秒：  1 贴着纸面    2 隔一部手机    3 隔手机再加一本书', 20); y += 32
            T('P 回到钢琴      Z 重新贴纸校零      C 重新标定      Q 退出', 18, GRAY); y += 32
            for k, d in self.results.items(): T(f"{LEVELS[k]}：{d['mean']:.1f} 毫米   抖动 ±{d['sd']:.1f}", 20, GREEN); y += 28
            h = list(self.hist)[-200:]
            if len(h) > 1:
                x0, y0 = VW * 2 - 420, VH + 270; cv2.line(img, (x0, y0), (x0 + 400, y0), (90, 90, 90), 1)
                pts = [(int(x0 + 400 - (h[-1][0] - t) / 15), int(y0 - np.clip(v, -5, 60) * 3)) for t, v in h if h[-1][0] - t < 6000]
                cv2.polylines(img, [np.array(pts)], False, (120, 230, 140), 2, cv2.LINE_AA); text(img, x0, VH + 64, '最近 6 秒的高度', 16, GRAY)
        if self.st: text(img, 20, VH + 270, f'算出的镜头间距 {self.st.base / 10:.1f} 厘米（用尺量一下对不对）   视角 {self.st.fov[0]:.0f}°/{self.st.fov[1]:.0f}°   四角误差 {self.st.v[0].err:.1f} / {self.st.v[1].err:.1f} 像素', 18, GRAY)
        if self.st and any(self.moved) and not self.rec: self.msg = '相机动过了，请按 C 重新点角'
        if self.rec: text(img, 20, VH + 232, f"正在采集，保持住…  还剩 {max(0, self.rec['end'] - time.monotonic()):.0f} 秒   已采 {len(self.rec['pts'])} 点", 26, RED)
        elif self.msg: text(img, 20, VH + 232, self.msg, 24, RED if self.stage != 'test' else GREEN)
        return img
    def run(self):
        name = 'desk stereo test'; cv2.namedWindow(name, cv2.WINDOW_AUTOSIZE | cv2.WINDOW_GUI_NORMAL); cv2.setMouseCallback(name, self.click); self.write('start')
        try:
            shown = 0
            while True:
                self.tick()
                if time.monotonic() - shown > .03: shown = time.monotonic(); cv2.imshow(name, self.draw())
                k = cv2.waitKey(4)
                if k >= 0:
                    k &= 255; k = ord(chr(k).lower()) if k < 128 else k
                    if k in (ord('q'), 27): break
                    self.key(k)
                try:
                    if cv2.getWindowProperty(name, cv2.WND_PROP_VISIBLE) < 1: break
                except cv2.error: break      # 最后一个窗口已被点关闭
        finally:
            for e in self.eyes: e.close()
            if self.synth: self.synth.close()
            self.write('stop'); self.log.close(); cv2.destroyAllWindows()

# ---------- 自检 ----------
def selftest():
    rng = np.random.default_rng(2)
    def cam(x, fov, el=42, dist=450):
        a = math.radians(el); eye = np.array([148.5 + x, 105 + dist * math.cos(a), -dist * math.sin(a)]); f = np.array([148.5, 105, 0]) - eye; f /= np.linalg.norm(f)
        r = np.cross(f, [0, 0, -1.]); r /= np.linalg.norm(r); R = np.stack([r, np.cross(f, r), f]); v = View.__new__(View)
        v.K = np.array([[focal(fov), 0, W / 2], [0, focal(fov), H / 2], [0, 0, 1]]); v.R, v.t, v.eye = R, -R @ eye, eye; return v
    for fov in (67.2, 74):
        a, b = cam(-60, fov), cam(60, fov); s = Stereo([a.project(p) for p in A4[[2, 0, 3, 1]]], [b.project(p) for p in A4])
        assert abs(s.base - 120) < 1.5, (fov, s.base, s.fov)
        for p in ([40, 30, 0], [150, 100, -10], [260, 190, -25]):
            x, g = s.tip(a.project(p), b.project(p)); assert np.abs(x - [p[0], p[1], -p[2]]).max() < .8 and g < .5, (p, x)
    for el in (8, 14, 22, 30, 42, 60):                         # 从贴近桌面到高处、从正对到斜看都不能认错角
        for x in (-320, -200, -60, 60, 200, 320):
            c = cam(x, 67.2, el); q = np.array([c.project(p) for p in A4]); assert np.allclose(assign(order(q[[2, 0, 3, 1]]), 67.2).pts, q), (el, x)
    sep = []
    for _ in range(40):
        a, b = cam(-60, 67.2), cam(60, 67.2); s = Stereo([a.project(p) + rng.normal(0, 1, 2) for p in A4], [b.project(p) + rng.normal(0, 1, 2) for p in A4])
        see = lambda p: s.raw(a.project(p) + rng.normal(0, 1.5, 2), b.project(p) + rng.normal(0, 1.5, 2))[0]
        s.learn_zero([see([x, y, 0]) for x, y in zip(rng.uniform(20, 277, 150), rng.uniform(20, 190, 150))])
        def lev(h): return [s.tip(a.project([150, 100, -h]) + rng.normal(0, 1.5, 2), b.project([150, 100, -h]) + rng.normal(0, 1.5, 2))[0][2] for _ in range(80)]
        sep.append([np.median(lev(h)) for h in (0, 8, 20)] + [np.std(lev(0))])
    m = np.array(sep); print('模拟 0/8/20 毫米测得中值 %s，单帧抖动 %.1f 毫米' % (np.round(m[:, :3].mean(0), 1), m[:, 3].mean())); assert np.abs(m[:, :3].mean(0) - [0, 8, 20]).max() < 1.2
    t = Tap(1.); hs = [0] * 5 + [4, 9, 14, 15, 14, 9, 3, 0, 0, 0] * 5 + [6, 5, 6, 5] * 5; assert sum(t.step(i * 30 + 1, h) for i, h in enumerate(hs)) == 5
    assert note(296, 40) == 60 and note(1, 40) == 83 and note(297 - 297 / 14, 180) == 61 and note(297 - 3 * 297 / 14, 180) in (64, 65) and note(400, 0) is None and note(297 - 297 / 14, 80) in (60, 62)
    q = [(0, [np.array([0., 0]), np.array([600., 0])]), (30, [np.array([630., 0]), np.array([30., 0])])]; m = near(q, 10, None)
    assert np.allclose(m, [[10, 0], [610, 0]]) and near(q, 40, None) is None
    ptr = Pointer(); ks = [ptr.step(i * 28 + 1, [297 - 297 / 14 * 3 + math.sin(i) * .8, 60]) for i in range(80)]; assert len(set(ks)) == 1, ks      # 停在 E/F 缝上不跳
    ptr = Pointer(); ks = [ptr.step(i * 28 + 1, [290 - i * 2.4, 60]) for i in range(120)]; assert [k for i, k in enumerate(ks) if i == 0 or k != ks[i - 1]] == [60 + w for w in WHITE], ks   # 从左滑到右按顺序经过 14 个白键
    ptr = Pointer(); ks = [ptr.step(i * 28 + 1, [297 - 297 / 14, 20 + i * 2]) for i in range(80)]; assert ks[0] in (60, 62) and ks[-1] == 61
    G = np.array([g[2] for g in GOALS], float); M, d = learn_fix(G * [1.03, .95] + [6, -11] + rng.normal(0, 1, (4, 2)))
    assert M is not None and d['after_mm'] < 3 and np.abs(M @ [150 * 1.03 + 6, 100 * .95 - 11, 1] - [150, 100]).max() < 2.5, d
    assert learn_fix(G + [70, 0])[0] is None and learn_fix(G * .7)[0] is None and learn_fix(G[::-1])[0] is None
    print('自检通过')

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('--selftest', action='store_true'); ap.add_argument('--cams', nargs=2, default=['/dev/video0', '/dev/video2']); o = ap.parse_args()
    if o.selftest: selftest()
    elif not os.path.isfile(MODEL): sys.exit('找不到手部模型，请看 README：' + MODEL)
    else: App(o.cams).run()
