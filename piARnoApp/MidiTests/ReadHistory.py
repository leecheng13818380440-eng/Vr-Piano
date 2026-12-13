"""Read the current headset's practice summaries over the paired local link."""
import argparse
import socket
import struct
from datetime import datetime
from pathlib import Path

LESSONS = ("右手三指热身", "右手五指跟练", "右手小脚印整曲", "右手小脚印上半段", "右手小脚印下半段",
           "左手小脚印整曲", "左手小脚印上半段", "左手小脚印下半段", "右手两只老虎", "右手小星星")


def read_history(host, pair):
    with socket.create_connection((host, 39422), timeout=5) as sock:
        sock.sendall(pair + struct.pack(">BI", 8, 0))
        with sock.makefile("rb") as stream:
            status = stream.readline(64).strip()
            if status not in (b"HISTORY1", b"UNSAVED1"):
                raise SystemExit("未收到成绩，请检查配对、版本和头显前台状态")
            if status == b"UNSAVED1":
                print("注意，最近的成绩未能写入头显存储")
            for _ in range(100):
                line = stream.readline(256).strip()
                if not line:
                    return
                yield tuple(map(int, line.split()))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pair", type=Path)
    parser.add_argument("host")
    args = parser.parse_args()
    rows = list(read_history(args.host, args.pair.read_bytes()))
    print(f"最近完成 {len(rows)} 轮")
    for stamp, lesson, count, first, direct, keys, fingers, unclear, review in rows:
        when = datetime.fromtimestamp(stamp).strftime("%Y-%m-%d %H:%M:%S")
        print(f"{when} {LESSONS[lesson]} 首次正确 {first}/{count} 一次通过 {direct}/{count} "
              f"错键 {keys} 错指 {fingers} 未看清 {unclear} 建议复练指号 {review or '-'}")
