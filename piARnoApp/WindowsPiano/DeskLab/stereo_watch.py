"""Follow the Windows stereo build's numeric logs locally until it exits."""
from collections import Counter
from pathlib import Path
import argparse
import ctypes
import os
import time


class Summary:
    def __init__(self):
        self.counts = Counter()
        self.latest = {}
        self.sources = Counter()

    def add(self, line):
        a = line.split()
        if not a or a[0] == '#':
            return
        tag = a[0]
        self.counts[tag] += 1
        if tag == 'DESKKEY' and len(a) >= 12:
            self.sources[a[8]] += 1
        if tag in ('STREAM', 'INFER', 'A4_DRIFT', 'A4_FIT') and len(a) > 2:
            self.latest[tag + a[2]] = line
        if tag in ('RATES', 'A4_ZERO', 'A4_FIX', 'TEST_RESULT', 'METRICCAL',
                   'A4_TOUCH', 'TEST_STEP', 'A4_LIVE', 'A4_BEGIN', 'A4_CANCEL'):
            self.latest[tag] = line

    def render(self, file):
        text = [file.name, 'Local trace counts, not accuracy',
                ' '.join(f'{tag}={self.counts[tag]}' for tag in
                         ('METRIC', 'PAIR_REJECT', 'ON', 'OFF', 'JUMP_BEGIN')),
                'DESKKEY ' + ' '.join(f'{s}={n}' for s, n in self.sources.items())]
        return '\n'.join(text + list(self.latest.values())) + '\n'


def watch(folder, pid):
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    kernel.OpenProcess.restype = ctypes.c_void_p
    handle = kernel.OpenProcess(0x00100000, False, pid)  # SYNCHRONIZE only
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())
    handle = ctypes.c_void_p(handle)
    offsets = {}
    try:
        while True:
            stopped = kernel.WaitForSingleObject(handle, 1200) != 258
            for path in folder.glob(f'taps-*-{pid}.log'):
                try:
                    pos, stats = offsets.setdefault(path, (0, Summary()))
                    if path.stat().st_size <= pos:
                        continue
                    with path.open('rb') as f:
                        f.seek(pos)
                        for line in f:
                            if not line.endswith(b'\n') and not stopped:
                                break
                            stats.add(line.decode('utf-8', errors='replace').strip())
                            pos += len(line)
                    offsets[path] = pos, stats
                    tmp = path.with_suffix('.summary.tmp')
                    tmp.write_text(stats.render(path), encoding='utf-8')
                    os.replace(tmp, path.with_suffix('.summary.txt'))
                except OSError:
                    continue
            if stopped:
                break
    finally:
        kernel.CloseHandle(handle)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('folder', type=Path)
    parser.add_argument('pid', type=int)
    args = parser.parse_args()
    watch(args.folder, args.pid)
