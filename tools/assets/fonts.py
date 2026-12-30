"""Builds app/assets/fonts from the Geist release.

Blood's text has no letter spacing on desktop, and the design sets its large type tighter than
the font's own spacing. So the tight cuts here are Geist SemiBold with narrower advance widths.

    pip install fonttools uharfbuzz brotli
    python3 tools/assets/fonts.py <unpacked geist npm package> app/assets/fonts <folder with the other fonts' npm packages>

scripts.py says what is added to them for Arabic, Hebrew and the greetings.
"""
import pathlib
import shutil
import sys

from fontTools.ttLib import TTFont

import scripts

source, out, others = map(pathlib.Path, sys.argv[1:4])
sans, mono = source / "dist/fonts/geist-sans", source / "dist/fonts/geist-mono"
out.mkdir(parents=True, exist_ok=True)

shutil.copy(mono / "GeistMono-Medium.ttf", out / "GeistMono-Medium.ttf")


def finish(font, weight, path):
    """Adds the other scripts in the same weight and saves."""
    plex = {s: scripts.Source(others / f"plex-sans-{s.lower()}/package/fonts/complete/woff2/IBMPlexSans{s}-{weight}.woff2") for s in ("Arabic", "Hebrew")}
    number = {"Regular": 400, "Medium": 500, "SemiBold": 600}[weight]
    hello = [(t, scripts.Source(others / f"noto-sans-{d}/package/files/noto-sans-{d}-{n}-{number}-normal.woff2")) for t, d, n in scripts.GREETINGS]
    places = scripts.add(font, scripts.letters(plex["Arabic"], plex["Hebrew"]), hello)
    font.save(path)
    return places


places = [finish(TTFont(sans / f"Geist-{w}.ttf"), w, out / f"Geist-{w}.ttf") for w in ("Regular", "Medium", "SemiBold")]
shutil.copy(source / "LICENSE.txt", out / "LICENSE.txt")

for name, tracking in {"Display": -0.045, "Title": -0.025}.items():
    font = TTFont(sans / "Geist-SemiBold.ttf")
    delta = round(font["head"].unitsPerEm * tracking)
    metrics = font["hmtx"].metrics
    for glyph, (advance, bearing) in metrics.items():
        if advance > 0:
            metrics[glyph] = (max(advance + delta, 0), bearing)
    family = f"Dictation {name}"
    for record in font["name"].names:
        if record.nameID in (1, 4, 16):
            record.string = family
        elif record.nameID == 6:
            record.string = family.replace(" ", "")
        elif record.nameID in (2, 17):
            record.string = "Regular"
    places.append(finish(font, "SemiBold", out / f"Dictation{name}.ttf"))
assert all(p == places[0] for p in places)
scripts.write(pathlib.Path(__file__).resolve().parents[2] / "app/kit/script/letters.blood", *places[0])
