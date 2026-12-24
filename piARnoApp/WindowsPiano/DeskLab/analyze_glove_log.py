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
    if len(row) <= count:
        return None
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


def p95(samples):
    return sorted(samples)[(95 * len(samples) - 1) // 100] if samples else None


def space_report(rows, *, source="SPACE"):
    # Pair in file order. Do not borrow another tap's ON, even on the same key.
    # Older traces have no edge IDs, so their SPACE rows cannot establish intent.
    vision_ids = {row[5] for row in rows if row[0] == "VISION" and len(row) >= 8}
    presses = {}
    current = None
    extra = duplicates = wrong = unpaired_off = legacy = 0
    pending_off = set()
    untagged_on = 0
    for row in rows:
        tag = row[0]
        if tag in {"RESET", "PAUSE"}:
            current = None
        elif tag == source:
            if len(row) < 8:
                legacy += 1
                continue
            try:
                key, seq, us = int(row[2]), int(row[5]), int(row[7])
            except ValueError:
                continue
            if row[4] == "DOWN":
                current = seq
                presses[seq] = dict(id=seq, key=key, down_us=us, reason=row[6],
                                    end=None, on_ms=None, off_reason=None)
            elif seq == current and row[4] in {"UP", "CANCEL"}:
                presses[seq]["end"] = row[4]
                current = None
        elif tag in {"ON", "OFF"}:
            if (len(row) >= 8 and row[5] in vision_ids) != (source == "VISION"):
                continue
            if len(row) < 8:
                # Automatic/serial modes and old traces lack a manual press ID.
                untagged_on += tag == "ON"
                continue
            try:
                key, seq, us = int(row[2]), int(row[5]), int(row[6])
            except ValueError:
                continue
            press = presses.get(seq)
            if tag == "OFF":
                if (seq, key) in pending_off:
                    pending_off.remove((seq, key))
                    press["off_reason"] = row[7]
                else:
                    unpaired_off += 1
            elif seq != current or not press or key < 0 or us < press["down_us"]:
                extra += 1
            elif press["key"] != key:
                wrong += 1
                extra += 1
            elif press["on_ms"] is not None:
                duplicates += 1
                extra += 1
            else:
                press["on_ms"] = (us - press["down_us"]) / 1000
                pending_off.add((seq, key))
    taps = list(presses.values())
    delays = [p["on_ms"] for p in taps if p["on_ms"] is not None]
    invalid = Counter(p["reason"] for p in taps if p["key"] < 0)
    return {
        "space_down": len(taps),
        "space_rejected": dict(invalid),
        "space_matched": len(delays),
        "space_without_on": sum(p["key"] >= 0 and p["end"] is not None
                                and p["on_ms"] is None for p in taps),
        "space_pending": sum(p["end"] is None for p in taps),
        "on_without_space": extra,
        "duplicate_on": duplicates,
        "wrong_pitch_on": wrong,
        "untagged_on": untagged_on,
        "legacy_space_rows": legacy,
        "manual_off_missing": len(pending_off),
        "manual_off_unpaired": unpaired_off,
        "space_to_on_ms_median": statistics.median(delays) if delays else None,
        "space_to_on_ms_p95": p95(delays),
        "space_presses": taps,
    }


def vision_report(rows):
    if not any(row[0] in {"VISION", "LIFT"} or
               (row[0] == "SIM" and len(row) >= 3 and row[2] == "8") for row in rows):
        return None
    r = space_report(rows, source="VISION")
    contacts = [fields for row in rows if row[0] == "CONTACT" and (fields := ints(row, 4))]
    pipe = [v for row in rows if row[0] == "PIPE" and (v := ints(row, 4)) and min(v[1:]) >= 0]
    cycles = dict(fields for row in rows if row[0] == "CYCLE" and (fields := ints(row, 2)))
    pairs = [abs(t - side) for t, _, side, paired in contacts if paired and side >= 0]
    return {
        "pipeline_ms": {
            name: {"median": statistics.median(samples), "p95": p95(samples)}
            for name, samples in zip(("pickup", "inference", "dispatch"), list(zip(*pipe))[1:])
        },
        "blocked_depth": sum(row[0] == "BLOCK" and len(row) >= 3 for row in rows),
        "dynamic_hits": sum(cycles.get(t) == 1 for t, *_ in contacts) if cycles else None,
        "contacts": len(contacts), "side_confirmed": len(pairs),
        "side_gap_ms_median": statistics.median(pairs) if pairs else None,
        "primary_only": sum(not paired for _, _, _, paired in contacts),
        "down": r["space_down"], "matched": r["space_matched"],
        "missing_on": r["space_without_on"], "extra_on": r["on_without_space"],
        "pending": r["space_pending"], "missing_off": r["manual_off_missing"],
        "frame_to_on_ms_median": r["space_to_on_ms_median"],
        "frame_to_on_ms_p95": r["space_to_on_ms_p95"],
        "presses": r["space_presses"],
    }


def guided_report(rows):
    """Keep prompted attempts separate from free input and interruptions."""
    if not any(row[0] == "TEST_BEGIN" for row in rows):
        return None
    result = {"status": "IN_PROGRESS", "trials": []}
    fields = ("id", "stage", "attempt", "target", "selected", "sound", "delay_us",
              "off", "early", "changed", "motion_frames", "cancelled")
    for row in rows:
        if row[0] == "TEST_BEGIN":
            result["source"] = "VISION" if row[-1] == "VISION" else "SPACE"
        elif row[0] == "PROBE_RESULT":
            values = ints(row, 2)
            if values:
                result["probe_frames"], result["would_sound"] = values
        elif row[0] == "TEST_TRIAL":
            values = ints(row, len(fields))
            if values:
                result["trials"].append(dict(zip(fields, values)))
        elif row[0] == "TEST_RESULT" and len(row) >= 3:
            stats = {}
            for item in row[2:]:
                key, _, value = item.partition("=")
                try:
                    stats[key] = int(value)
                except ValueError:
                    continue
            if "p95_us" in stats:
                result.update(status=row[1], summary=stats)
    return result


def analyze(path: Path):
    rows = read_log(path)
    key_rows = []
    sound = []
    frame_age = []
    index_states = Counter()
    single_left_slot = 0
    for row in rows:
        if row[0] == "KEY" and len(row) >= 6:
            values = ints(row, 5)
            if values:
                time_ms, original, selected, candidate, held = values
                key_rows.append((time_ms, original, selected, candidate, held))
        elif row[0] in {"ON", "OFF"} and len(row) >= 2:
            values = ints(row, 2)
            if values:
                sound.append((row[0], *values))
        elif row[0] in {"RESET", "PAUSE"}:
            # Explicit breaks must not join disjoint gestures into a bounce.
            if key_rows and key_rows[-1] is not None:
                key_rows.append(None)
        elif row[0] == "INDEX" and len(row) >= 6 and ints(row, 4):
            index_states[row[5]] += 1
            single_left_slot += row[2:6] == ["1", "0", "1", "OK"]
        elif row[0] == "F" and len(row) >= 3:
            values = ints(row, 2)
            if values:
                frame_age.append(values[1])
    def summarize(column):
        samples = [(r[0], r[column]) if r else (0, -1) for r in key_rows]
        segments = runs(samples)
        count = 0
        for a, b, c in zip(segments, segments[1:], segments[2:]):
            if (min(a[1], b[1]) >= 0 and a[1] == c[1] and black(a[1]) != black(b[1])
                    and b[2] <= 2 and 0 < c[0] - b[0] < 110):
                count += 1
        return sum(k >= 0 for _, k, _ in segments), count

    _, bounce = summarize(1)
    selected_runs, selected_bounce = summarize(2)
    key_rows = [r for r in key_rows if r is not None]
    filtered = sum(original != selected for _, original, selected, _, _ in key_rows
                   if original >= 0 and selected >= 0)
    held_changes = sum(held >= 0 and selected >= 0 and held != selected
                       for _, _, selected, _, held in key_rows)
    lost = sum(original < 0 for _, original, *_ in key_rows)
    on = sum(kind == "ON" for kind, *_ in sound)
    off = sum(kind == "OFF" for kind, *_ in sound)
    ages = [age for age in frame_age if age >= 0]
    report = {
        "file": str(path),
        "guided": guided_report(rows),
        "vision": vision_report(rows),
        "key_frames": len(key_rows),
        "index_states": dict(index_states),
        "single_slot0_key_frames": single_left_slot,
        "raw_key_frames": sum(original >= 0 for _, original, *_ in key_rows),
        "lost_key_frames": lost,
        "filtered_key_frames": filtered,
        "black_white_bounces": bounce,
        "held_note_changes": held_changes,
        "selected_runs": selected_runs,
        "selected_black_white_bounces": selected_bounce,
        "sound_on": on,
        "sound_off": off,
        "sound_balance": on - off,
        **space_report(rows),
        "frame_age_ms_median": statistics.median(ages) if ages else None,
        "frame_age_ms_p95": p95(ages),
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
    if report["guided"]:
        guide = report["guided"]
        if guide.get("source") == "VISION":
            if guide.get("probe_frames"):
                print(f"静音悬空检测 {guide['probe_frames']} 帧，候选误触 {guide['would_sound']} 次")
            else:
                print("没有有效的悬空检测数据，无法判断误触")
        print(f"引导测试 {guide['status']}，逐次记录 {len(guide['trials'])} 条")
        if "summary" in guide:
            stats = guide["summary"]
            print(f"计分 {stats.get('attempts')} 次，定点正确 {stats.get('repeat_ok')}，"
                  f"换键正确 {stats.get('alternate_ok')}，滑动通过 {stats.get('slide_ok')}，"
                  f"与目标不符 {stats.get('wrong')}，疑似跳键 {stats.get('bounces')}")
            if stats.get("n_delay"):
                origin = "触发帧" if guide["source"] == "VISION" else "空格"
                print(f"计分{origin}到软件 ON 中位数/P95 {stats.get('median_us')}/{stats.get('p95_us')} μs")
        print("以下为全部输入，包含跟踪和中断时的按键。")
    print(f"选键帧: {report['key_frames']}，有效原始帧: {report['raw_key_frames']}，无有效键: {report['lost_key_frames']}")
    if report["index_states"]:
        print(f"主摄状态 {report['index_states']}，单手跟随从左侧槽选键 {report['single_slot0_key_frames']} 帧")
    print(f"滤波改变: {report['filtered_key_frames']}，黑白键短跳（原始/选中） {report['black_white_bounces']}/{report['selected_black_white_bounces']}")
    print(f"锁音变化: {report['held_note_changes']}，ON/OFF: {report['sound_on']}/{report['sound_off']}")
    if report["vision"]:
        v = report["vision"]
        print(f"视觉敲击 {v['down']}，匹配起音 {v['matched']}，缺起音 {v['missing_on']}，缺停音 {v['missing_off']}")
        if v["pipeline_ms"]:
            stages = ("取帧", "推理", "等待处理")
            print("主摄各阶段中位数/P95 (ms) " + "，".join(
                f"{label} {stats['median']}/{stats['p95']}"
                for label, stats in zip(stages, v["pipeline_ms"].values())))
        if v["blocked_depth"]:
            print(f"未获轨迹确认的深度候选 {v['blocked_depth']} 次")
        if v["dynamic_hits"] is not None:
            print(f"动态轨迹起音 {v['dynamic_hits']} 次")
        if v["contacts"]:
            print(f"副摄佐证 {v['side_confirmed']}，主摄独立 {v['primary_only']}")
            if v["side_confirmed"]:
                print(f"两路证据帧时间差中位数 {v['side_gap_ms_median']} ms")
        if v["matched"]:
            print(f"触发帧到软件 ON 中位数/P95 {v['frame_to_on_ms_median']:.2f}/{v['frame_to_on_ms_p95']:.2f} ms")
        print("视觉事件不能单独确认物理触桌时刻或未识别的敲击。")
    if report["space_down"]:
        print(f"空格 {report['space_down']}，未选中 {report['space_rejected']}，匹配 {report['space_matched']}，未结束 {report['space_pending']}")
        print(f"有效键漏响 {report['space_without_on']}，额外起音 {report['on_without_space']}，其中重复 {report['duplicate_on']}，错音 {report['wrong_pitch_on']}")
        if report["space_matched"]:
            print(f"空格到软件 ON 中位数/P95 {report['space_to_on_ms_median']:.4f}/{report['space_to_on_ms_p95']:.3f} ms")
    elif not report["vision"]:
        print("缺少带编号的空格输入，无法评估漏响和延迟。")
    print(f"帧龄中位数/P95: {report['frame_age_ms_median']}/{report['frame_age_ms_p95']} ms")


if __name__ == "__main__":
    main()
