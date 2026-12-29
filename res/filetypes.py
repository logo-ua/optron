# Icons for the file types: a sheet of dark glass with straight facets lit in the colour of the type, and a sign (note, triangle, landscape) or the name of the format
import cairocffi as c, math, os, subprocess, sys
from PIL import Image
from icon import save
HERE = os.path.dirname(os.path.abspath(__file__))
FONT = 'Exo 2'                                             # the variable font must be installed for the current user
if not subprocess.run(['fc-match', '-f', '%{family}', FONT], capture_output=True, text=True).stdout.startswith(FONT): sys.exit('Exo 2 is not installed, the letters would come out in another font')
T = {  # name: (brightest light, light, sign)
 'audio': (0xFFC24A, 0xF78A16, 'note'), 'video': (0xA58CFF, 0x6A45F0, 'play'), 'image': (0x4FE0CF, 0x12A8B4, 'view'),
 'pdf': (0xFF8072, 0xE93A34, 'PDF'), 'psd': (0x7CC6FF, 0x2A84F2, 'PSD'), 'ai': (0xFFD355, 0xDE9A08, 'AI'), 'eps': (0xAEBFDE, 0x6B80A8, 'EPS'),
 'cdr': (0x96E676, 0x34B44C, 'CDR'), 'svg': (0xFFA2D4, 0xE24C9E, 'SVG'), 'vector': (0x8FA6FF, 0x3F5FF0, 'pen'), 'doc': (0xA6CCF4, 0x4C88D2, 'lines')}
# files of the other programs of the family, drawn in the same way: name: (as above, where it goes)
OTHERS = {'archive': ((0xA3A9FF, 0x4B50F2, 'stack'), ('STAQ', 'havan', 'src-tauri/windows/archive.ico')), 'torrent': ((0x7DF0AE, 0x12B465, 'down'), ('TORQ', 'plyn', 'src-tauri/windows/torrent.ico'))}
# letters for the smallest sizes, drawn by hand on the pixel grid
P3 = {'P': ['##.', '#.#', '##.', '#..', '#..'], 'D': ['##.', '#.#', '#.#', '#.#', '##.'], 'F': ['###', '#..', '##.', '#..', '#..'], 'S': ['.##', '#..', '.#.', '..#', '##.'], 'A': ['.#.', '#.#', '###', '#.#', '#.#'], 'I': ['###', '.#.', '.#.', '.#.', '###'],
      'E': ['###', '#..', '##.', '#..', '###'], 'C': ['.##', '#..', '#..', '#..', '.##'], 'R': ['##.', '#.#', '##.', '#.#', '#.#'], 'V': ['#.#', '#.#', '#.#', '#.#', '.#.'], 'G': ['.##', '#..', '#.#', '#.#', '.##']}
P4 = {'P': ['###.', '#..#', '#..#', '###.', '#...', '#...'], 'D': ['###.', '#..#', '#..#', '#..#', '#..#', '###.'], 'F': ['####', '#...', '###.', '#...', '#...', '#...'], 'S': ['.###', '#...', '.##.', '...#', '...#', '###.'], 'A': ['.##.', '#..#', '#..#', '####', '#..#', '#..#'], 'I': ['###', '.#.', '.#.', '.#.', '.#.', '###'],
      'E': ['####', '#...', '###.', '#...', '#...', '####'], 'C': ['.###', '#...', '#...', '#...', '#...', '.###'], 'R': ['###.', '#..#', '#..#', '###.', '#.#.', '#..#'], 'V': ['#..#', '#..#', '#..#', '#..#', '.##.', '.##.'], 'G': ['.###', '#...', '#.##', '#..#', '#..#', '.###']}
rgb = lambda v: ((v >> 16 & 255) / 255, (v >> 8 & 255) / 255, (v & 255) / 255)
mix = lambda a, b, t: tuple(p + (q - p) * t for p, q in zip(rgb(a), rgb(b)))
def pixels(x, font, s, cx, cy):
    h = len(font[s[0]]); w = sum(len(font[q][0]) for q in s) + len(s) - 1; X = round(cx - w / 2); Y = round(cy - h / 2)
    for q in s:
        for j, row in enumerate(font[q]):
            for i, p in enumerate(row):
                if p == '#': x.rectangle(X + i, Y + j, 1, 1)
        X += len(font[q][0]) + 1
    x.fill()
def draw(name, n):
    a, b, sign = T.get(name) or OTHERS[name][0]; s = c.ImageSurface(c.FORMAT_ARGB32, n, n); x = c.Context(s); k = n / 256
    m = max(1, round(22 * k)); l, r = m, n - m; t = 0 if n < 24 else round(4 * k); bo = n if n < 24 else n - round(4 * k); w, h = r - l, bo - t; f = max(4, round(62 * k)); g_ = round(f * 1.164) if n >= 32 else f
    path = lambda ps: (x.new_path(), [x.line_to(*p) for p in ps], x.close_path())
    sheet = [(l, t), (r - f, t), (r, t + g_), (r, bo), (l, bo)]
    small = n <= 24; path(sheet); g = c.LinearGradient(l, t, r, bo); g.add_color_stop_rgb(0, *mix(0x20369A, b, .42 if small else .12)); g.add_color_stop_rgb(1, *mix(0x060C26, b, .30 if small else .06)); x.set_source(g); x.fill()
    x.save(); path(sheet); x.clip(); o = (l + w * .34, t + h * .75)      # dark glass; the colour of the type is the light in it. The facets meet in one point, as in the glass of the dashboard
    for ps, col, al in (([(l, t), (r - f, t), o], 0x6C8CFF, .20), ([o, (r, t + h * .44), (r, bo)], b, .62), ([(l, t), o, (l, bo)], b, .55 if small else .34), ([o, (r, bo), (l, bo)], b, 1)): path(ps); x.set_source_rgba(*rgb(col), al); x.fill()
    g = c.LinearGradient(0, t + h * .62, 0, bo); g.add_color_stop_rgba(0, *rgb(a), 0); g.add_color_stop_rgba(1, *rgb(a), .45); x.set_source(g); x.paint()
    if n >= 48:                                            # light on the edges between the facets
        x.set_line_width(max(1, n / 130))
        for q in ((r, bo), (l, bo), (r, t + h * .44)): g = c.LinearGradient(*o, *q); g.add_color_stop_rgba(0, 1, 1, 1, .70); g.add_color_stop_rgba(1, *rgb(a), .15); x.set_source(g); x.move_to(*o); x.line_to(*q); x.stroke()
    x.restore()
    path([(r - f, t), (r, t + g_), (r - f, t + g_)]); g = c.LinearGradient(r - f, t + g_, r, t); g.add_color_stop_rgb(0, *mix(a, 0xFFFFFF, .25)); g.add_color_stop_rgb(1, *rgb(a)); x.set_source(g); x.fill()      # the bent corner
    x.save(); path(sheet); x.clip(); path(sheet); x.set_line_width(max(1.2, n / 64)); x.set_source_rgba(*rgb(a), .8 if n >= 32 else .5); x.stroke(); x.restore()
    x.set_source_rgb(1, 1, 1); cx, cy = (l + r) / 2, t + h * (.565 if n >= 32 else .58); u = w / 212
    if sign == 'note':                                     # straight stems, slanted beam and heads
        X, Y = cx + 6 * u, cy + 4 * u; sw = max(15 * u, 1.0 if n < 24 else 1.6); L, Q, top, bot, dy = -34 * u, 46 * u, -62 * u, 42 * u, 17 * u
        if n <= 24: L, Q = round(X + L) - X, round(X + Q) - X
        bh = max(25 * u, 1.6); path([(X + L, Y + top + dy), (X + Q + sw, Y + top - dy * .25), (X + Q + sw, Y + top + bh - dy * .25), (X + L, Y + top + dy + bh)]); x.fill()
        for q, e in ((L, bot), (Q, bot - dy)):
            y0 = top + dy * (.55 if q == L else 0) + 2 * u; x.rectangle(X + q, Y + y0, sw, e - y0); x.fill(); hw, hh, sk = max(46 * u, 3.0), max(33 * u, 2.4), 8 * u
            path([(X + q + sw - hw + sk, Y + e - hh * .5), (X + q + sw, Y + e - hh * .5), (X + q + sw, Y + e + hh * .28), (X + q + sw - sk, Y + e + hh * .5), (X + q + sw - hw, Y + e + hh * .5), (X + q + sw - hw, Y + e - hh * .22)]); x.fill()
    elif sign == 'play': X = cx + 8 * u; path([(X - 46 * u, cy - 58 * u), (X + 56 * u, cy), (X - 46 * u, cy + 58 * u)]); x.fill()
    elif sign == 'view':
        Y = cy + 6 * u; path([(cx - 72 * u, Y + 46 * u), (cx - 24 * u, Y - 32 * u), (cx + 6 * u, Y + 17 * u), (cx + 24 * u, Y - 10 * u), (cx + 72 * u, Y + 46 * u)]); x.fill(); q = max(17 * u, 1.4); path([(cx + 40 * u + q * math.cos(math.radians(60 * i)), Y - 46 * u + q * math.sin(math.radians(60 * i))) for i in range(6)]); x.fill()
    elif sign == 'pen':
        Y = cy + 2 * u; x.set_line_width(max(11 * u, 1.0)); x.move_to(cx - 58 * u, Y + 40 * u); x.curve_to(cx - 48 * u, Y - 44 * u, cx + 48 * u, Y - 44 * u, cx + 58 * u, Y + 40 * u); x.stroke(); x.set_line_width(max(8 * u, 1.0)); x.move_to(cx - 66 * u, Y - 30 * u); x.line_to(cx + 66 * u, Y - 30 * u); x.stroke()
        for p, q in ((-58, 40), (58, 40), (0, -30)): z = max(15 * u, 1.5); x.rectangle(cx + p * u - z, Y + q * u - z, 2 * z, 2 * z)
        x.fill()
        for p in (-66, 66): z = max(10 * u, 1.1); path([(cx + p * u - z, Y - 30 * u), (cx + p * u, Y - 30 * u - z), (cx + p * u + z, Y - 30 * u), (cx + p * u, Y - 30 * u + z)]); x.fill()
    elif sign == 'lines':
        lh = max(1, round(13 * u)) if n <= 48 else 13 * u; st = max(lh + 1, round(32 * u)) if n <= 48 else 32 * u; X0, X1 = l + max(2, round(40 * u)), r - max(2, round(40 * u)); Y = round(cy - st - lh / 2 + 4 * u) if n <= 48 else cy - st - lh / 2 + 4 * u
        for i, e in enumerate((0, 0, .36)): x.rectangle(X0, Y + i * st, round((X1 - X0) * (1 - e)) if n <= 48 else (X1 - X0) * (1 - e), lh)
        x.fill()
    elif sign == 'stack':                                  # three plates; of the lower ones only the edges in front are seen
        pw, ph, gap, th_ = (72, 29, 34, 21) if n >= 48 else (76, 32, 40, 24); Y = cy - 22 * u
        if n <= 24: Y = round(Y) + .5 * (n == 20)
        path([(cx, Y - ph * u), (cx + pw * u, Y), (cx, Y + ph * u), (cx - pw * u, Y)]); x.fill()
        for i in (1, 2): y = Y + i * gap * u; v = th_ * u / ph * pw * .5; path([(cx - pw * u, y), (cx - pw * u + v, y - th_ * u * .5), (cx, y + ph * u - th_ * u), (cx + pw * u - v, y - th_ * u * .5), (cx + pw * u, y), (cx, y + ph * u)]); x.fill()
    elif sign == 'down':                                   # what comes down, and the ground it comes to
        Y = cy - 6 * u; aw, sw = 58 * u, max(17 * u, 1.0); X = cx
        path([(X - sw, Y - 62 * u), (X + sw, Y - 62 * u), (X + sw, Y - 14 * u), (X + aw, Y - 14 * u), (X, Y + 46 * u), (X - aw, Y - 14 * u), (X - sw, Y - 14 * u)]); x.fill(); hh = max(17 * u, 1.3); y = Y + 60 * u
        path([(X - 52 * u, y), (X + 62 * u, y), (X + 52 * u, y + hh), (X - 62 * u, y + hh)]); x.fill()
    elif n <= 16: pixels(x, P3, sign, cx, t + h * .63)
    elif n <= 20: pixels(x, P4, sign, cx, t + h * .63)
    else:
        x.select_font_face(FONT, c.FONT_SLANT_NORMAL, c.FONT_WEIGHT_BOLD); fs = (88 if len(sign) == 3 else 108) * u; o = c.FontOptions(); o.set_antialias(c.ANTIALIAS_GRAY); o.set_hint_style(c.HINT_STYLE_NONE); o.set_hint_metrics(c.HINT_METRICS_OFF); x.set_font_options(o); x.set_font_size(fs)
        xb, yb, tw, th, _, _ = x.text_extents(sign); lim = w * .80
        if tw > lim: x.set_font_size(fs * lim / tw); xb, yb, tw, th, _, _ = x.text_extents(sign)
        base = round(t + h * .575 + th / 2) if n <= 48 else t + h * .575 + th / 2; x.move_to(cx - tw / 2 - xb, base); x.text_path(sign); x.fill_preserve()
        if n <= 32: x.set_line_width(.3); x.stroke()
        else: x.new_path()
    return Image.frombuffer('RGBa', (n, n), bytes(s.get_data()), 'raw', 'BGRa', 0, 1).convert('RGBA')
SZ = [16, 20, 24, 32, 40, 48, 64, 96, 256]
if __name__ == '__main__' and sys.argv[1:] == ['others']:
    for nm, (_, (name, born, p)) in OTHERS.items():
        for home in (f'{HERE}/../../{name}', f'{HERE}/../../{born}'): # beside this program, under either of its names
            if os.path.isdir(home): save(f'{home}/{p}', [draw(nm, n) for n in SZ]); print(os.path.normpath(f'{home}/{p}')); break
elif __name__ == '__main__':
    tot = 0; sheet = Image.new('RGB', (1500, len(T) * 150 + 10), (255, 255, 255)); sheet.paste((25, 25, 25), (750, 0, 1500, sheet.height))
    for j, nm in enumerate(T):
        p = f'{HERE}/ft-{nm}.ico'; save(p, [draw(nm, n) for n in SZ]); tot += os.path.getsize(p)
        for side in (0, 750):
            X = side + 14; y = j * 150 + 75; big = draw(nm, 128); sheet.paste(big, (X, y - 64), big); X += 146
            for n in (96, 64, 48, 40, 32, 24, 20, 16): im = draw(nm, n); sheet.paste(im, (X, y - n // 2), im); X += n + 14
    sheet.save('/tmp/ft.png'); print('total', tot)
