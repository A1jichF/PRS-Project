"""Slike za PDF iz PGM izlaza erosion_cli (bez PIL-a: vlastiti PNG pisac).

Promjena terena se crta istom skalom za obje varijante (sa i bez stijene),
da se mogu direktno porediti: crveno = erozija, plavo = taloženje, bijelo = 0.
"""
import struct
import sys
import zlib

D = sys.argv[1]          # folder s PGM-ovima
HS = 80.0                # heightScale (PGM teren je u [0, 80])
DIFF_RANGE = 4.0         # +-4 jedinice za skalu promjene


def read_pgm(path):
    data = open(path, 'rb').read()
    tokens, pos = [], 0
    while len(tokens) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        start = pos
        while not data[pos:pos + 1].isspace():
            pos += 1
        tokens.append(data[start:pos])
    pos += 1
    w, h, mx = int(tokens[1]), int(tokens[2]), int(tokens[3])
    if mx > 255:
        vals = struct.unpack('>%dH' % (w * h), data[pos:pos + 2 * w * h])
    else:
        vals = data[pos:pos + w * h]
    return w, h, [v / mx for v in vals]


def write_png(path, w, h, rgb):
    rows = bytearray()
    for y in range(h):
        rows.append(0)
        rows += rgb[y * w * 3:(y + 1) * w * 3]

    def chunk(tag, payload):
        body = tag + payload
        return struct.pack('>I', len(payload)) + body + struct.pack('>I', zlib.crc32(body) & 0xffffffff)

    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(bytes(rows), 6)) + chunk(b'IEND', b'')
    open(path, 'wb').write(png)


def clamp(x, lo=0.0, hi=1.0):
    return lo if x < lo else hi if x > hi else x


def lerp(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def shaded_terrain(w, h, hgt, scale=HS, cell=2.0):
    """Visina u boji (zeleno -> smeđe -> svijetlo) s osjenčenjem iz nagiba."""
    out = bytearray()
    lo, mid, hi = (0.33, 0.48, 0.30), (0.62, 0.52, 0.38), (0.93, 0.92, 0.90)
    for y in range(h):
        for x in range(w):
            i = y * w + x
            xl, xr = max(0, x - 1), min(w - 1, x + 1)
            yu, yd = max(0, y - 1), min(h - 1, y + 1)
            gx = (hgt[y * w + xr] - hgt[y * w + xl]) * scale / ((xr - xl) * cell)
            gy = (hgt[yd * w + x] - hgt[yu * w + x]) * scale / ((yd - yu) * cell)
            nx, ny, nz = -0.4 * gx, -0.4 * gy, 1.0
            n = (nx * nx + ny * ny + nz * nz) ** 0.5
            light = clamp((nx * -0.5 + ny * -0.6 + nz * 0.62) / n * 1.3, 0.45, 1.0)
            t = hgt[i]
            base = lerp(lo, mid, clamp(t / 0.5)) if t < 0.5 else lerp(mid, hi, clamp((t - 0.5) / 0.5))
            out += bytes(int(255 * clamp(c * light)) for c in base)
    return out


def diverging(w, h, diff):
    red, white, blue = (0.75, 0.16, 0.12), (1.0, 1.0, 1.0), (0.12, 0.35, 0.75)
    out = bytearray()
    for v in diff:
        t = clamp(v / DIFF_RANGE, -1.0, 1.0)
        c = lerp(white, red, -t) if t < 0 else lerp(white, blue, t)
        out += bytes(int(255 * x) for x in c)
    return out


def rock_map(w, h, soil, water=None):
    """Tlo smeđe (svjetlije = deblje), gola stijena tamnosiva, voda plava preko."""
    out = bytearray()
    bare, thin, thick = (0.30, 0.30, 0.32), (0.80, 0.68, 0.50), (0.55, 0.40, 0.24)
    for i, s in enumerate(soil):
        c = bare if s <= 0.004 else lerp(thin, thick, clamp(s))
        if water is not None and water[i] > 0.02:
            c = lerp(c, (0.20, 0.45, 0.85), clamp(0.35 + water[i] * 3.0, 0.0, 0.85))
        out += bytes(int(255 * x) for x in c)
    return out


def montage(panels, gap=8):
    w, h = panels[0][0], panels[0][1]
    total = w * len(panels) + gap * (len(panels) - 1)
    out = bytearray()
    for y in range(h):
        for k, (pw, ph, rgb) in enumerate(panels):
            if k:
                out += b'\xff' * (3 * gap)
            out += rgb[y * pw * 3:(y + 1) * pw * 3]
    return total, h, out


# ── Rijeka: teren, korito, promjena sa i bez stijene ─────────────────────────
w, h, t0 = read_pgm(D + '/t0.pgm')
_, _, t1 = read_pgm(D + '/t1.pgm')
_, _, t2 = read_pgm(D + '/t2.pgm')
_, _, soil0 = read_pgm(D + '/soil0.pgm')
_, _, w1 = read_pgm(D + '/w1.pgm')
d1 = [(a - b) * HS for a, b in zip(t1, t0)]
d2 = [(a - b) * HS for a, b in zip(t2, t0)]
W, H, img = montage([
    (w, h, shaded_terrain(w, h, t0)),
    (w, h, rock_map(w, h, soil0, w1)),
    (w, h, diverging(w, h, d1)),
    (w, h, diverging(w, h, d2)),
])
write_png(D + '/fig_river.png', W, H, img)
print('rijeka: promjena sa stijenom [%.2f, %.2f], bez [%.2f, %.2f]' % (min(d1), max(d1), min(d2), max(d2)))

# ── fBm s tankim tlom: teren, gola stijena poslije kiše, promjena ────────────
w, h, tf0 = read_pgm(D + '/tf0.pgm')
_, _, tf = read_pgm(D + '/tf.pgm')
_, _, soilf = read_pgm(D + '/soilf.pgm')
_, _, wf = read_pgm(D + '/wf.pgm')
df = [(a - b) * HS for a, b in zip(tf, tf0)]
W, H, img = montage([
    (w, h, shaded_terrain(w, h, tf0)),
    (w, h, rock_map(w, h, soilf, wf)),
    (w, h, diverging(w, h, df)),
])
write_png(D + '/fig_fbm.png', W, H, img)
print('fbm: promjena [%.2f, %.2f], golih %.1f %%' % (min(df), max(df), 100.0 * sum(1 for s in soilf if s <= 0.004) / len(soilf)))

# ── Legenda za skalu promjene ────────────────────────────────────────────────
lw, lh = 512, 18
leg = bytearray()
for y in range(lh):
    for x in range(lw):
        v = (x / (lw - 1) * 2.0 - 1.0) * DIFF_RANGE
        leg += diverging(1, 1, [v])
write_png(D + '/fig_legend.png', lw, lh, leg)
