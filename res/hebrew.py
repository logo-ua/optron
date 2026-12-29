# Adds the letters of Hebrew to the interface fonts: Rubik (OFL), of the same weight as the letters around them, and the
# marks that tell the direction of a text, empty.    python3 hebrew.py rubik-hebrew-wght-normal.woff2
import os, sys
from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont
from fontTools.ttLib.scaleUpem import scale_upem
from fontTools.ttLib.tables._g_l_y_f import Glyph
from fontTools.varLib import instancer

HERE = os.path.dirname(os.path.abspath(__file__))
LETTERS = list(range(0x5D0, 0x5EB)) + [0x5BE, 0x5F3, 0x5F4, 0x20AA]
MARKS = [0x200B, 0x200E, 0x200F, 0x202A, 0x202B, 0x202C, 0x202D, 0x202E, 0x2066, 0x2067, 0x2068, 0x2069]

for weight, style in ((300, 'Light'), (400, 'Regular'), (500, 'Medium')):
    path = f'{HERE}/Exo2-{style}.ttf'; f = TTFont(path); r = TTFont(sys.argv[1]); r.flavor = None
    r = instancer.instantiateVariableFont(r, {'wght': weight}); scale_upem(r, f['head'].unitsPerEm)
    have, there, glyphs = f.getBestCmap(), r.getBestCmap(), r.getGlyphSet(); new = {}
    for c in LETTERS:
        if c in have or c not in there: continue
        pen = TTGlyphPen(None); rec = DecomposingRecordingPen(glyphs); glyphs[there[c]].draw(rec); rec.replay(pen); g = pen.glyph(); new[c] = (g, glyphs[there[c]].width)
    for c in MARKS:
        if c not in have: new[c] = (Glyph(), 0)
    if not new: print(path, 'has them already'); continue
    order = f.getGlyphOrder() + [f'uni{c:04X}' for c in new]; f.setGlyphOrder(order)
    for c, (g, width) in new.items():
        n = f'uni{c:04X}'; f['glyf'].glyphs[n] = g
        if g.numberOfContours: g.recalcBounds(f['glyf'])
        f['hmtx'][n] = (round(width), g.xMin if getattr(g, 'numberOfContours', 0) else 0)
        for t in f['cmap'].tables:
            if t.isUnicode() and t.format != 14: t.cmap[c] = n
    f['OS/2'].ulUnicodeRange1 |= 1 << 11; f['OS/2'].ulCodePageRange1 = getattr(f['OS/2'], 'ulCodePageRange1', 0) | 1 << 5
    f['maxp'].numGlyphs = len(order); f.save(path); c = TTFont(path).getBestCmap()
    print(path, os.path.getsize(path), 'missing:', [chr(x) for x in LETTERS if x not in c])
