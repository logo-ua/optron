# The program icon: a shutter of three blades whose opening is the triangle "play" (the same sign as App::drawMark)
import cairocffi as c, io, struct, math, os
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
rgb = lambda v: ((v >> 16 & 255) / 255, (v >> 8 & 255) / 255, (v & 255) / 255)
def draw(n):
    s = c.ImageSurface(c.FORMAT_ARGB32, n, n); x = c.Context(s); m = n / 2; small = n <= 24
    R = m - (0 if n < 32 else n * .012); r = R * (.50 if small else .46)
    at = lambda q, d: (m + q * math.cos(math.radians(d)), m + q * math.sin(math.radians(d)))
    def hit(p, q, u, v):
        ax, ay, bx, by = q[0] - p[0], q[1] - p[1], v[0] - u[0], v[1] - u[1]; t = ((u[0] - p[0]) * by - (u[1] - p[1]) * bx) / (ax * by - ay * bx); return p[0] + ax * t, p[1] + ay * t
    def poly(ps, *stops, line=None):
        x.new_path(); [x.line_to(*p) for p in ps]; x.close_path()
        if len(stops) == 1: x.set_source_rgb(*rgb(stops[0]))
        else:
            g = c.LinearGradient(*stops[0], *stops[1]); g.add_color_stop_rgb(0, *rgb(stops[2])); g.add_color_stop_rgb(1, *rgb(stops[3])); x.set_source(g)
        x.fill()
    H = [at(R, 60 * k) for k in range(6)]; poly(H, 0x1539C4)
    shade = [(0x0C2284, 0x122FAA, 0x1A40D2), (0x1740D1, 0x2558FF, 0x5A8CFF), (0x2A5CFF, 0x1B47E0, 0x1333B4)]
    P = []
    for i in range(3):
        t0, t1, tp = at(r, 120 * i), at(r, 120 * i + 120), at(r, 120 * i - 120); h = [H[(2 * i + k) % 6] for k in range(4)]
        p0, p1 = hit(tp, t0, h[0], h[1]), hit(t0, t1, h[2], h[3]); P.append((t0, p0))
        for q, col in zip(((t0, p0, h[1]), (t0, h[1], h[2]), (t0, h[2], p1)), shade[i]): poly(q, col)
    if n >= 32:                                            # thin light along the edges of the blades and the upper rim
        x.set_line_cap(c.LINE_CAP_BUTT); x.set_line_width(max(.7, n / 150))
        for a, b in P: g = c.LinearGradient(*a, *b); g.add_color_stop_rgba(0, .72, .87, 1, .85); g.add_color_stop_rgba(1, .36, .71, 1, .15); x.set_source(g); x.move_to(*a); x.line_to(*b); x.stroke()
        x.save(); x.new_path(); [x.line_to(*p) for p in H]; x.close_path(); x.clip(); x.set_line_width(max(1.4, n / 75)); g = c.LinearGradient(0, 0, n * .8, n * .5); g.add_color_stop_rgba(0, .55, .78, 1, .8); g.add_color_stop_rgba(1, .36, .71, 1, .05); x.set_source(g); x.move_to(*H[3]); x.line_to(*H[4]); x.line_to(*H[5]); x.stroke(); x.restore()
        g = c.RadialGradient(m, m, 0, m, m, r * 1.75); g.add_color_stop_rgba(0, .36, .71, 1, .55); g.add_color_stop_rgba(1, .11, .31, 1, 0); x.set_source(g); x.arc(m, m, r * 1.75, 0, 7); x.fill()
    T = [at(r, 0), at(r, 120), at(r, 240)]; poly(T, (T[1][0], m), T[0], 0xFFFFFF, 0x9FD3FF if n >= 32 else 0xD6ECFF)
    return Image.frombuffer('RGBa', (n, n), bytes(s.get_data()), 'raw', 'BGRa', 0, 1).convert('RGBA')
def save(path, ims):
    blobs = []
    for im in ims:
        n = im.width
        if n >= 64: b = io.BytesIO(); im.save(b, 'PNG', optimize=True); blobs.append(b.getvalue())
        else: px = im.transpose(Image.FLIP_TOP_BOTTOM).tobytes('raw', 'BGRA'); mask = b'\0' * (((n + 31) // 32 * 4) * n); blobs.append(struct.pack('<IiiHHIIiiII', 40, n, n * 2, 1, 32, 0, len(px) + len(mask), 0, 0, 0, 0) + px + mask)
    o = 6 + 16 * len(ims); f = open(path, 'wb'); f.write(struct.pack('<HHH', 0, 1, len(ims)))
    for im, b in zip(ims, blobs): f.write(struct.pack('<BBBBHHII', im.width & 255, im.width & 255, 0, 0, 1, 32, len(b), o)); o += len(b)
    for b in blobs: f.write(b)
    f.close()
if __name__ == '__main__':
    ims = [draw(n) for n in (16, 20, 24, 32, 40, 48, 64, 128, 256)]; save(HERE + '/optron.ico', ims); ims[-1].save(HERE + '/optron-256.png')
    sheet = Image.new('RGB', (1420, 290), (243, 243, 243)); sheet.paste((32, 32, 32), (710, 0, 1420, 290))
    for side in (0, 710):
        X = side + 12
        for im in reversed(ims): sheet.paste(im, (X, 145 - im.height // 2), im); X += im.width + 12
    sheet.save('/tmp/icons.png')
