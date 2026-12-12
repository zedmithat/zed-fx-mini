"""Convert the original FX ONE artwork and LVGL glyphs into standalone LCD spans."""
import argparse
import itertools
import re
from pathlib import Path
from PIL import Image


def runs(name, pixels):
    words = []
    for color, group in itertools.groupby(pixels):
        words.extend((sum(1 for _ in group), color))
    lines = [f"static const uint16_t {name}[] = {{"]
    for pos in range(0, len(words), 12):
        lines.append("    " + ", ".join(f"0x{v:04x}" for v in words[pos:pos+12]) + ",")
    return "\n".join(lines + ["};"])


def resize_letter(pixels, height):
    image = Image.new("RGB", (97, height))
    image.putdata([((v >> 11)*255//31, ((v >> 5) & 63)*255//63, (v & 31)*255//31) for v in pixels])
    image = image.resize((82, round(height*82/97)), Image.Resampling.LANCZOS)
    return [(r >> 3) << 11 | (g >> 2) << 5 | (b >> 3) for r, g, b in image.getdata()]


def caption(font):
    raw = font.split("glyph_bitmap[] = {", 1)[1].split("};", 1)[0]
    data = bytes(int(v, 16) for v in re.findall(r"0x([0-9a-fA-F]+)", re.sub(r"/\*.*?\*/", "", raw, flags=re.S)))
    descriptors = re.findall(r"\.bitmap_index = (\d+), \.adv_w = (\d+), \.box_w = (\d+), \.box_h = (\d+), \.ofs_x = (-?\d+), \.ofs_y = (-?\d+)", font)
    pen = 0
    glyphs = []
    for char in "ZED FX MINI":
        index, advance, width, height, dx, dy = map(int, descriptors[ord(char)-31])
        glyphs.append((index, pen+dx, width, height, dy))
        pen += (advance+8)//16 + 4
    width = pen-4
    pixels = [0] * (width*24)
    for index, left, w, h, dy in glyphs:
        for y in range(h):
            for x in range(w):
                n = y*w+x
                coverage = (data[index+n//2] >> (0 if n%2 else 4)) & 15
                pixels[(19-h-dy+y)*width+left+x] = coverage
    return width, pixels


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("logo_cpp", "font_c", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    logo = args.logo_cpp.read_text(encoding="utf-8")
    parts = ["// SPDX-License-Identifier: GPL-3.0-or-later",
             "// Generated from ZED FX ONE artwork and Montserrat Medium 20 px glyphs.",
             "// Each pair stores a run length followed by RGB565 or caption coverage.",
             "#pragma once\n#include <stdint.h>"]
    for letter, height in zip("ZED", (98, 98, 130)):
        body = logo.split(f"kLetter{letter}[] = {{", 1)[1].split("};", 1)[0]
        pixels = [int(v, 16) for v in re.findall(r"0x([a-fA-F0-9]+)", body)]
        assert len(pixels) == 97*height
        parts.append(runs("logo_"+letter.lower(), resize_letter(pixels,height)))
    width, pixels = caption(args.font_c.read_text(encoding="utf-8"))
    parts.extend([f"enum {{ CAPTION_WIDTH={width} }};", runs("logo_caption", pixels)])
    args.output.write_text("\n\n".join(parts)+"\n", encoding="utf-8")


if __name__ == "__main__":
    main()
