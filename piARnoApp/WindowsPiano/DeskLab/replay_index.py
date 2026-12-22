"""Run the compiled trajectory tests against recent local camera traces."""
from pathlib import Path
import subprocess
import sys


def recent(directory, limit=5):
    logs = sorted(directory.glob("taps-*.log"), key=lambda p: p.stat().st_mtime_ns, reverse=True)
    selected = []
    for path in logs:
        with path.open("rb") as stream:
            if any(line.startswith(b"LIFT ") for line in stream):
                selected.append(path)
        if len(selected) == limit:
            break
    return selected


if __name__ == "__main__":
    out = Path(sys.argv[1])
    logs = recent(out / "DeskHands")
    if not logs:
        print("No visual traces found. Running synthetic tests only.", flush=True)
    subprocess.run([out / "test_index.exe", *logs], check=True)
