"""Summarize completed Ghost lessons from adb logcat, including pre-1.9.2 logs."""
import argparse
from collections import Counter
from pathlib import Path
import re


def summarize(lines):
    active = False
    completed = []
    for line in lines:
        if "Ghost phase=FOLLOW" in line:
            active = True
            matches = 0
            retries = set()
            unclear = Counter()
            evidence = Counter()
            last = {}
        elif "Ghost lesson started" in line or "Ghost lesson exited" in line:
            active = False
        elif active and "Ghost verdict=" in line:
            last = dict(re.findall(r"(\w+)=(\w+)", line))
            if last["verdict"] == "MATCH":
                matches += 1
                evidence[last["evidence"]] += 1
            else:
                retries.add(matches)
                if "FINGER NOT SEEN" in line:
                    unclear[last["expectedFinger"], last["evidence"]] += 1
            if int(last["done"]) != matches:
                raise ValueError("Missing or out-of-order verdicts")
        elif active and "Ghost phase=COMPLETE" in line:
            active = False
            direct = matches - len(retries)
            if not last or int(last.get("direct", direct)) != direct:
                raise ValueError("Incomplete log or inconsistent direct count")
            if sum(unclear.values()) != int(last["unclear"]):
                raise ValueError("Missing unclear verdicts")
            completed.append((matches, direct, int(last["first"]), unclear, evidence))
    return completed


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    rows = summarize(parser.parse_args().log.read_text(encoding="utf-8-sig").splitlines())
    if not rows:
        raise SystemExit("No complete lessons in log")
    for i, (count, direct, first, unclear, evidence) in enumerate(rows, 1):
        print(f"Round {i}: direct={direct}/{count} first={first}/{count}",
              "unclear by target finger and reason", dict(unclear), "matches", dict(evidence))
    count = sum(r[0] for r in rows)
    direct = sum(r[1] for r in rows)
    print(f"Direct {direct}/{count} ({direct/count:.1%})")
