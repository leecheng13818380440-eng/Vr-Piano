"""Summarise active paired-camera performance from a local trace."""
from collections import defaultdict
from statistics import median
from pathlib import Path
import sys


def report(path):
    rates, cost, seen = [], defaultdict(list), defaultdict(dict)
    with path.open(encoding="utf8", errors="replace") as stream:
        for line in stream:
            parts = line.split()
            if not parts:
                continue
            tag = parts[0]
            try:
                if tag == "RATES" and len(parts) == 6:
                    sample = list(map(int, parts[2:]))
                    if min(sample) > 0:
                        rates.append(sample)
                if tag in ("F", "S") and len(parts) >= 4:
                    seen[int(tag == "S")][parts[1]] = int(parts[3])
                if tag == "INFER" and len(parts) == 6:
                    eye, width, local, ms = map(int, parts[2:])
                    cost[eye, local].append((parts[1], ms, width))
            except ValueError:
                continue
    print(path.name, "paired rate samples", len(rates))
    if rates:
        print("median capture/main AI/capture/side AI", *map(median, zip(*rates)))
        print("both AI >=55", sum(min(r[1], r[3]) >= 55 for r in rates))
    for (eye, local), rows in sorted(cost.items()):
        for hands in (0, 1, 2):
            times = sorted(ms for t, ms, _ in rows if seen[eye].get(t) == hands)
            if times:
                print(("primary", "side")[eye], ("full", "single")[local],
                      "hands", hands, "frames", len(times), "median/p95 ms",
                      median(times), times[(95 * len(times) - 1) // 100])


if __name__ == "__main__":
    for filename in sys.argv[1:]:
        report(Path(filename))
