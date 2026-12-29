"""桌面振动传感器：振动决定什么时候响，双摄决定响哪个键。没接传感器时这里什么都不做。"""
import collections, re, threading, time
import numpy as np

Knock = collections.namedtuple('Knock', 't peak floor')          # t 与相机帧同一时钟，毫秒
clock = lambda: time.perf_counter() * 1000
LINE = re.compile(rb'V1,(\d{1,10}),(\d{1,10}),(\d{1,4}),(\d{1,4})')

class Link:
    """串口字节 -> 敲击。以传得最快的一行对齐两边时钟，允许缓慢回升以跟随晶振漂移。"""
    def __init__(self):
        self.buf, self.seq, self.ms, self.board, self.offset = b'', None, 0, 0, 0.
        self.heard, self.floor, self.lost, self.bad = None, 0, 0, 0
    def alive(self, now): return self.heard is not None and now - self.heard <= 400
    def feed(self, data, now):
        out = []; *lines, self.buf = (self.buf + data).split(b'\n')
        if len(self.buf) > 64: self.buf = b'?'
        for line in lines:
            m = LINE.fullmatch(line.rstrip(b'\r')); v = [int(x) for x in m.groups()] if m else None
            if not v or max(v[:2]) >= 2 ** 32 or max(v[2:]) >= 4096: self.bad += 1; continue
            seq, ms, peak, self.floor = v
            gap = (seq - (self.seq or 0)) % 2 ** 32; step = (ms - self.ms) % 2 ** 32
            if self.seq is None or not gap or gap > 1000 or step > 60000: self.board, self.offset = 0, now      # 板子重启或断过
            else:
                self.lost += gap - 1; self.board += step
                self.offset = min(self.offset + 1e-4 * step, now - self.board)
            self.seq, self.ms, self.heard = seq, ms, now
            if peak: out.append(Knock(min(now, self.offset + self.board), peak, self.floor))
        return out

class Level:
    """触发线。学力度时用平常力度敲 5 下，取中间值的四成。"""
    TAPS = 5
    def __init__(self): self.line, self.seen = 80, None
    def learn(self): self.seen = []
    def accept(self, k):
        if self.seen is None: return k.peak >= self.line and k.peak >= 4 * k.floor
        self.seen.append(k.peak)
        if len(self.seen) == self.TAPS:
            self.line = int(np.clip(max(.4 * np.median(self.seen), 6 * k.floor), 40, 3000)); self.seen = None
        return False

class Fusion:
    """把一次振动配到一个琴键。

    振动几毫秒就到，画面要晚约 0.1 秒。手指已抬起、横向位置稳定、外推后仍在同一键内时立刻出声；
    否则等到看见触桌的那一帧再定键。手指一直贴着桌面，或根本没落下，就当作碰桌子，不出声。"""
    LAG, WAIT = 30, 230              # 画面时间戳至少比真实动作晚这么多；最多等多久
    def __init__(self, note, near, up):
        self.note, self.near, self.up = note, near, up
        self.seen, self.pending, self.last = collections.deque(maxlen=16), [], -1e9
    def see(self, t, xy, h):
        if not self.seen or t > self.seen[-1][0]: self.seen.append((t, np.array(xy[:2], float), float(h)))
    def early(self, tv):
        if len(self.seen) < 2: return None
        (t0, p0, _), (t1, p1, h1) = self.seen[-2], self.seen[-1]
        if not 0 < t1 - t0 <= 90 or not -20 <= tv - t1 <= 130 or not self.near < h1 <= 45: return None
        if max([h for t, _, h in self.seen if t > self.last + self.LAG and t1 - t <= 250], default=0) < self.up: return None
        q = p1 + (p1 - p0) * max(0., tv + self.LAG - t1) / (t1 - t0)
        keys = {self.note(*(c + d)) for c in (p1, q) for d in ((-2, -2), (-2, 2), (2, -2), (2, 2))}
        return keys.pop() if len(keys) == 1 else None
    def knock(self, tv):
        key = self.early(tv); self.pending.append((tv, key, self.last)); self.last = tv
        return key
    def resolve(self, now):
        """返回 (振动时刻, 触桌时的键, 已提前响的键, 原因)。"""
        out, keep = [], []
        for item in self.pending:
            tv, early, before = item
            after = [o for o in self.seen if tv + self.LAG <= o[0] <= tv + self.WAIT]
            hit = next((o for o in after if o[2] <= self.near), None)
            if hit:
                top = max([h for t, _, h in self.seen if max(before + self.LAG, tv - 400) < t < hit[0]], default=0)
                key = self.note(*hit[1]) if top > self.near else None
                out.append((tv, key, early, 'ok' if key else 'outside' if top > self.near else 'resting'))
            elif now > tv + self.WAIT + 170: out.append((tv, None, early, 'no_touch' if after else 'no_hand'))
            else: keep.append(item)
        self.pending = keep
        return out

class Sensor:
    """独立线程读串口，敲击一到就记下时刻。只试 USB 串口，靠心跳认出自己的板子。"""
    def __init__(self, port=None):
        self.port, self.found, self.on, self.stop = port, '', True, False
        self.link, self.level, self.lock, self.queue, self.missing = Link(), Level(), threading.Lock(), collections.deque(maxlen=16), False
        self.th = threading.Thread(target=self.run, daemon=True); self.th.start()
    def ready(self):
        with self.lock: return bool(self.on and self.found and self.link.alive(clock()))
    def take(self):
        with self.lock: out = list(self.queue); self.queue.clear()
        return out
    def run(self):
        try:
            import serial
            from serial.tools import list_ports
        except ImportError: self.missing = True; return
        while not self.stop:
            for p in [self.port] if self.port else [c.device for c in list_ports.comports() if c.vid is not None]:
                if self.stop: return
                try: self.listen(serial, p)
                except (OSError, ValueError): pass             # 被占用、拔掉都继续找
                finally: self.found = ''
            time.sleep(1)
    def listen(self, serial, port):
        s = serial.Serial(None, 115200, timeout=.05); s.port = port; s.dtr = s.rts = False; s.open()      # 不复位别人的板子
        with s:
            with self.lock: self.link = Link()
            last = clock()
            while not self.stop:
                data = s.read(max(1, s.in_waiting)); now = clock()
                with self.lock: self.queue.extend(self.link.feed(data, now)); alive = self.link.alive(now)
                if alive: self.found, last = port, now
                elif now - last > 2500: return
    def close(self): self.stop = True; self.th.join(2)
