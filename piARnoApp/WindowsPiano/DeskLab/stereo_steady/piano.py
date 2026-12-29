"""双目桌面钢琴：两台 USB 相机 + 一张 A4 纸，用食指在桌面上弹两个八度。图像只在内存里处理，不保存。"""
from functools import lru_cache
from concurrent.futures import ThreadPoolExecutor
import argparse, collections, glob, json, math, os, subprocess, sys, threading, time
os.environ.setdefault('OPENCV_VIDEOIO_MSMF_ENABLE_HW_TRANSFORMS', '0')      # 必须在导入 cv2 之前
import cv2
import numpy as np
import guide, strike

W, H = 1280, 720
A4 = np.array([[0, 0, 0], [297, 0, 0], [297, 210, 0], [0, 210, 0]], float)
HERE = os.path.dirname(os.path.abspath(__file__))
MODEL = os.environ.get('HAND_MODEL') or os.path.join(os.path.dirname(HERE), '2026-12-26', 'hand_landmarker.task')
WIN = sys.platform == 'win32'
FONTS = ['C:/Windows/Fonts/msyhbd.ttc', 'C:/Windows/Fonts/msyh.ttc', 'C:/Windows/Fonts/simhei.ttf', 'C:/Windows/Fonts/simsun.ttc'] if WIN else [
    '/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc', '/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc', '/usr/share/fonts/truetype/wqy/wqy-microhei.ttc']
FONT = next((f for f in FONTS if os.path.isfile(f)), None)
BACKENDS = [('DSHOW', cv2.CAP_DSHOW), ('MSMF', cv2.CAP_MSMF)] if WIN else [('V4L2', cv2.CAP_V4L2)]
def cameras():
    """可以选的相机编号。Windows 没有可靠的枚举方法，直接给前 8 个编号轮流试。"""
    if WIN: return list(range(8))
    ok = []
    for d in glob.glob('/dev/video*'):
        try:
            with open(f'/sys/class/video4linux/{os.path.basename(d)}/index') as f: ok += [d] * (f.read().strip() == '0')
        except OSError: pass
    return sorted(ok, key=lambda d: int(d[10:])) or ['/dev/video0', '/dev/video2']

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
    @lru_cache(maxsize=512)
    def key_pixel(self, u, depth, width):
        # This View is immutable. A newly calibrated camera gets a different cache key.
        pos = self.project([297 - u * 297 / 14, 210 - depth * 210, 0])
        return tuple(int(c) for c in np.clip(pos * (width / W), -4000, 4000))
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

class Bounce:
    """碰一下就弹起：触桌的瞬间常落在两帧之间，看不到“停在桌上”。用下落和回弹两条线推算是否到过桌面。"""
    SPEED = np.arange(.12, .52, .04)                      # 毫米/毫秒
    def __init__(self, noise, up): self.noise, self.up, self.arc = noise, up, collections.deque(maxlen=7)
    def step(self, t, x):
        if self.arc and not 0 < t - self.arc[-1][0] <= 90: self.arc.clear()
        self.arc.append((t, x[2], x)); a = [p for p in self.arc if t - p[0] <= 330]
        if len(a) < 4 or x[2] < a[-2][1] + 1: return None
        h = np.array([p[1] for p in a]); i = len(h) - 1 - int(np.argmin(h[::-1])); low = h[i]
        if i < 2 or i == len(h) - 1 or len(h) - 1 - i > 2 or not -5 <= low <= 8 or x[2] < low + max(2.5, 1.5 * self.noise): return None
        k = int(np.argmax(h[:i])); top = h[k]
        if top < max(self.up, low + 6) or i - k < 1 or t - a[i][0] > 110: return None
        b = a[k:]; ts = np.array([p[0] for p in b]) - a[i][0]; hs = h[k:]
        if np.sum(hs < .7 * top) < 2 or np.hypot(*np.ptp([p[2][:2] for p in b[max(0, i - k - 1):]], axis=0) / (9, 16)) > 1.2: return None
        t0 = np.arange(ts[max(0, i - k - 1)], ts[-1] + 1, 4.)[:, None, None]; fit = np.minimum(top, self.SPEED[None, :, None] * np.abs(ts - t0))
        e = np.sqrt(((fit - hs) ** 2).mean(-1)); j = np.unravel_index(int(np.argmin(e)), e.shape)
        if e[j] > max(1.8, 1.1 * self.noise): return None
        return a[i][0] + float(t0[j[0], 0, 0]), a[i][2]

class Finger:
    """One continuous track. Only accepted observations can move or sound a key."""
    quick = True                                          # 关掉就是 V3.1 的判断，replay.py 用来对比
    def __init__(self, noise):
        self.noise = noise
        self.ptr, self.tap = Pointer(), Tap(noise)
        self.bounce = Bounce(noise, self.tap.up)
        self.trail = collections.deque(maxlen=30)
        self.pt = self.candidate = self.aim = None
        self.sung = self.slide = self.contact = None
        self.touch = False
        self.reason = ''
        self.lock_until = 0.
        self.onset = None
        self.before = None
        self.contiguous = False
        self.last_strike = None
        self.path = ''

    @staticmethod
    def invalid(x, gap):
        if not all(map(math.isfinite, (*x, gap))): return 'nonfinite'
        if not (-12 <= x[0] <= 309 and -25 <= x[1] <= 235): return 'outside'
        if not (-10 <= x[2] <= 160): return 'height'
        if gap > 15: return 'rays'
        return ''

    def check(self, p):
        t, x, gap = p[:3]
        reason = self.invalid(x, gap)
        if reason:
            self.candidate = None
            return reason
        if self.pt is None:
            return ''
        dt = t - self.pt[0]
        if dt <= 0: return 'duplicate'
        if dt > 150:
            self.__init__(self.noise)
            return ''
        dx, dy, dz = x - self.pt[1]
        # A moving hand can travel further between frames at low FPS. A large
        # relocation must persist at the new position before taking over.
        limit = min(56., 22. + .48 * dt)
        if gap > 10: limit *= .65
        if math.hypot(dx, dy) > limit:
            old, self.candidate = self.candidate, p
            if old is None or not 0 < t - old[0] <= 110 or math.dist(x[:2], old[1][:2]) > limit:
                return 'jump'
            self.__init__(self.noise)    # never transfer an armed click to another track
        self.candidate = None
        return ''

    def observe(self, p):
        t, x = p[:2]
        self.pt = p
        self.ptr.step(t, x[:2])
        self.trail.append((t, self.ptr.p.copy()))

    @staticmethod
    def close(a, b):
        return abs(a[0] - b[0]) <= 9 and abs(a[1] - b[1]) <= 16

    def step(self, p, glide):
        self.reason = self.check(p)
        if self.reason:
            self.before = None
            self.contiguous = False
            self.bounce.arc.clear()
            return
        t, x = p[:2]
        h = x[2]
        prev = self.pt
        key = self.ptr.key
        # Arm the position only after two nearby observations agree. Keep it
        # during the descent, release on a deliberate move or a new lift.
        if self.aim and (t - self.aim[0] > 125 or not self.close(x, self.aim[1])):
            self.aim = None
        if self.tap.armed and prev and not self.aim and key is not None:
            if (prev[1][2] - h > 1 and t - prev[0] <= 95 and self.close(x, prev[1])
                    and key == note(*prev[1][:2]) and len(self.trail) >= 2
                    and key == note(*self.trail[-2][1]) and self.close(prev[1], self.trail[-2][1])):
                self.aim = t, prev[1], key
        if self.tap.armed and prev and h > prev[1][2] + 2:
            self.aim = None
        self.observe(p)
        if self.contact is not None and not self.close(x, self.contact):
            self.tap.low = self.contact = None
        was = self.tap.held
        start = self.tap.low
        clean = bool(self.aim and prev and t - prev[0] <= 80 and max(p[2], prev[2]) <= 7.5)
        # Extra paths need three aligned observations on the same key. A
        # rejected point or long frame gap invalidates that evidence.
        first = self.before
        self.before = prev if self.contiguous else None
        self.contiguous = True
        consistent = (first is not None and prev is not None and key is not None
                      and 12 <= t - prev[0] <= 75 and 12 <= prev[0] - first[0] <= 75
                      and max(first[2], prev[2], p[2]) <= 6.
                      and self.close(first[1], prev[1]) and self.close(prev[1], x)
                      and self.close(first[1], x)
                      and note(*first[1][:2]) == note(*prev[1][:2]) == note(*x[:2]) == key)
        repeat = (consistent and was and self.last_strike is not None
                  and 45 <= t - self.last_strike[0] <= 450 and self.last_strike[1] == key)
        hit = self.tap.step(t, h, clean, repeat, consistent)
        self.touch = self.tap.held and h < self.tap.up
        self.contact = x if self.tap.low is not None else None
        if not self.tap.held:
            self.sung = self.slide = None
            self.lock_until = 0.
        if self.aim and (self.tap.armed or hit or t < self.lock_until):
            self.ptr.key = self.aim[2]
        elif self.tap.held:
            self.aim = None
        if not was and self.tap.held:
            self.sung = self.ptr.key
            self.lock_until = t + 75
            self.slide = None
            if hit:
                self.onset = start[0] if start and t - start[0] <= 110 else t
                self.last_strike = t, self.sung
                self.path = 'direct' if self.onset == t else 'confirmed'
                return self.sung, 'tap'
        if p[2] > 6: self.bounce.arc.clear()               # 两边视线对不拢的点不能当证据
        turn = self.bounce.step(t, x) if self.quick and p[2] <= 6 else None
        if turn and not self.touch and (self.last_strike is None or turn[0] - self.last_strike[0] >= 130):
            n = note(*turn[1][:2])
            if n is not None:
                self.tap.armed, self.tap.held, self.tap.low = False, True, None      # 重新抬够才能再响
                self.onset, self.last_strike, self.sung, self.path = turn[0], (t, n), n, 'bounce'
                return n, 'tap'
        # No sound on initial acquisition at desk level. A deliberate glide
        # needs a stable new key and continued contact, even with G enabled.
        k = self.ptr.key
        if not (glide and self.touch and h <= self.tap.near and t >= self.lock_until
                and k is not None and k != self.sung and k == note(*x[:2])):
            self.slide = None
        elif not self.slide or self.slide[0] != k or t - self.slide[1] > 110:
            self.slide = k, t
        elif t - self.slide[1] >= 12:
            self.onset = self.slide[1]
            self.sung, self.slide = k, None
            self.path = 'glide'
            return k, 'glide'


class Steady:
    """只给画面用的平滑：手指停住时压住识别抖动，动起来马上放开。不参与选键和敲击。"""
    def __init__(self, rest=1., follow=.03): self.rest, self.follow, self.t = rest, follow, None
    def step(self, t, q):
        q = np.asarray(q, float)
        if self.t is None or not 0 <= t - self.t < 200: self.t, self.p, self.v = t, q.copy(), np.zeros_like(q); return self.p
        if t == self.t: return self.p
        dt, self.t = (t - self.t) / 1000, t; k = lambda f: 1 / (1 + 1 / (2 * math.pi * f * dt))
        self.v = self.v + k(1.5) * ((q - self.p) / dt - self.v); self.p = self.p + k(self.rest + self.follow * float(np.linalg.norm(self.v))) * (q - self.p)
        return self.p

class Preview:
    """Reject isolated large image jumps without feeding screen points back to stereo."""
    def __init__(self):
        self.last = self.pending = None

    def point(self, t, tips):
        if not tips:
            self.pending = None
            return None
        q = tips[0]
        if self.last:
            dt = t - self.last[0]
            if dt <= 0: return self.last
            limit = min(160., 55. + 1.4 * dt)
            if dt <= 140 and math.dist(q, self.last[1]) > limit:
                if self.pending is None or (t - self.pending[0] > 100 or math.dist(q, self.pending[1]) > limit):
                    self.pending = t, q
                    return self.last
                if t == self.pending[0]: return self.last
        self.pending = None
        self.last = t, q
        return self.last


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
    """Two near-table observations to press, two lifted observations to rearm."""
    def __init__(self, noise=1.):
        self.down = max(3.5, 2.2 * noise)
        # Keep hysteresis even after a noisy zero sweep. Cap a modestly
        # elevated release threshold; do not force 10 mm for very noisy setups.
        self.up = max(8., min(4.5 * noise, max(10., self.down + 4.)))
        self.near = min(self.up - 1., self.down + 2.)
        self.reset()

    def reset(self):
        self.armed = self.held = False
        self.last = self.low = self.high = None
        self.prior = self.previous = None

    def step(self, t, h, clean=False, repeat=False, approach=False):
        if self.last is not None and not 0 < t - self.last <= 150:
            self.reset()
        first, last = self.prior, self.previous
        self.prior, self.previous, self.last = last, h, t
        if h >= self.up:
            self.low = None
            if self.high is None:
                self.high = t
            # Between repeated taps a single peak may be the only frame above
            # release. Require a measured upward slope, never a flat-to-high spike.
            rising = (repeat and first is not None and first <= self.down
                      and last >= .45 * self.up and last - first >= 2.5 and h - last >= 2.5)
            if (rising or t - self.high >= 12 or (first is not None and
                    first <= self.down and self.near < last < h - 1.5)):
                self.armed, self.held = True, False
            return False
        self.high = None
        if h > self.near:
            self.low = None
            return False
        if self.held:
            return False
        # A clean, continuous approach already supplies two pieces of evidence.
        # Do not add another frame to an unambiguous strike.
        if (clean and self.armed and first is not None and first >= self.up
                and first - last >= 2 and self.down < last
                and (last <= min(10., self.up + 1) or
                     (approach and last <= 16. and first - last >= 3.
                      and last - h <= 3.5 * (first - last)))
                and -4 <= h <= self.down and last - h >= 1.5):
            self.armed, self.held, self.low = False, True, None
            return True
        if self.low is None or t - self.low[0] > 110:
            self.low = t, h
            return False
        if t - self.low[0] < 12:
            return False
        if min(h, self.low[1]) > self.down:
            self.low = t, h
            return False
        hit = self.armed
        self.armed, self.held, self.low = False, True, None
        return hit


# ---------- 采集和识别 ----------
class Eye:
    opening = threading.Lock()                 # 两台同时打开时驱动容易冲突，排队开
    def __init__(self, dev, backend=0, exposure=None):
        self.exposure, self.applied, self.exposure_ok, self.sink = exposure, None, True, None      # 曝光 None 为自动，-7 表示 1/128 秒
        self.backend = BACKENDS[backend % len(BACKENDS)]; self.dev, self.stop, self.frame, self.stamp = dev, False, None, 0
        self.tips, self.seen, self.fps, self.error = collections.deque(maxlen=40), 0, 0, ''
        self.result = (0., (), 0., None)   # frame time, points, detector cost, that very frame. One publication per camera.
        self.cond = threading.Condition(); self.th = [threading.Thread(target=f, daemon=True) for f in (self.grab, self.infer)]
        for t in self.th: t.start()
    def grab(self):
        with Eye.opening:
            c = cv2.VideoCapture(self.dev, self.backend[1]); mj = cv2.VideoWriter_fourcc(*'MJPG')
            c.set(cv2.CAP_PROP_FOURCC, mj); c.set(3, W); c.set(4, H); c.set(5, 60)
            if WIN: c.set(cv2.CAP_PROP_FOURCC, mj); c.set(cv2.CAP_PROP_BUFFERSIZE, 1)     # DSHOW 改分辨率后可能丢掉 MJPG
        if not c.isOpened(): self.error = '打不开这台相机'; c.release(); return
        bad = 0
        while not self.stop:
            if self.exposure != self.applied: self.expose(c)
            ok, f = c.read()
            if not ok or f.shape[:2] != (H, W):
                bad += 1; self.error = f'画面是 {f.shape[1]}x{f.shape[0]}，要 1280x720' if ok else '没有画面'; time.sleep(.05)
                if bad > 100: break
                continue
            bad = 0; self.error = ''; now = time.perf_counter() * 1000; t = -1 if WIN else c.get(cv2.CAP_PROP_POS_MSEC)      # 只有 V4L2 给的是采集时刻
            with self.cond: self.frame, self.stamp = f, t if 0 <= now - t < 500 else now; self.cond.notify()
        c.release()
    def expose(self, c):
        """只在采集线程里改。DSHOW、MSMF 用 2 的幂次秒，V4L2 用 100 微秒。"""
        e = self.applied = self.exposure
        if e is None: self.exposure_ok = bool(c.set(cv2.CAP_PROP_AUTO_EXPOSURE, 1 if WIN else 3)); return
        c.set(cv2.CAP_PROP_AUTO_EXPOSURE, 0 if WIN else 1); self.exposure_ok = bool(c.set(cv2.CAP_PROP_EXPOSURE, e if WIN else 1e4 * 2 ** e))
    def infer(self):
        import mediapipe as mp
        from mediapipe.tasks.python import BaseOptions, vision
        with open(MODEL, 'rb') as f: model = f.read()          # 直接给内容，Windows 中文路径也能用
        net = vision.HandLandmarker.create_from_options(vision.HandLandmarkerOptions(
            base_options=BaseOptions(model_asset_buffer=model), running_mode=vision.RunningMode.VIDEO, num_hands=1))
        last, mark, n = 0, time.perf_counter(), 0
        while not self.stop:
            with self.cond:
                if self.stamp <= last: self.cond.wait(.2)
                if self.stamp <= last: continue
                f, t = self.frame, self.stamp
            t = max(t, last + 1); last = t
            started = time.perf_counter()
            r = net.detect_for_video(mp.Image(image_format=mp.ImageFormat.SRGB, data=cv2.cvtColor(f, cv2.COLOR_BGR2RGB)), int(t))
            c = [np.array([h[8].x * W, h[8].y * H]) for h in r.hand_landmarks if 0 < h[8].x < 1 and 0 < h[8].y < 1]
            self.result = (t, tuple(c), (time.perf_counter() - started) * 1000, f)
            if c: self.tips.append((t, c)); self.seen = t
            if self.sink is not None: self.sink.append(self.sample(f, t, r))
            n += 1
            if time.perf_counter() - mark > 1: self.fps = n / (time.perf_counter() - mark); n, mark = 0, time.perf_counter()
        net.close()
    @staticmethod
    def sample(f, t, r):
        """[帧时刻, 识别完成时刻, 21 个关节像素坐标或 None, 指尖清晰度, 指尖亮度]"""
        hand = next((h for h in r.hand_landmarks if 0 < h[8].x < 1 and 0 < h[8].y < 1), None); done = round(time.perf_counter() * 1000, 1)
        if hand is None: return [round(t, 1), done, None, None, None]
        x, y = int(hand[8].x * W), int(hand[8].y * H); g = cv2.cvtColor(f[max(0, y - 32):y + 32, max(0, x - 32):x + 32], cv2.COLOR_BGR2GRAY)
        return [round(t, 1), done, [[round(p.x * W, 1), round(p.y * H, 1)] for p in hand], round(float(cv2.Laplacian(g, cv2.CV_64F).var())), round(float(g.mean()))]
    def close(self):
        self.stop = True
        with self.cond: self.cond.notify_all()
        for t in self.th: t.join(3)

class Synth:
    RATE = 44100
    def __init__(self):
        self.voices, self.lock, self.run = [], threading.Lock(), True
        self.out = None
        if WIN: self.out = self.portaudio(); return
        try: self.out = subprocess.Popen(['pacat', '--raw', '--format=s16le', '--channels=1', f'--rate={self.RATE}', '--latency-msec=30'], stdin=subprocess.PIPE, stderr=subprocess.DEVNULL)
        except OSError: return
        threading.Thread(target=self.loop, daemon=True).start()
    def portaudio(self):
        """先用延迟低的 WASAPI，不行再用系统默认；都不行就无声运行。"""
        tries = [{}]
        try:
            import sounddevice as sd
            for a in sd.query_hostapis():
                if 'WASAPI' in a['name'] and a['default_output_device'] >= 0: tries.insert(0, dict(device=a['default_output_device'], extra_settings=sd.WasapiSettings(auto_convert=True)))
        except Exception as e: print('audio', e, file=sys.stderr); return None
        def fill(out, n, *_): out[:, 0] = np.clip(self.mix(n), -1, 1)
        for k in tries:
            try: o = sd.OutputStream(samplerate=self.RATE, channels=1, dtype='float32', latency='low', callback=fill, **k); o.start(); return o
            except Exception as e: print('audio', k, e, file=sys.stderr)
        return None
    def play(self, n):
        t = np.arange(int(self.RATE * 1.4)) / self.RATE; f = 440 * 2 ** ((n - 69) / 12)
        s = sum(a * np.sin(2 * np.pi * f * k * t) * np.exp(-t * (2.5 + 1.5 * k)) for k, a in ((1, 1), (2, .5), (3, .25), (4, .12)))
        with self.lock: self.voices = self.voices[-7:] + [[s * np.minimum(1, t / .004) * .22, 0]]
    def mix(self, n):
        m = np.zeros(n)
        with self.lock:
            for v in self.voices: c = v[0][v[1]:v[1] + n]; m[:len(c)] += c; v[1] += n
            self.voices = [v for v in self.voices if v[1] < len(v[0])]
        return m
    def loop(self):
        while self.run:
            try: self.out.stdin.write((np.clip(self.mix(441), -1, 1) * 32000).astype('<i2').tobytes()); self.out.stdin.flush()
            except (OSError, ValueError): break
    def close(self):
        self.run = False
        if self.out: (self.out.close if WIN else self.out.terminate)()

# ---------- 界面 ----------
@lru_cache(maxsize=32)
def ui_font(size):
    from PIL import ImageFont
    return ImageFont.truetype(FONT, size)
_text = {}
def text(img, x, y, s, size=22, color=(255, 255, 255)):
    from PIL import Image, ImageDraw, ImageFont
    k = (s, size, color)
    if k not in _text:
        if len(_text) > 300: _text.clear()
        f = ui_font(size); b = f.getbbox(s); m = Image.new('L', (max(1, b[2] + 2), b[3] + 4)); ImageDraw.Draw(m).text((0, 0), s, 255, font=f)
        _text[k] = np.asarray(m, np.float32)[..., None] / 255
    a = _text[k]; h, w = min(a.shape[0], img.shape[0] - y), min(a.shape[1], img.shape[1] - x)
    if h > 0 and w > 0:
        r = img[y:y + h, x:x + w]; r[:] = (r * (1 - a[:h, :w]) + np.array(color[::-1], np.float32) * a[:h, :w]).astype(np.uint8)

GREEN, YELLOW, RED, GRAY = (120, 230, 140), (255, 210, 80), (255, 110, 100), (170, 180, 190)
LEVELS = {'1': '贴着纸面', '2': '隔一部手机', '3': '隔手机再加一本书'}
VW, VH = 640, 360

class App:
    dots, ring = (Steady(), Steady()), Steady(1., .05)
    sensor = fusion = guide = exposure = None; unheard = 0; shift = (None, None)
    BUTTON = (400, 364, 262, 38)
    def __init__(self, devs, backend=0, exposure=None):
        self.exposure = exposure
        self.devs, self.backend = list(devs), backend; self.eyes = [Eye(d, backend, exposure) for d in devs]; self.stage = 'place'; self.clicks = [[], []]; self.mouse = (0, 0)
        self.st = None; self.msg = ''; self.used = 0; self.now3 = None; self.hist = collections.deque(maxlen=300)
        self.rec = None; self.results = {}; self.noise = 1.5; self.tap = Tap(1.5); self.synth = None; self.lit = (None, 0); self.count = 0
        self.fingers = []; self.org = None; self.glide = False; self.bg = None
        self.preview = [Preview(), Preview()]; self.dots, self.ring = (Steady(), Steady()), Steady(1., .05)
        self.pair_log = []
        self.fix = None; self.goal = None; self.seen = []; self.hold = {}; self.note = ('', 0)
        self.checks = ThreadPoolExecutor(max_workers=1, thread_name_prefix='desk-reference')
        self.pending = None
        self.shown_stamp = [0., 0., 0.]
        self.costs = [[], []]
        self.measured_stamp = [0., 0.]
        self.last_stats = time.perf_counter()
        self.samples = []
        self.stats_text = '单手低延迟  等待指尖'
        self.drift = []; self.moved = [False, False]; self.look = 0; self.logged = 0
        self.log = open(os.path.join(HERE, 'results.jsonl'), 'a', encoding='utf-8')
    def reopen(self, which):
        """换相机、换驱动或左右互换后重新打开，并记住选择。"""
        for i in which: self.eyes[i].close()
        for i in which: self.eyes[i] = Eye(self.devs[i], self.backend, self.exposure)
        self.remember()
    def remember(self):
        with open(os.path.join(HERE, 'settings.json'), 'w', encoding='utf-8') as f: json.dump({'cams': self.devs, 'backend': self.backend, 'exposure': self.exposure}, f)
    def swap_camera(self, i):
        c = [d for d in cameras() if d != self.devs[1 - i]] or [self.devs[i]]
        self.devs[i] = c[(c.index(self.devs[i]) + 1) % len(c)] if self.devs[i] in c else c[0]; self.reopen([i])
    @staticmethod
    def check_views(st, drift, frames):
        # Keep the slow optical-flow check off the display & event loop.
        if not drift:
            return [Drift(f, v) for f, v in zip(frames, st.v)], None
        return drift, [(d.check(f), d.shift) for d, f in zip(drift, frames)]
    def watch(self):
        if self.pending is not None:
            st, task = self.pending
            if not task.done(): return
            self.pending = None
            if self.st is st:
                try:
                    self.drift, result = task.result()
                except cv2.error as e:
                    self.write('drift_error', message=str(e))
                    self.drift = []
                    return
                if result: self.shift = tuple(q for _, q in result)
                for i, (changed, shift) in enumerate(result or []):
                    if changed and not self.moved[i]:
                        self.write('camera_moved', side='左右'[i], shift_px=round(shift, 1) if shift is not None else None)
                    self.moved[i] = changed
        if self.st is None or time.perf_counter() - self.look < 1: return
        frames = tuple(e.frame for e in self.eyes)
        if any(f is None for f in frames): return
        self.look = time.perf_counter()
        self.pending = self.st, self.checks.submit(self.check_views, self.st, self.drift, frames)
    def measured(self):
        # Age of what was actually drawn, including repeated frames. Excludes USB and screen scanout.
        end = time.perf_counter()
        if self.stage != 'play':
            self.last_stats = end
            self.samples.clear()
            self.costs = [[], []]
            return
        age = [end * 1000 - t if t > 0 else None for t in self.shown_stamp]
        self.samples.append(age)
        if end - self.last_stats < 2.: return
        info = {}
        labels = []
        for j, name in enumerate(('left', 'right', 'keyboard')):
            s = [a[j] for a in self.samples if a[j] is not None]
            q = [round(float(x), 1) for x in np.percentile(s, [50, 95])] if s else [None, None]
            labels.append(str(round(q[0])) if s else '--')
            info[name] = dict(visible=len(s), age50_ms=q[0], age95_ms=q[1])
        if any(x != '--' for x in labels):
            self.stats_text = f'单手  取帧到绘制（毫秒） 左 {labels[0]}   右 {labels[1]}   琴区 {labels[2]}'
        else: self.stats_text = '单手低延迟  等待指尖'
        self.write('latency', frames=len(self.samples), draw_fps=round(len(self.samples)/(end-self.last_stats),1),
                   inference_fps=[round(e.fps,1) for e in self.eyes],
                   inference50_ms=[round(float(np.median(cost)),1) if cost else None for cost in self.costs], **info)
        self.costs = [[], []]
        self.last_stats = end
        self.samples.clear()
    def write(self, kind, **d):
        self.log.write(json.dumps({'time': time.strftime('%F %T'), 'kind': kind, **d}, ensure_ascii=False) + '\n'); self.log.flush()
    def click(self, ev, x, y, *_):
        self.mouse = (x, y); bx, by, bw, bh = self.BUTTON
        if ev == cv2.EVENT_LBUTTONDOWN and self.stage == 'play' and self.goal is None and bx <= x < bx + bw and by <= y < by + bh:
            self.stop_guide('button') if self.guide else self.start_guide('button'); return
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
        now = [str(d) for d in self.devs]; return c[-1]['corners'] if c and c[-1].get('cams', now) == now else None
    def solve(self):
        try: self.st = Stereo(*self.clicks)
        except (ValueError, cv2.error) as e:
            self.msg = f'标定失败：{e}。请重点四角'; self.clicks = [[], []]; self.write('calib_fail', why=str(e)); return
        e = [round(v.err, 2) for v in self.st.v]
        self.write('calib', cams=[str(d) for d in self.devs], corners=[p.tolist() for p in self.st.pts], err_px=e, fov=self.st.fov, baseline_mm=self.st.base, eyes=[v.eye.tolist() for v in self.st.v])
        self.drift, self.moved = [], [False, False]; self.fix = self.goal = None
        self.stage = 'zero'; self.msg = '四角误差偏大，建议按 C 重点' if max(e) > 4 else ''
    def points(self):
        out = []
        if not self.st: return out
        a, b = (list(e.tips) for e in self.eyes)
        for right_t, q in b:
            if right_t <= self.used: continue
            t = right_t
            p = near(a, t, None)
            # Only for free play: when left leads by less than half a frame, both streams
            # already bracket the left timestamp. Consume this right sample exactly once.
            if (p is None and self.stage == 'play' and self.goal is None and not self.rec
                    and a and len(b) >= 2 and right_t == b[-1][0]):
                left_t, left_points = a[-1]
                if (self.used < left_t and len(left_points) == len(q) == 1
                        and 0 < right_t - left_t <= min(12., (right_t - b[-2][0]) / 2)):
                    aligned = near(b[-2:], left_t, None)
                    if aligned and len(aligned) == 1:
                        # Require a good stereo match. Otherwise use the original wait path.
                        early, sep = self.st.tip(left_points[0], aligned[0])
                        if sep < 10 and -60 < early[2] < 250:
                            t, p, q = left_t, left_points, aligned
            if p is None:
                if a and a[-1][0] > t: self.used = t
                continue
            self.used = right_t; c = []
            for i, u in enumerate(p):         # 两条视线最接近的才是同一个指尖；每只手各配一次
                for j, v in enumerate(q):
                    x, gap = self.st.tip(u, v)
                    if self.fix is not None: x[:2] = self.fix @ [x[0], x[1], 1]
                    if gap < 25 and -60 < x[2] < 250: c.append((gap + min([12.] + [.1 * float(np.hypot(*(x[:2] - f.pt[1][:2]))) for f in self.fingers if f.pt is not None and t - f.pt[0] < 250]), i, j, x, gap, u, v))
            left, right = set(), set()
            for _, i, j, x, gap, u, v in sorted(c, key=lambda z: z[0]):
                if i not in left and j not in right: left.add(i); right.add(j); out.append((t, x, gap, u, v))
        return out
    def begin(self, name, sec): self.rec = {'name': name, 'end': time.perf_counter() + sec, 'pts': [], 'sec': sec}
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
        self.preview = [Preview(), Preview()]
        self.stage = 'play'; self.msg = ''; self.fingers = []; self.org = None; self.count = self.unheard = 0
        tap = Tap(self.noise); self.fusion = strike.Fusion(note, tap.near, tap.up)
        self.synth = self.synth or Synth(); self.write('play', noise=self.noise, glide=self.glide, up_mm=round(Tap(self.noise).up, 2))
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
        if M is None: self.fix = self.kept; self.note = (f"偏差有 {d['before_mm']:.0f} 毫米，太大了：纸或相机动过，请按 C 重新点角", time.perf_counter() + 15); return
        self.fix = M; self.note = (f"位移已校准：左右 29.7 厘米测得 {np.mean(d['width_mm']) / 10:.1f}，前后 21.0 厘米测得 {np.mean(d['depth_mm']) / 10:.1f}；最大偏差 {d['before_mm']:.0f} → {d['after_mm']:.0f} 毫米", time.perf_counter() + 20)
    def expose(self, k):
        e = self.exposure; self.exposure = None if k == ord('0') else -7 if e is None else max(-11, e - 1) if k == ord('-') else min(-4, e + 1)
        for eye in self.eyes: eye.exposure = self.exposure
        self.drift = []; self.remember(); self.write('exposure', value=self.exposure); self.note = (self.exposure_text(), time.perf_counter() + 6)
    def exposure_text(self):
        bad = [n for n, e in zip('左右', self.eyes) if not e.exposure_ok]
        return '曝光：' + ('自动' if self.exposure is None else f'1/{2 ** -self.exposure} 秒') + ('（' + '、'.join(bad) + '边相机不接受，请看画面有没有变暗）' if bad and self.exposure is not None else '')
    def stop_guide(self, why):
        """取消或退出。记下原因和进行到第几步，事后不用猜。"""
        if self.guide is None: return
        s = self.guide.upcoming(time.perf_counter() * 1000); at = self.guide.steps.index(s) + 1 if s else None
        self.end_guide(); self.write('guide_end', why=why, step=at); self.note = ('引导测试已取消，点按钮或按 E 重新开始', time.perf_counter() + 6)
    def start_guide(self, via):
        if self.guide: self.write('guide_ignored', via=via); return            # 重复按 E 不会取消
        now = time.perf_counter() * 1000
        self.guide = guide.Guide(now, dict(app='v3.5', corners=[np.asarray(p).tolist() for p in self.st.pts], zero=self.st.zero.tolist(), fix=None if self.fix is None else np.asarray(self.fix).tolist(),
            noise=self.noise, glide=self.glide, used=self.used, exposure=self.exposure, base_mm=round(self.st.base, 1), eyes_mm=[np.round(v.eye, 1).tolist() for v in self.st.v], sensor=self.heard(), moved=list(self.moved), shift_px=[None if q is None else round(q, 1) for q in self.shift]), name)
        self.org = None; self.write('guide_start', via=via, moved=list(self.moved))
        for e, box in zip(self.eyes, self.guide.eyes): e.sink = box
    def end_guide(self):
        g, self.guide = self.guide, None
        for e in self.eyes: e.sink = None
        return g
    def guiding(self):
        if self.guide is None or time.perf_counter() * 1000 < self.guide.end: return
        self.write('guide_end', why='done', step=None); d = self.end_guide().data(); s = guide.score(d); path = guide.save(d, HERE)
        self.write('guide', file=os.path.basename(path), exposure=self.exposure, **s); self.note = (guide.line(s), time.perf_counter() + 60)
    def pair(self, row):
        if self.guide: self.guide.pairs.append(row)
    def main(self):
        """读数跟着正在动的那根手指。"""
        return next(iter(self.live()), None)
    def flush_pairs(self):
        if self.pair_log:
            self.write('pairs_v3', samples=self.pair_log)
            self.pair_log.clear()

    def sound(self, n, why, p, onset, path):
        self.write('tap', why=why, path=path, note=n, xyz=np.round(p[1], 1).tolist(), gap=round(p[2], 1), age_ms=round(time.perf_counter() * 1000 - p[0]), confirm_ms=round(p[0] - onset, 1), first_age_ms=round(time.perf_counter() * 1000 - onset))
        if self.guide: self.guide.notes.append([round(time.perf_counter() * 1000, 1), round(onset, 1), n, path])
        if n: self.synth.play(n); self.lit = (n, time.perf_counter()); self.count += 1
    def heard(self): return self.sensor is not None and self.sensor.ready()
    def knocks(self):
        """振动定时刻，双摄定琴键。"""
        if self.sensor is None: return
        new, now = self.sensor.take(), time.perf_counter() * 1000
        if self.stage != 'play' or self.goal is not None or self.fusion is None: return
        if not self.sensor.on: return
        for e in new:
            if now - e.t > 200: continue
            learning = self.sensor.level.seen is not None
            if not self.sensor.level.accept(e):
                self.write('knock_skip', peak=e.peak, floor=e.floor, learning=learning, line=self.sensor.level.line); continue
            n = self.fusion.knock(e.t)
            self.write('knock', at=round(e.t, 1), peak=e.peak, floor=e.floor, early=n)
            if n: self.strike(n, e.t, 'early')
        for tv, n, early, why in self.fusion.resolve(now):
            if n and early is None: self.strike(n, tv, 'waited')
            self.write('knock_end', at=round(tv, 1), key=n, early=early, why=why)
    def strike(self, n, tv, path):
        self.synth.play(n); self.lit = (n, time.perf_counter()); self.count += 1
        if self.guide: self.guide.notes.append([round(time.perf_counter() * 1000, 1), round(tv, 1), n, path])
        self.write('strike', note=n, path=path, after_ms=round(time.perf_counter() * 1000 - tv, 1))
    def key(self, k):
        self.flush_pairs()
        if k == ord('e') and self.stage == 'play' and self.goal is None: self.start_guide('key'); return
        if k == 27 and self.guide: self.stop_guide('esc'); return
        if self.guide: return                      # 测试中不接受会改变条件的按键
        if k in (ord('0'), ord('-'), ord('=')) and self.stage in ('place', 'play'): self.expose(k); return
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
        elif self.stage == 'place' and k in (ord('1'), ord('2')): self.swap_camera(k - ord('1'))
        elif self.stage == 'place' and k == ord('x'): self.devs.reverse(); self.reopen([0, 1])
        elif self.stage == 'place' and k == ord('b') and len(BACKENDS) > 1: self.backend = 1 - self.backend; self.reopen([0, 1])
        elif k == 32:
            if self.stage == 'place': self.stage = 'corner'
            elif self.stage == 'zero' and not self.rec: self.msg = ''; self.begin('zero', 8)
        elif k == ord('z') and self.st and not self.rec: self.learn(False); self.st.zero = np.zeros(3); self.stage = 'zero'; self.msg = ''
        elif chr(k & 255) in LEVELS and self.stage == 'test' and not self.rec: self.msg = ''; self.begin(chr(k & 255), 3)
        elif k == ord('p') and self.stage in ('test', 'play') and not self.rec: self.play()
        elif k == ord('t') and self.stage == 'play': self.learn(False); self.stage = 'test'; self.msg = ''
        elif k == ord('m') and self.stage == 'play': self.learn(self.goal is None)
        elif k == ord('v') and self.stage == 'play' and self.sensor:
            self.sensor.on = not self.sensor.on; self.sensor.level.seen = None; self.write('sensor', on=self.sensor.on)
        elif k == ord('k') and self.stage == 'play' and self.heard(): self.sensor.level.learn()
        elif k == ord('g') and self.stage == 'play':
            self.glide = not self.glide
            self.write('glide', enabled=self.glide)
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
            if not self.fingers: self.fingers.append(Finger(self.noise))
            f = self.fingers[0]
            if self.goal is not None:
                f.observe(p)   # raw calibration and T measurements bypass play filters
                self.hold_step(f, p)
                continue
            r = f.step(p, self.glide)
            # Keep the aligned observations, including rejected ones, for exact
            # timing replay. No frame data, no extra camera reads.
            self.pair_log.append([round(t, 3), *[round(float(z), 3) for z in (*x, p[2], *p[3], *p[4])],
                                  f.reason, f.ptr.key, int(f.touch)])
            self.pair([round(t, 1), *[round(float(z), 2) for z in x], round(float(p[2]), 2), f.reason])
            if r or len(self.pair_log) >= 30: self.flush_pairs()
            if f.reason: continue
            if t - self.logged > 200: self.logged = t; self.write('track', xyh=np.round([*f.ptr.p, x[2]], 1).tolist(), gap=round(p[2], 1), key=f.ptr.key, hands=1)
            if self.fusion: self.fusion.see(t, x, x[2])
            if r and r[1] == 'tap' and self.heard():        # 传感器在场时，只看见没听见的不出声
                ok = self.fusion.last >= f.onset - 250; self.unheard += not ok
                self.write('camera_tap', note=r[0], knock=ok, onset=round(f.onset, 1))
            elif r: self.sound(r[0], r[1], p, f.onset, f.path)
        self.knocks(); self.guiding()
        if self.rec and time.perf_counter() > self.rec['end']: self.finish()
    def pane(self, i, w, h):
        """相机画面，叠加贴在桌面上的琴键。"""
        # 画识别所用的那一帧，红圈才会和手指对上。识别停住时退回最新画面。
        stamp, tips, cost, f = self.eyes[i].result; v = self.st.v[i]; k = w / W
        if f is None or time.perf_counter() * 1000 - stamp > 250: f = self.eyes[i].frame
        img = np.zeros((h, w, 3), np.uint8) if f is None else cv2.resize(f, (w, h), interpolation=cv2.INTER_LINEAR)
        P = lambda u, d: v.key_pixel(u, d, w)
        Q = lambda a, b, d: np.array([P(a, 0), P(b, 0), P(b, d), P(a, d)], np.int32); over = img.copy()
        live = self.live(); hots = {f.ptr.key for f in live}; aim = self.aim(); tone = lambda n, base: (0, 140, 255) if n == aim else (70, 189, 255) if n in hots else base
        blacks = [g for g in range(1, 14) if WHITE[g] - WHITE[g - 1] == 2]
        cv2.fillPoly(over, [Q(0, 14, 1)], (250, 246, 240))
        for g in range(14):
            if 60 + WHITE[g] in hots or 60 + WHITE[g] == aim: cv2.fillPoly(over, [Q(g, g + 1, 1)], tone(60 + WHITE[g], None))
        for g in blacks: cv2.fillPoly(over, [Q(g - BLACK_HALF, g + BLACK_HALF, BLACK_DEPTH)], tone(59 + WHITE[g], (34, 19, 7)))
        img = cv2.addWeighted(over, .5, img, .5, 0)
        for g in range(1, 14): cv2.line(img, P(g, BLACK_DEPTH if g in blacks else 0), P(g, 1), (110, 60, 20), 1, cv2.LINE_AA)
        cv2.polylines(img, [Q(0, 14, 1)], True, (60, 60, 255) if self.moved[i] else (60, 210, 60), 3, cv2.LINE_AA)      # A4 框：贴不住纸边就是相机或纸动了
        if self.goal is not None: cv2.circle(img, tuple(int(c) for c in v.project([*GOALS[self.goal][2], 0]) * k), 12, (0, 190, 255), 3, cv2.LINE_AA)
        s = self.guide and self.guide.step(time.perf_counter() * 1000)
        if s and s['kind'] == 'tap': cv2.circle(img, tuple(int(c) for c in v.project([*s['at'], 0]) * k), 18, (0, 230, 255), 6 if self.blink(s) else 2, cv2.LINE_AA)
        # Only the preview uses this eye's newest observation. Never feed it to Tap, note or calibration.
        if stamp > self.measured_stamp[i]:
            self.costs[i].append(cost)
            self.measured_stamp[i] = stamp
        visible = bool(tips) and time.perf_counter() * 1000 - stamp < 150
        shown = self.preview[i].point(stamp, tips if visible else ())
        if shown is not None and time.perf_counter() * 1000 - shown[0] >= 150: shown = None
        self.shown_stamp[i] = shown[0] if shown is not None else 0.
        if shown is not None:
            q = self.dots[i].step(*shown) * k; cv2.circle(img, tuple(int(round(c * 16)) for c in q), 80, (60, 60, 255), 2, cv2.LINE_AA, 4)      # 1/16 像素，避免一格一格跳
        return img
    def aim(self):
        """引导测试当前要敲的音。"""
        s = self.guide and self.guide.step(time.perf_counter() * 1000); return s['note'] if s and s['kind'] == 'tap' else None
    @staticmethod
    def blink(s): return int((time.perf_counter() * 1000 - s['start']) / 200) % 2 == 0
    def moved_text(self, i):
        q = self.shift[i]; return '这边相机可能动过' + (f'，偏了约 {q:.0f} 像素' if q is not None else '，或参照物被挡住') + '。位置不准就按 C 重新点角'
    def live(self):
        # One hand only. Do not show the previous, unmatched finger next to its replacement.
        if not self.fingers or self.fingers[0].pt is None: return []
        f = self.fingers[0]
        return [f] if time.perf_counter() * 1000 - f.pt[0] < 160 else []
    def keys(self, X0, Y0, KW, KH, hots, lit, aim=None):
        img = np.full((760, 1280, 3), 28, np.uint8); col = lambda n, base: (140, 230, 120) if lit == n else (0, 140, 255) if n == aim else (90, 200, 255) if n in hots else base
        for g in range(14):
            a, b = int(X0 + g * KW / 14), int(X0 + (g + 1) * KW / 14); n = 60 + WHITE[g]
            cv2.rectangle(img, (a + 1, Y0), (b - 1, Y0 + KH), col(n, (244, 240, 236)), -1); text(img, (a + b) // 2 - 14, Y0 + KH - 30, name(n), 20, (54, 82, 108))
        for g in range(1, 14):
            if WHITE[g] - WHITE[g - 1] == 2: cv2.rectangle(img, (int(X0 + (g - BLACK_HALF) * KW / 14), Y0), (int(X0 + (g + BLACK_HALF) * KW / 14), int(Y0 + BLACK_DEPTH * KH)), col(59 + WHITE[g], (57, 36, 20)), -1)
        return img
    def sensor_text(self):
        s = self.sensor
        if s is None: return '振动传感器：未启用'
        if s.missing: return '振动传感器：缺少 pyserial，见说明'
        if not s.on: return 'V 振动传感器：关'
        if not self.heard(): return 'V 振动传感器：没找到，由摄像头判断敲击'
        if s.level.seen is not None: return f'平常力度敲纸，还要 {s.level.TAPS - len(s.level.seen)} 下（不发声）'
        return f'V 振动：开   K 学力度   触发线 {s.level.line}   没听见 {self.unheard} 次'
    def piano(self):
        w, h = 632, 356; now = time.perf_counter() * 1000; X0, Y0, KW, KH = 20, 486, 1240, 228; m = self.main(); hot = m.ptr.key if m else None
        lit = self.lit[0] if time.perf_counter() - self.lit[1] < .35 else None; state = (frozenset(f.ptr.key for f in self.live()), lit, self.aim())
        if not self.bg or self.bg[0] != state: self.bg = (state, self.keys(X0, Y0, KW, KH, *state))      # 琴键变了才重画
        img = self.bg[1].copy(); S = lambda x, y: (X0 + (297 - x) / 297 * KW, Y0 + (210 - y) / 210 * KH)
        for i in (0, 1):
            img[6:6 + h, 4 + i * (w + 8):4 + i * (w + 8) + w] = self.pane(i, w, h); live = self.shown_stamp[i] > 0
            text(img, 14 + i * (w + 8), 10, ('左' if i == 0 else '右') + ('画面  看到手' if live else '画面  没看到手'), 17, GREEN if live else YELLOW)
            if self.moved[i]: x = 4 + i * (w + 8); cv2.rectangle(img, (x, h - 22), (x + w - 1, h + 5), (40, 40, 170), -1); text(img, x + 8, h - 21, self.moved_text(i), 17)
        if self.org is not None: cv2.drawMarker(img, tuple(int(c) for c in S(*self.org)), (200, 90, 200), cv2.MARKER_CROSS, 26, 2, cv2.LINE_AA)
        if self.goal is not None:
            for i, g in enumerate(GOALS):
                c = tuple(int(v) for v in S(*g[2])); done = i < self.goal
                cv2.circle(img, c, 26 if i == self.goal else 12, (90, 200, 60) if done else (0, 190, 255) if i == self.goal else (150, 150, 150), -1 if done else 4, cv2.LINE_AA)
        s = self.guide and self.guide.step(now)
        if s and s['kind'] == 'tap': cv2.circle(img, tuple(int(c) for c in S(*s['at'])), 38 if self.blink(s) else 30, (0, 230, 255), 9 if self.blink(s) else 5, cv2.LINE_AA)
        self.shown_stamp[2] = 0.
        for f in self.live():
            self.shown_stamp[2] = f.pt[0]
            tr = [S(*q) for t, q in f.trail if now - t < 120]
            for a, b in zip(tr, tr[1:]): cv2.line(img, tuple(map(int, a)), tuple(map(int, b)), (255, 170, 60), 2, cv2.LINE_AA)
            sx, sy = S(*f.ptr.p); c = int(np.clip(sx, X0, X0 + KW)), int(np.clip(sy, Y0, Y0 + KH))
            up = float(self.ring.step(f.pt[0], [f.pt[1][2]])[0]); cv2.circle(img, c, int(round(14 + min(40, max(0, up) * 1.2))), (60, 60, 255), 2, cv2.LINE_AA); cv2.circle(img, c, 8, (90, 200, 60) if f.touch else (60, 60, 255), -1, cv2.LINE_AA)
        text(img, 20, 364, name(hot) if hot else '—', 52, YELLOW if hot else GRAY)
        text(img, 160, 380, ('碰到桌面' if m.touch else f'离桌 {max(0, m.pt[1][2]):.0f} 毫米') if m else '等两边都看到手', 26, GREEN if m and m.touch else GRAY)
        if self.org is not None and m:
            a, b = float(self.org[0] - m.ptr.p[0]) / 10, float(m.ptr.p[1] - self.org[1]) / 10
            text(img, 400, 406, f"{'向右' if a >= 0 else '向左'} {abs(a):.1f}   {'向前' if b >= 0 else '向后'} {abs(b):.1f} 厘米", 20)
        else: text(img, 400, 408, 'R 量移动距离   - 变暗   = 变亮   0 自动曝光', 16, GRAY)
        if self.goal is None:
            bx, by, bw, bh = self.BUTTON; cv2.rectangle(img, (bx, by), (bx + bw, by + bh), (60, 60, 190) if self.guide else (70, 150, 40), -1)
            text(img, bx + 14, by + 5, '取消测试（或按 Esc）' if self.guide else '开始引导测试（或按 E）', 21)
        text(img, 830, 368, f"R 重新量   G 滑动出声：{'开' if self.glide else '关'}   M 位移校准", 18, GRAY); text(img, 830, 394, 'Z 贴纸校零   C 重新点角   T 测高度   Q 退出', 18, GRAY)
        text(img, 830, 418, self.sensor_text(), 17, GREEN if self.heard() else GRAY)
        if self.guide:
            text(img, 20, 434, self.guide.hint(now), 27, YELLOW); cv2.rectangle(img, (X0, 474), (X0 + int(KW * self.guide.progress(now)), 480), (0, 190, 255), -1)
            n = self.guide.countdown(now)
            if n: cv2.rectangle(img, (540, 492), (740, 708), (30, 30, 30), -1); text(img, 592, 492, str(n), 170, YELLOW)
        elif self.goal is not None: text(img, 20, 438, f'位移校准 {self.goal + 1}/4：食指按住纸的{GOALS[self.goal][0]}（{GOALS[self.goal][1]}），停住别动，听到“叮”换下一个', 25, YELLOW)
        elif time.perf_counter() < self.note[1]: text(img, 20, 442, self.note[0], 20 if len(self.note[0]) > 52 else 23, RED if self.fix is None else GREEN)
        else: text(img, 20, 442, '绿框要贴住纸边，贴不住就是相机或纸动了，按 C 重新点角。你坐的方向：左边低音，右边高音', 20, GRAY)
        text(img, 20, 726, ('' if not self.synth or getattr(self.synth, 'out', 1) else '没有声音设备      ') + f'稳键 V3.5   已响 {self.count} 次      镜头间距 {self.st.base / 10:.1f} 厘米      四角误差 {self.st.v[0].err:.1f} / {self.st.v[1].err:.1f} 像素', 18, GRAY)
        text(img, 764, 726, self.stats_text, 17, GREEN)
        return img
    def draw(self):
        if self.stage == 'play': return self.piano()
        img = np.full((VH + 300, VW * 2, 3), 28, np.uint8); now = time.perf_counter() * 1000; live = [now - e.seen < 250 for e in self.eyes]
        for i, e in enumerate(self.eyes):
            f = e.frame
            if f is not None: img[:VH, i * VW:(i + 1) * VW] = cv2.resize(f, (VW, VH), interpolation=cv2.INTER_AREA)
            at = lambda p: (int(np.clip(p[0], -3000, 3000) * VW / W) + i * VW, int(np.clip(p[1], -3000, 3000) * VH / H))
            pane = img[:VH, i * VW:(i + 1) * VW]; loc = lambda p: (at(p)[0] - i * VW, at(p)[1])
            if self.st:
                v = self.st.v[i]; cv2.polylines(pane, [np.array([loc(v.project(c)) for c in A4])], True, (60, 210, 60), 2, cv2.LINE_AA)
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
            T('单手稳键版 V3.5   第 1 步  摆好双摄，将 A4 纸横放在桌上', 28, YELLOW); y += 50
            T('两个镜头相距约 20 厘米，离桌面 5 厘米以上，离纸中心约 40 厘米，对着纸。固定好，之后不能再碰。', 20); y += 34
            T('只伸一只手，两边都要看到整张纸和食指。摆好后按空格。', 20); y += 34
            T('相机和纸都没动过，可以按 L 直接用上次的点位。', 20, GREEN); y += 40
            T('画面不对时：1 换左边相机    2 换右边相机    X 左右互换' + (f'    B 换驱动（现在 {BACKENDS[self.backend][0]}）' if len(BACKENDS) > 1 else ''), 20, YELLOW); y += 34
            T(f'快速移动时有拖影就先加灯，再按 - 缩短曝光（= 变亮，0 自动）。现在 {self.exposure_text()}', 20, YELLOW); y += 34
            T('按键没反应时，先点一下这个窗口，并切到英文输入法。', 18, GRAY)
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
        if self.rec: text(img, 20, VH + 232, f"正在采集，保持住…  还剩 {max(0, self.rec['end'] - time.perf_counter()):.0f} 秒   已采 {len(self.rec['pts'])} 点", 26, RED)
        elif self.msg: text(img, 20, VH + 232, self.msg, 24, RED if self.stage != 'test' else GREEN)
        return img
    def run(self):
        name = 'desk stereo piano - steady v3.5 (1 hand)'; cv2.namedWindow(name, cv2.WINDOW_AUTOSIZE | cv2.WINDOW_GUI_NORMAL); cv2.setMouseCallback(name, self.click); self.write('start', mode='single_steady_v35', glide=self.glide)
        try:
            shown = 0
            while True:
                self.tick()
                period = 1./30                     # 画面 30 帧就够看，省下的处理器时间留给手部识别
                if time.perf_counter() - shown >= period:
                    shown = time.perf_counter()
                    frame = self.draw()
                    self.measured()
                    cv2.imshow(name, frame)
                if WIN:
                    k = cv2.pollKey()
                    if k < 0: time.sleep(.001)
                else: k = cv2.waitKey(1)
                if k >= 0:
                    k &= 255; k = ord(chr(k).lower()) if k < 128 else k
                    if k == ord('q') or k == 27 and not self.guide: break      # 测试中 Esc 只取消测试
                    self.key(k)
                try:
                    if cv2.getWindowProperty(name, cv2.WND_PROP_VISIBLE) < 1: break
                except cv2.error: break      # 最后一个窗口已被点关闭
        finally:
            self.checks.shutdown(wait=True, cancel_futures=True)
            for e in self.eyes: e.close()
            if self.synth: self.synth.close()
            if self.sensor: self.sensor.close()
            self.stop_guide('quit'); self.flush_pairs()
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

def report():
    """汇总最近一次运行，用来看卡在哪一步。"""
    try:
        with open(os.path.join(HERE, 'results.jsonl'), encoding='utf-8') as f: d = [json.loads(l) for l in f if l.strip()]
    except OSError: print('还没有 results.jsonl，先弹一会儿'); return
    d = d[max([i for i, r in enumerate(d) if r['kind'] == 'start'], default=0):]
    get = lambda k: [r for r in d if r['kind'] == k]
    mid = lambda v: f'{np.median(v):.0f}（95% 在 {np.percentile(v, 95):.0f} 以内）' if len(v) else '无数据'
    lat = get('latency')
    for i, side in enumerate('左右'):
        print(f'{side}：识别 {mid([r["inference_fps"][i] for r in lat])} 帧/秒，单次识别 {mid([r["inference50_ms"][i] for r in lat if r["inference50_ms"][i]])} 毫秒')
    print('画面刷新', mid([r['draw_fps'] for r in lat]), '帧/秒')
    print('摄像头判断发声', len(get('tap')), '次，取帧到发声', mid([r['first_age_ms'] for r in get('tap')]), '毫秒')
    s, e = get('strike'), get('knock_end')
    for p, t in (('early', '振动后立刻发声'), ('waited', '等画面确认再发声')): print(t, sum(r['path'] == p for r in s), '次，延迟', mid([r['after_ms'] for r in s if r['path'] == p]), '毫秒')
    both = [r for r in e if r['early'] and r['key']]
    print(f'立刻发声后与触桌画面核对：一致 {sum(r["early"] == r["key"] for r in both)}，不一致 {sum(r["early"] != r["key"] for r in both)}')
    if get('guide_start'): print('引导测试启动', len(get('guide_start')), '次，结束原因', dict(collections.Counter(r['why'] for r in get('guide_end'))), ' 多按的 E', len(get('guide_ignored')))
    if get('guide'): print('最近一次引导测试'); guide.show(get('guide')[-1])
    print('振动未发声的原因', dict(collections.Counter(r['why'] for r in e if not r['key'] and not r['early'])), ' 看见但没听见', sum(not r['knock'] for r in get('camera_tap')))

if __name__ == '__main__':
    cv2.setNumThreads(2)
    ap = argparse.ArgumentParser(); ap.add_argument('--selftest', action='store_true'); ap.add_argument('--cams', nargs=2); ap.add_argument('--report', action='store_true'); ap.add_argument('--sensor', help='串口号，如 COM5，不写就自动找'); ap.add_argument('--no-sensor', action='store_true'); o = ap.parse_args()
    if o.selftest: selftest(); sys.exit()
    if o.report: report(); sys.exit()
    if FONT is None: sys.exit('找不到中文字体，请在 FONTS 里加上本机的字体路径')
    if not os.path.isfile(MODEL): sys.exit('找不到手部模型：' + MODEL)
    cams, backend, exposure = (cameras() * 2)[:2], 0, None
    try:
        with open(os.path.join(HERE, 'settings.json'), encoding='utf-8') as f: d = json.load(f)
        cams, backend, exposure = d['cams'], d['backend'] % len(BACKENDS), d.get('exposure')
    except (OSError, ValueError, KeyError, TypeError): pass
    if o.cams: cams = [int(c) if c.isdigit() else c for c in o.cams]
    app = App(cams, backend, exposure)
    if not o.no_sensor: app.sensor = strike.Sensor(o.sensor)
    app.run()
