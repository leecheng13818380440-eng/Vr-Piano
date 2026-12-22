"""Analyze a --desk-trace file without changing the live piano pipeline.

The report separates camera selection (KEY) from software sound commands (ON/OFF).
It intentionally reports candidates and does not call them real touches.
"""
from __future__ import annotations

import argparse
import json
import statistics
from collections import Counter
from pathlib import Path


def read_log(path: Path):
    rows = []
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        fields = line.split()
        if fields:
            rows.append(fields)
    return rows


def ints(row, count):
    try:
        return [int(value) for value in row[1 : count + 1]]
    except (IndexError, ValueError):
        return None


def runs(samples):
    result = []
    for time_ms, key in samples:
        if not result or result[-1][1] != key:
            result.append([time_ms, key, 1])
        else:
            result[-1][2] += 1
    return result


def black(key):
    return key >= 0 and key % 12 in {1, 3, 6, 8, 10}


def analyze(path: Path):
    rows = read_log(path)
    key_rows = []
    sound = []
    space = []
    frame_age = []
    raw = []
    for row in rows:
        if row[0] == "KEY" and len(row) >= 6:
            values = ints(row, 5)
            if values:
                time_ms, original, selected, candidate, held = values
                key_rows.append((time_ms, original, selected, candidate, held))
        elif row[0] in {"ON", "OFF"} and len(row) >= 2:
            values = ints(row, 1)
            if values:
                sound.append((row[0], values[0], int(row[2]) if len(row) > 2 else -1))
        elif row[0] == "SPACE" and len(row) >= 3:
            values = ints(row, 2)
            if values:
                space.append((values[0], values[1]))
        elif row[0] == "F" and len(row) >= 3:
            values = ints(row, 2)
            if values:
                frame_age.append(values[1])
        elif row[0] == "R2P" and len(row) >= 7:
            values = ints(row, 6)
            if values:
                raw.append((values[0], values[5]))

    original_runs = runs((time, original) for time, original, *_ in key_rows if original >= 0)
    selected_runs = runs((time, selected) for time, _, selected, *_ in key_rows if selected >= 0)
    bounce = 0
    for before, middle, after in zip(original_runs, original_runs[1:], original_runs[2:]):
        if before[1] == after[1] and middle[1] != before[1]:
            if middle[2] <= 2 and after[0] - middle[0] < 110:
                if black(before[1]) != black(middle[1]):
                    bounce += 1

    filtered = sum(original != selected for _, original, selected, _, _ in key_rows
                   if original >= 0 and selected >= 0)
    held_changes = sum(held >= 0 and selected >= 0 and held != selected
                       for _, _, selected, _, held in key_rows)
    lost = sum(original < 0 for _, original, *_ in key_rows)
    on = sum(kind == "ON" for kind, *_ in sound)
    off = sum(kind == "OFF" for kind, *_ in sound)
    ages = [age for age in frame_age if age >= 0]
    on_times = [time for kind, time, _ in sound if kind == "ON"]
    space_down = [(time, key) for time, key in space if key >= 0]
    matched = []
    for time, key in space_down:
        candidates = [t - time for t in on_times if 0 <= t - time <= 250]
        if candidates:
            matched.append(min(candidates))
    report = {
        "file": str(path),
        "key_frames": len(key_rows),
        "raw_key_frames": sum(original >= 0 for _, original, *_ in key_rows),
        "lost_key_frames": lost,
        "filtered_key_frames": filtered,
        "black_white_bounces": bounce,
        "held_note_changes": held_changes,
        "selected_runs": len(selected_runs),
        "sound_on": on,
        "sound_off": off,
        "sound_balance": on - off,
        "space_down": len(space_down),
        "space_without_on": max(0, len(space_down) - len(matched)),
        "on_without_space": max(0, len(on_times) - len(matched)),
        "space_to_on_ms_median": statistics.median(matched) if matched else None,
        "space_to_on_ms_p95": statistics.quantiles(matched, n=20)[18] if len(matched) >= 20 else None,
        "frame_age_ms_median": statistics.median(ages) if ages else None,
        "frame_age_ms_p95": statistics.quantiles(ages, n=20)[18] if len(ages) >= 20 else None,
        "raw_key_counts": dict(Counter(original for _, original, *_ in key_rows if original >= 0)),
        "selected_key_counts": dict(Counter(selected for _, _, selected, *_ in key_rows if selected >= 0)),
        "event_types": dict(Counter(row[0] for row in rows)),
    }
    return report


def main():
    parser = argparse.ArgumentParser(description="Analyze a piARno --desk-trace log")
    parser.add_argument("log", type=Path)
    parser.add_argument("--json", type=Path, help="also write a JSON report")
    args = parser.parse_args()
    report = analyze(args.log)
    if args.json:
        args.json.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"日志: {report['file']}")
    print(f"选键帧: {report['key_frames']}，有效原始帧: {report['raw_key_frames']}，丢失: {report['lost_key_frames']}")
    print(f"滤波改变: {report['filtered_key_frames']}，黑白键短跳: {report['black_white_bounces']}")
    print(f"锁音变化: {report['held_note_changes']}，ON/OFF: {report['sound_on']}/{report['sound_off']}")
    print(f"空格按下: {report['space_down']}，空格无起音: {report['space_without_on']}，无空格起音: {report['on_without_space']}")
    print(f"空格到 ON 延迟中位数/P95: {report['space_to_on_ms_median']}/{report['space_to_on_ms_p95']} ms")
    print(f"帧龄中位数/P95: {report['frame_age_ms_median']}/{report['frame_age_ms_p95']} ms")


if __name__ == "__main__":
    main()
