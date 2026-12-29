# Interface fonts: three static weights of Exo 2 (OFL), Latin and Cyrillic only
import sys, os
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from fontTools import subset
SRC = sys.argv[1]; HERE = os.path.dirname(os.path.abspath(__file__))
KEEP = list(range(0x20, 0x7F)) + list(range(0xA0, 0x250)) + list(range(0x2B0, 0x300)) + list(range(0x300, 0x370)) + list(range(0x400, 0x530)) + list(range(0x1E00, 0x1F00)) + list(range(0x2000, 0x2070)) + list(range(0x20A0, 0x20C0)) + [0x2116, 0x2122, 0x2126, 0x2202, 0x2206, 0x2212, 0x2215, 0x2219, 0x221A, 0x221E, 0x222B, 0x2248, 0x2260, 0x2264, 0x2265, 0x25CA]
for w, style in ((300, 'Light'), (400, 'Regular'), (500, 'Medium')):
    f = TTFont(SRC); f = instancer.instantiateVariableFont(f, {'wght': w}, inplace=False)
    o = subset.Options(); o.layout_features = ['kern', 'mark', 'ccmp', 'locl', 'tnum', 'pnum', 'lnum', 'case', 'liga']; o.name_IDs = ['*']; o.hinting = False; o.notdef_outline = True; o.glyph_names = False
    s = subset.Subsetter(o); s.populate(unicodes=KEEP); s.subset(f)
    f['OS/2'].usWeightClass = w; f['OS/2'].fsSelection = 0x40 if w == 400 else 0; f['head'].macStyle = 0; n = f['name']; n.names = [r for r in n.names if r.nameID in (0, 7, 13, 14)]
    for i, v in {1: 'Exo 2' if w == 400 else 'Exo 2 ' + style, 2: 'Regular', 3: 'Exo2-' + style, 4: 'Exo 2 ' + style, 5: 'Version 2.000', 6: 'Exo2-' + style, 16: 'Exo 2', 17: style}.items():
        if w == 400 and i in (16, 17): continue
        n.setName(v, i, 3, 1, 0x409)
    for t in ('STAT', 'DSIG', 'gasp', 'MVAR', 'HVAR', 'avar'): 
        if t in f: del f[t]
    p = f'{HERE}/Exo2-{style}.ttf'; f.save(p); print(p, os.path.getsize(p), len(f.getGlyphOrder()), 'cap', f['OS/2'].sCapHeight, 'asc', f['hhea'].ascent, f['hhea'].descent, f['OS/2'].sTypoAscender, f['OS/2'].sTypoDescender, f['OS/2'].usWinAscent, f['OS/2'].usWinDescent)
