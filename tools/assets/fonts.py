"""Builds app/assets/fonts from the Geist release.

Blood's text has no letter spacing on desktop, and the design sets its large type tighter than
the font's own spacing. So the tight cuts here are Geist SemiBold with narrower advance widths.

    pip install fonttools
    python3 tools/assets/fonts.py <unpacked geist npm package> app/assets/fonts
"""
import pathlib
import shutil
import sys

from fontTools.ttLib import TTFont

source, out = map(pathlib.Path, sys.argv[1:3])
sans, mono = source / "dist/fonts/geist-sans", source / "dist/fonts/geist-mono"
out.mkdir(parents=True, exist_ok=True)

for path in [sans / "Geist-Regular.ttf", sans / "Geist-Medium.ttf", sans / "Geist-SemiBold.ttf", mono / "GeistMono-Medium.ttf"]:
    shutil.copy(path, out / path.name)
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
    font.save(out / f"Dictation{name}.ttf")
