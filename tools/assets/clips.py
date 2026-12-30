"""Packs the character's rendered sheets into app/assets/clips/<name>.clip.

A clip is a small header followed by one WebP picture per frame, so the app decodes only the frame it shows:
  "CLP1", u16 frames, u16 frame time in 1/100 ms, u16 width px, u16 height px, f32 width pt, f32 height pt,
  u32 offset of each frame plus the end, then the frames.

Usage: python3 tools/assets/clips.py <folder with *.png and cells.json>
"""
import io, json, pathlib, struct, sys
from concurrent.futures import ProcessPoolExecutor
from PIL import Image

OUT = pathlib.Path(__file__).resolve().parents[2] / "app/assets/clips"
FRAMES, LOOP_MS = 36, 2416.64


def pack(job):
    src, name, (_, _, w, h, cols, rows) = job
    sheet = Image.open(src / f"{name}.png").convert("RGBA")
    cw, ch = sheet.width // cols, sheet.height // rows
    blobs = []
    for i in range(FRAMES):
        x, y = i % cols * cw, i // cols * ch
        b = io.BytesIO()
        sheet.crop((x, y, x + cw, y + ch)).save(b, "webp", quality=80, alpha_quality=90, method=5)
        blobs.append(b.getvalue())
    head = b"CLP1" + struct.pack("<HHHHff", FRAMES, round(LOOP_MS / FRAMES * 100), cw, ch, w, h)
    at, offs = len(head) + 4 * (FRAMES + 1), []
    for b in blobs:
        offs.append(at)
        at += len(b)
    data = head + struct.pack(f"<{FRAMES + 1}I", *offs, at) + b"".join(blobs)
    (OUT / f"{name}.clip").write_bytes(data)
    return name, len(data)


if __name__ == "__main__":
    src = pathlib.Path(sys.argv[1])
    cells = json.loads((src / "cells.json").read_text())
    OUT.mkdir(parents=True, exist_ok=True)
    with ProcessPoolExecutor(4) as ex:
        sizes = dict(ex.map(pack, [(src, n, c) for n, c in cells.items()]))
    print(sizes, round(sum(sizes.values()) / 1e6, 1), "MB")
