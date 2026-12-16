"""Convert verified local FürElise arrays without executing pickle code."""
import json
import pickletools
import sys
from pathlib import Path

import numpy as np
from BakeSurface import bake
from Contacts import assign
from ExtractLeap import landmarks


def blocks(path):
    # Keep only file offsets for large arrays. Never deserialize executable pickle objects.
    with path.open('rb') as stream:
        return [np.memmap(path, 'u1', 'r', offset=pos+5, shape=(len(value),))
                for op, value, pos in pickletools.genops(stream)
                if op.name == 'BINBYTES' and len(value) > 1000]


# Pad each lesson with real approach and release frames.
STUDIES = {106: (3180, 3290), 23: (42, 595), 107: (4854, 4960),
           109: (230, 446), 137: (30, 345)}


# Continuous performance sections between rests, inside P-121 range.
SONG_WINDOWS = {7: (0, 6973), 8: (1623, 8164), 10: (0, 6660), 11: (0, 6033)}


def convert(root, piece):
    keys, = blocks(root / f'keys{piece}.bin')
    keys = np.frombuffer(keys, '<f4' if piece in (33, 82, 90, 91, 94, 107) else '<f8').reshape(-1, 88)
    if piece == 91:
        # The extra key sample is a held note beyond the final motion frame.
        assert np.array_equal(keys[-1], keys[-2])
        keys = keys[:-1]
    clip = slice(*STUDIES.get(piece, SONG_WINDOWS.get(piece, (0, len(keys)))))
    stride = 1 if piece in STUDIES else 3
    keys = keys[clip]
    if piece in SONG_WINDOWS:
        assert not keys[0].any() and not keys[-1].any()
        assert not keys[:, :7].any() and not keys[:, 80:].any()
    n = len(keys)
    assert 0 < n < 36000 and np.isin(keys, [0, 1]).all()
    motion = blocks(root / f'motion{piece}.bin')
    assert len(motion) == 10
    faces = json.loads((root / '81faces.json').read_text())
    poses = np.empty((n, 2, 26, 3))
    dest = root / 'assets' / f'piece{piece}.bin'
    dest.parent.mkdir(exist_ok=True)
    with dest.with_suffix('.tmp').open('wb') as out:
        out.seek(12 + n * 400)
        for side, raw in enumerate([motion[4], motion[9]]):
            topology = faces[['left_faces', 'right_faces'][side]]
            v = np.frombuffer(raw, '<f4').reshape(-1, 778, 3)[:][:, :, [1, 2, 0]].copy()
            v[:, :, 0] = (v[:, :, 0] - .556371) * (.0236 * 7 / .1654935)
            v[:, :, 1] += .000823
            z = v[:, :, 2] - .069981
            v[:, :, 2] = z - np.clip(z / .0775, -1, 1) * .0095
            # Smooth in bounded batches, carrying the unfiltered boundary.
            for start in range(1, len(v)-1, 900):
                end = min(len(v)-1, start+900)
                chunk = v[start-1:end+1].copy()
                if start > 1:
                    chunk[0] = previous
                previous = chunk[-2].copy()
                v[start:end] = .2*chunk[:-2] + .6*chunk[1:-1] + .2*chunk[2:]
            # Estimate neighbourhoods from diverse poses, then retain only the verified window.
            poses[:, side] = landmarks(v, topology)[clip]
            v = v[clip]
            assert len(v) == n
            assert np.isfinite(v).all() and abs(v).max() < 1
            # Retain full-rate contacts. Interpolate the heavier mesh at runtime.
            for start in range(0, n, 900):
                p, t = bake(v[start:start+900:stride], np.asarray(topology))
                y = p[:, :, 1]
                y[:] = .0004 + np.logaddexp(0, (y-.001)/.002)*.002
                assert p.shape[1:] == (2380, 3) and t.shape == (4742, 3)
                if not start:
                    out.write(t.tobytes())
                out.write(np.rint(p*10000).astype('<i2').tobytes())
        chords = [set(np.flatnonzero(k)+21) for k in keys]
        events = assign(chords, poses[:, :, 5::5].reshape(n, 10, 3)*1000, hide_uncertain=True)
        digits = np.zeros((n, 88), dtype='u1')
        for i, k, f in events:
            while i < n and keys[i, k-21]:
                digits[i, k-21] = f+1
                i += 1
        assert np.array_equal(digits > 0, keys)
        out.seek(0)
        out.write(b'REP1' + np.asarray([n, len(events)], '<u4').tobytes())
        for pose, row in zip(poses, digits):
            out.write(np.rint(pose*10000).astype('<i2').tobytes())
            out.write(row.tobytes())
    dest.with_suffix('.tmp').replace(dest)
    print('RESULT', piece, n, len(events), min(k for _,k,_ in events), max(k for _,k,_ in events),
          sum(f == 10 for _,_,f in events), dest.stat().st_size, flush=True)


if __name__ == '__main__':
    for number in sys.argv[2:]:
        convert(Path(sys.argv[1]), int(number))
