"""Packs rendered frames of the character into app/assets/clips.

Usage: python3 tools/assets/scenes.py <folder with one folder of frames per scene> <plan.json> <scene>[=<folder>][:<shift>] ...

A folder holds 000.png to 035.png, or for a scene with a flag b000.png (the scene without the cloth),
u000.png (the cloth's texture coordinates in red and green, how much of it shows in blue) and
w000.png (a white cloth, lit). The clip's layout is described in clips.py. The cloth goes in <scene>.cloth:
  "CLT1", u16 frames, u16 zero, then for each frame u16 left, top, width, height, u32 offset; a u32 end; then
  one PNG per frame with the texture coordinates in red and green, the light in blue and how much shows in alpha.
"""
import io, json, pathlib, struct, sys
from concurrent.futures import ProcessPoolExecutor
from PIL import Image, ImageChops

OUT = pathlib.Path(__file__).resolve().parents[2] / "app/assets/clips"
FRAMES, LOOP_MS = 36, 2416.64


def rolled(folder, prefix, shift):
    names = [folder / f"{prefix}{i:03d}.png" for i in range(FRAMES)]
    return names[shift:] + names[:shift]


# Scenes that run off the window's edges fade out there, for windows wider than the design: points on the left and right.
FADES = {"mic": (48, 48), "settings": (46, 0), "dropped": (24, 24)}


def picture(path, left=0, right=0):
    b = io.BytesIO()
    im = Image.open(path).convert("RGBA")
    if left or right:
        w = im.width
        row = [min(255, 255 * (x + 1) // left if left else 255, 255 * (w - x) // right if right else 255) for x in range(w)]
        fade = Image.new("L", (w, 1))
        fade.putdata(row)
        im.putalpha(ImageChops.multiply(im.getchannel("A"), fade.resize(im.size)))
    im.save(b, "webp", quality=80, alpha_quality=90, method=5)
    return im.size, b.getvalue()


def cloth(folder, i):
    uv = Image.open(rolled(folder, "u", 0)[i]).convert("RGBA")
    lit = Image.open(rolled(folder, "w", 0)[i]).convert("RGBA")
    box = uv.getchannel("B").getbbox()
    uv, lit = uv.crop(box), lit.crop(box)
    px = []
    for (u, v, on, _), (r, g, b, _) in zip(uv.getdata(), lit.getdata()):
        if on < 8:
            px.append((0, 0, 0, 0))
        else:
            px.append((min(255, u * 255 // on), min(255, v * 255 // on), min(255, (r + g + b) * 85 // on), on))
    out = Image.new("RGBA", uv.size)
    out.putdata(px)
    b = io.BytesIO()
    out.save(b, "png", optimize=True)
    return (*box[:2], *uv.size), b.getvalue()


def pack(job):
    root, plan, spec = job
    name, _, shift = spec.partition(":")
    name, _, folder = name.partition("=")
    folder, shift = root / (folder or name), int(shift or 0)
    flag = (folder / "b000.png").exists()
    fades = [round(f * plan[name]["r"]) for f in FADES.get(name, (0, 0))]
    made = [picture(p, *fades) for p in rolled(folder, "b" if flag else "", shift)]
    (w, h), r = made[0][0], plan[name]["r"]
    head = b"CLP1" + struct.pack("<HHHHff", FRAMES, round(LOOP_MS / FRAMES * 100), w, h, w / r, h / r)
    at, offs = len(head) + 4 * (FRAMES + 1), []
    for _, b in made:
        offs.append(at)
        at += len(b)
    (OUT / f"{name}.clip").write_bytes(head + struct.pack(f"<{FRAMES + 1}I", *offs, at) + b"".join(b for _, b in made))
    size = at
    if flag:
        order = [(i + shift) % FRAMES for i in range(FRAMES)]
        cloths = [cloth(folder, i) for i in order]
        at, table = 8 + 12 * FRAMES + 4, b""
        for box, b in cloths:
            table += struct.pack("<HHHHI", *box, at)
            at += len(b)
        (OUT / f"{name}.cloth").write_bytes(b"CLT1" + struct.pack("<HH", FRAMES, 0) + table + struct.pack("<I", at) + b"".join(b for _, b in cloths))
        size += at
    return name, w, h, size


if __name__ == "__main__":
    plan = json.loads(pathlib.Path(sys.argv[2]).read_text())
    for name in list(plan):
        for system in ("mac", "linux"):
            plan[f"{name}-{system}"] = plan[name]
    with ProcessPoolExecutor(4) as ex:
        for made in ex.map(pack, [(pathlib.Path(sys.argv[1]), plan, s) for s in sys.argv[3:]]):
            print(*made)
