"""Slike predložaka generatora terena (slika 1 u PRS_generator_terena.pdf).

Pokretanje (iz korijena repozitorija, poslije cmake --build build):
    python p1.docs/izvor_pdf/make_landform_figures.py build/erosion_cli.exe <folder>

Za svaki predložak iz renderera (ErosionScene.cpp, kLandformPresets) pokrene
erosion_cli --terrain landform (256², seed 42) i upiše osjenčen pogled odozgo
kao <folder>/lf_<ime>.png (boja po visini: voda, pijesak, trava, šuma,
stijena, snijeg; svjetlo sa sjeverozapada). Čisti Python, bez Pillow-a;
ReportLab bez Pillow-a čita samo JPEG, pa se PNG konvertuje u JPEG (npr.
PowerShell System.Drawing) i kopira u p1.docs/izvor_pdf/.
"""
import math
import os
import struct
import subprocess
import sys
import zlib

# name, featureSize, mountains, plains, valleys, karst, roughness, warp
PRESETS = [
    ('mixed',     0.50, 0.50, 0.30, 0.40, 0.00, 0.50, 0.50),
    ('mountains', 0.60, 0.90, 0.00, 0.50, 0.00, 0.60, 0.50),
    ('plains',    0.70, 0.10, 0.85, 0.35, 0.00, 0.40, 0.50),
    ('hills',     0.30, 0.20, 0.10, 0.40, 0.00, 0.50, 0.50),
    ('rivers',    0.50, 0.50, 0.20, 1.00, 0.00, 0.50, 0.50),
    ('karst',     0.50, 0.30, 0.10, 0.15, 0.90, 0.60, 0.50),
]
SIZE = 256
HEIGHT_SCALE = 80.0
CELL = 2.0  # kao renderer: 512 jedinica / 256 ćelija

STOPS = [(0.00, (52, 92, 150)), (0.08, (70, 120, 170)), (0.10, (196, 182, 136)), (0.16, (120, 150, 80)),
         (0.40, (70, 115, 55)), (0.62, (120, 112, 98)), (0.84, (150, 148, 145)), (0.92, (245, 246, 248)),
         (1.00, (255, 255, 255))]


def read_pgm(path):
    data = open(path, 'rb').read()
    fields, i = [], 0
    while len(fields) < 4:
        while data[i:i + 1].isspace():
            i += 1
        if data[i:i + 1] == b'#':
            while data[i:i + 1] != b'\n':
                i += 1
            continue
        j = i
        while not data[j:j + 1].isspace():
            j += 1
        fields.append(data[i:j])
        i = j
    i += 1
    w, h, mx = int(fields[1]), int(fields[2]), int(fields[3])
    if mx < 256:
        vals = list(data[i:i + w * h])
    else:
        vals = [data[i + 2 * k] << 8 | data[i + 2 * k + 1] for k in range(w * h)]
    return w, h, [v / mx for v in vals]


def colour(t):
    for (a, ca), (b, cb) in zip(STOPS, STOPS[1:]):
        if t <= b:
            f = (t - a) / (b - a) if b > a else 0.0
            return [ca[c] + (cb[c] - ca[c]) * f for c in range(3)]
    return list(STOPS[-1][1])


def write_png(path, w, h, rows):
    raw = b''.join(b'\x00' + bytes(r) for r in rows)

    def chunk(tag, payload):
        return struct.pack('>I', len(payload)) + tag + payload + struct.pack('>I', zlib.crc32(tag + payload) & 0xFFFFFFFF)

    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) +
                chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def shade(pgm, png):
    w, h, v = read_pgm(pgm)  # PGM je upisan u opsegu [0, heightScale] -> v u [0, 1]
    light = (-0.55, -0.55, 0.63)
    rows = []
    for y in range(h):
        row = []
        for x in range(w):
            def g(xx, yy):
                return v[min(max(yy, 0), h - 1) * w + min(max(xx, 0), w - 1)]
            dx = (g(x + 1, y) - g(x - 1, y)) * HEIGHT_SCALE / (2 * CELL)
            dy = (g(x, y + 1) - g(x, y - 1)) * HEIGHT_SCALE / (2 * CELL)
            n = (-dx, -dy, 1.0)
            ln = math.sqrt(n[0] ** 2 + n[1] ** 2 + 1.0)
            lit = max(0.0, (n[0] * light[0] + n[1] * light[1] + n[2] * light[2]) / ln)
            c = colour(v[y * w + x])
            k = 0.30 + 0.85 * lit
            row += [min(255, int(cc * k)) for cc in c]
        rows.append(row)
    write_png(png, w, h, rows)


def main():
    exe, outdir = os.path.abspath(sys.argv[1]), sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    for name, size, mount, plain, vall, karst, rough, warp in PRESETS:
        pgm = os.path.join(outdir, f'lf_{name}.pgm')
        subprocess.run([exe, '--size', str(SIZE), '--terrain', 'landform', '--seed', '42',
                        '--feature-size', str(size), '--mountains', str(mount), '--plains', str(plain),
                        '--valleys', str(vall), '--karst', str(karst), '--roughness', str(rough),
                        '--warp', str(warp), '--height-scale', str(HEIGHT_SCALE), '--gen-threads', '0',
                        '--out', pgm, '--water-out', os.path.join(outdir, 'water.pgm')],
                       check=True, stdout=subprocess.DEVNULL)
        shade(pgm, os.path.join(outdir, f'lf_{name}.png'))
        print('upisano:', os.path.join(outdir, f'lf_{name}.png'))


if __name__ == '__main__':
    main()
