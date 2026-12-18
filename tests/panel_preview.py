"""Encode the Club host framebuffer as RGB PNG. The guide is preview-only."""
from pathlib import Path
import argparse
import struct
import zlib


def png(ppm, guide=False):
    header = b"P6\n480 272\n255\n"
    assert ppm.startswith(header) and len(ppm) == len(header) + 272*1440
    data = bytearray(ppm[len(header):])
    if guide:
        # Draw just outside the 6 px inset. Never cover actual UI pixels.
        for y in range(272):
            for x in range(480):
                if x in range(6,474) and y in range(6,266):
                    continue
                k = (y*480+x)*3
                if data[k:k+3] != bytes.fromhex("08080a"):
                    raise ValueError(f"Unsafe pixel at ({x}, {y})")
                edge = ((x in (5,474) and 5<=y<=266) or
                        (y in (5,266) and 5<=x<=474))
                if edge and ((x+y)%6<3 or (x in (5,474) and y in (5,266))):
                    data[k:k+3] = bytes.fromhex("476473")
    def chunk(tag, raw):
        return struct.pack(">I", len(raw)) + tag + raw + struct.pack(">I", zlib.crc32(tag + raw))
    raw = b"".join(b"\x00" + data[k:k+1440] for k in range(0, len(data), 1440))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 480,272,8,2,0,0,0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--guide", action="store_true")
    args = parser.parse_args()
    args.output.write_bytes(png(args.source.read_bytes(), args.guide))
