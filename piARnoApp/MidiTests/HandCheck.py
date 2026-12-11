"""Summarize piARno hand tracking from the current Quest process or a saved log."""
import argparse
import re
import subprocess
from collections import defaultdict

SAMPLE = re.compile(r"([LR]) visible=([01]) valid=(\d+) indexPalmMm=(-?\d+) result=(-?\d+)")


def summarize(lines):
    visible = set()
    seen, lost, recovered = set(), set(), set()
    reach = defaultdict(list)
    joints = {"L": 0, "R": 0}
    both = False
    samples = errors = 0
    for line in lines:
        if "extension=" in line or "beginning of main" in line:
            visible.clear()
            lost.clear()
            seen.clear()
        match = SAMPLE.search(line)
        if not match:
            continue
        side = match[1]
        active, count, mm, result = map(int, match.groups()[1:])
        samples += 1
        errors += result != 0
        if not active or result or not count:
            visible.discard(side)
            if side in seen:
                lost.add(side)
            continue
        visible.add(side)
        seen.add(side)
        both |= len(visible) == 2
        if side in lost:
            recovered.add(side)
        joints[side] = max(joints[side], count)
        if mm >= 0:
            reach[side].append(mm)
    print(f"samples={samples} errors={errors} bothVisible={both}")
    for side in "LR":
        values = reach[side]
        span = f"{min(values)}..{max(values)}" if values else "unknown"
        print(f"{side} maxValid={joints[side]} indexPalmMm={span} recovered={side in recovered}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", nargs="?", help="saved PiarnoHands log for a single session")
    args = parser.parse_args()
    if args.log:
        with open(args.log, encoding="utf-8-sig", errors="replace") as stream:
            summarize(stream)
    else:
        pid = subprocess.check_output(["adb", "shell", "pidof", "org.piarno.midicheck"], text=True).strip()
        log = subprocess.check_output(["adb", "logcat", "-d", "--pid=" + pid, "-s", "PiarnoHands:I"])
        summarize(log.decode(errors="replace").splitlines())
