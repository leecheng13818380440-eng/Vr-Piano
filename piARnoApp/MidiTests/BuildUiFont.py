"""Rebuild the Simplified Chinese UI atlas from Noto Sans CJK SC Medium (OFL)."""

import argparse
from pathlib import Path
import struct

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[1] / "XrSamples" / "XrPassthrough"
MAGIC = 0x315A4650
EM = 64
WIDTH = 1536
MAX_HEIGHT = 2048
PADDING = 3


def build(source, output):
    available = {chr(code) for code in range(32, 127)}
    for filename in ("Piarno.cpp", "Piarno.h", "GlassMenu.h", "MoonPractice.h", "PracticeReview.h", "StudyPath.h", "Duet.h", "RecordedLessons.h", "Repertoire.h"):
        text = (ROOT / "Src" / filename).read_text(encoding="utf-8")
        available.update(char for char in text if not char.isascii() and not char.isspace())

    font = ImageFont.truetype(str(source), EM)
    missing = bytes(font.getmask("\U0010ffff", mode="L"))
    atlas = Image.new("L", (WIDTH, MAX_HEIGHT))
    draw = ImageDraw.Draw(atlas)
    x, y, row = PADDING, PADDING, 0
    records = []
    for char in sorted(available):
        if not char.isspace() and bytes(font.getmask(char, mode="L")) == missing:
            raise ValueError(f"Typeface lacks U+{ord(char):04X} ({char})")
        left, top, right, bottom = font.getbbox(char, anchor="ls")
        width, height = right - left, bottom - top
        if x + width + PADDING > WIDTH:
            x = PADDING
            y += row + PADDING
            row = 0
        if y + height + PADDING > MAX_HEIGHT:
            raise ValueError("UI glyphs exceed the atlas capacity")
        records.append(struct.pack("<IHHHHhhf",
            ord(char), x, y, width, height, left, top, font.getlength(char)))
        if width and height:
            draw.text((x - left, y - top), char, fill=255, font=font, anchor="ls")
        x += width + PADDING
        row = max(row, height)
    height = y + row + PADDING
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("wb") as stream:
        stream.write(struct.pack("<5I", MAGIC, WIDTH, height, EM, len(records)))
        stream.writelines(records)
        stream.write(atlas.crop((0, 0, WIDTH, height)).tobytes())
    print(f"Packed {len(records)} glyphs into a {WIDTH} x {height} UI atlas")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("font", type=Path, help="local NotoSansCJKsc-Medium.otf from the Sans2.004 release")
    parser.add_argument("--output", type=Path, default=ROOT / "assets" / "ui-font.atlas")
    args = parser.parse_args()
    build(args.font, args.output)
