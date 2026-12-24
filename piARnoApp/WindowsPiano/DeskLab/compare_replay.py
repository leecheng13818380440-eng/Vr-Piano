"""Pin local dual-camera replay results, then compare the same inputs offline."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(exe, log, plane, start):
    output = subprocess.run([exe.resolve(), log, plane, str(start)], check=True,
                            text=True, capture_output=True).stdout
    hits, keys, waits = [], [], []
    for line in output.splitlines():
        fields = line.split()
        if not fields:
            continue
        if fields[0] == "on":
            hits.append(list(map(int, fields[1:3])))
        if fields[0] == "key":
            ts, raw, selected, wait = map(int, fields[1:])
            keys.append((ts, selected))
            if wait:
                waits.append(wait)
    if not output.splitlines()[-1].startswith("events "):
        raise ValueError("incomplete replay")
    return hits, keys, waits


def jumps(keys):
    runs = []
    for t, k in keys:
        if not runs or runs[-1][1] != k:
            runs.append((t, k))
    return sum(a == c and min(a, b) >= 0 and tc - tb <= 150
               for (_, a), (tb, b), (tc, c) in zip(runs, runs[1:], runs[2:]))


def compare(reference, current):
    # One-to-one matching. Report changed pitch, time shifts, additions and
    # removals separately. Neither run is ground truth for physical taps.
    remaining = list(current)
    changes = []
    for t, k in reference:
        candidates = [(abs(u-t), u, n) for u, n in remaining if abs(u-t) <= 110]
        if not candidates:
            changes.append(("removed", t, k))
            continue
        _, u, n = min(candidates)
        remaining.remove([u, n])
        if t != u or k != n:
            changes.append(("changed", t, k, n, u-t))
    return changes + [("added", t, k) for t, k in remaining]


def main():
    p = argparse.ArgumentParser()
    p.add_argument("folder", type=Path)
    p.add_argument("exe", type=Path)
    p.add_argument("--pin", nargs=3, action="append", metavar=("LOG", "PLANE", "START"))
    args = p.parse_args()
    manifest = args.folder / "reference.json"
    if args.pin:
        records = []
        for log, plane, start in args.pin:
            files = [args.folder / log, args.folder / plane]
            hits, keys, waits = run(args.exe, *files, int(start))
            records.append(dict(files=[log, plane], hashes=list(map(digest, files)),
                                start=int(start), hits=hits,
                                jumps=jumps(keys) if keys else None, waits=waits))
        with manifest.open("x", encoding="utf8") as out:
            json.dump(records, out, indent=2)
        return 0
    changed = False
    for row in json.loads(manifest.read_text(encoding="utf8")):
        files = [args.folder / name for name in row["files"]]
        if list(map(digest, files)) != row["hashes"]:
            raise ValueError("frozen input changed: " + str(files))
        hits, keys, waits = run(args.exe, *files, row["start"])
        diff = compare(row["hits"], hits)
        print(files[0].name, "events", len(row["hits"]), "->", len(hits),
              "differences", len(diff), "selected ABA", jumps(keys) if keys else "n/a",
              "review waits ms", waits)
        for item in diff:
            print(*item)
        changed |= bool(diff)
        if row["jumps"] is not None:
            changed |= not keys or jumps(keys) > row["jumps"] or sum(waits) > sum(row["waits"])
    return int(changed)


if __name__ == "__main__":
    sys.exit(main())
