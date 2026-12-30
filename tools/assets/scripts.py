"""Adds joined Arabic, Hebrew and the welcome screen's greetings to the app's fonts.

Blood 0.0.27 lays text out from left to right and joins no letters on Windows, and has one fallback font on
Linux. So the app orders and joins such text itself (app/kit/script) and draws it with glyphs of its own, which sit
in the font's private area where no system reorders them. This writes those glyphs, and app/kit/script/letters.blood
that says where they are.

Sources, all under the SIL Open Font License: IBM Plex Sans Arabic and Hebrew, Noto Sans Devanagari, JP and KR.
"""
import io
import unicodedata

import uharfbuzz as hb
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont

FIRST = 0xE000
GREETINGS = [("नमस्ते", "devanagari", "devanagari"), ("こんにちは", "jp", "japanese"), ("안녕하세요", "kr", "korean")]
JOIN = "\u200d"


class Source:
    def __init__(self, path):
        self.font = TTFont(path)
        self.font.flavor = None
        data = io.BytesIO()
        self.font.save(data)
        self.shaper = hb.Font(hb.Face(data.getvalue()))
        self.glyphs = self.font.getGlyphSet()
        self.order = self.font.getGlyphOrder()

    def shape(self, text):
        """The glyphs of a text from left to right, as (name, x, y), and its width."""
        buf = hb.Buffer()
        buf.add_str(text)
        buf.guess_segment_properties()
        buf.flags = hb.BufferFlags.REMOVE_DEFAULT_IGNORABLES
        hb.shape(self.shaper, buf)
        x, out = 0, []
        for info, pos in zip(buf.glyph_infos, buf.glyph_positions):
            out.append((self.order[info.codepoint], x + pos.x_offset, pos.y_offset))
            x += pos.x_advance
        return tuple(out), x


def letters(arabic, hebrew):
    """Every letter with its forms: (code, [alone, end, start, middle] as texts or None)."""
    rows = []
    cmap = arabic.font.getBestCmap()
    lams = [("\u0644" + a, 0xF000 + i) for i, a in enumerate("\u0622\u0623\u0625\u0627")]
    for text, code in [(chr(c), c) for c in sorted(cmap) if 0x600 <= c <= 0x6FF] + lams:
        if unicodedata.category(text[-1]) in ("Mn", "Cf") or not text[-1].isprintable():
            continue
        alone = arabic.shape(text)
        end, start, middle = arabic.shape(JOIN + text), arabic.shape(text + JOIN), arabic.shape(JOIN + text + JOIN)
        both = start != alone and code < 0xF000 or code in (0x640,)
        right = both or end != alone
        rows.append((code, [text, JOIN + text if right else None, text + JOIN if both else None, JOIN + text + JOIN if both else None], arabic))
    for c in sorted(hebrew.font.getBestCmap()):
        if 0x5BE <= c <= 0x5F4 and unicodedata.category(chr(c)) != "Mn":
            rows.append((c, [chr(c), None, None, None], hebrew))
    return sorted(rows, key=lambda r: r[0])


def add(font, rows, greetings, scale=1.0):
    """Puts the glyphs in a font and gives back the table of places."""
    table, code = [], FIRST
    order, glyf, metrics = font.getGlyphOrder(), font["glyf"], font["hmtx"].metrics
    upem = font["head"].unitsPerEm

    def put(source, text):
        nonlocal code
        placed, width = source.shape(text)
        k = upem / source.font["head"].unitsPerEm * scale
        pen = TTGlyphPen(None)
        for name, x, y in placed:
            drawn = DecomposingRecordingPen(source.glyphs)
            source.glyphs[name].draw(drawn)
            drawn.replay(TransformPen(Cu2QuPen(pen, 0.6, reverse_direction=source.font.sfntVersion == "OTTO"), (k, 0, 0, k, x * k, y * k)))
        name = f"app{code:04X}"
        glyph = pen.glyph(dropImpliedOnCurves=True)
        glyf[name] = glyph
        glyph.recalcBounds(glyf)
        metrics[name] = (round(width * k), getattr(glyph, "xMin", 0) or 0)
        for sub in font["cmap"].tables:
            if sub.isUnicode():
                sub.cmap[code] = name
        code += 1
        return code - 1

    for letter, forms, source in rows:
        table.append((letter, [put(source, f) if f else 0 for f in forms]))
    hello = [(text, put(source, text)) for text, source in greetings]
    font["maxp"].numGlyphs = len(font.getGlyphOrder())
    return table, hello


def write(path, table, hello):
    """Writes the table of places as Blood source."""
    text = "/// Where the app's fonts keep joined letters. Written by tools/assets/fonts.py; don't edit it.\nnamespace dictation.kit.script\n\n"
    text += "/// A letter and its forms: alone, at the end of a word, at the start and in the middle. 0 is a form it lacks.\n"
    text += "@derive(Copy)\nstruct Letter { code: u32, alone: u32, end: u32 = 0u32, start: u32 = 0u32, middle: u32 = 0u32 }\n\n"
    text += "const LETTERS: [Letter; %d] = [\n" % len(table)
    for code, (alone, end, start, middle) in table:
        more = "".join(f", {n}: 0x{v:X}u32" for n, v in (("end", end), ("start", start), ("middle", middle)) if v)
        text += f"    Letter {{ code: 0x{code:04X}u32, alone: 0x{alone:X}u32{more} }}\n"
    text += "]\n\nstruct Greeting { text: str, code: u32 }\n\nconst GREETINGS: [Greeting; %d] = [\n" % len(hello)
    text += "".join(f'    Greeting {{ text: "{t}", code: 0x{c:X}u32 }}\n' for t, c in hello) + "]\n"
    path.write_text(text)
