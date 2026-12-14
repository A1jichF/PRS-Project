"""PDF o generatoru terena po oblicima reljefa (slajderi): šta je urađeno, kako radi,
paralelizacija (SIMD + OpenMP), mjerenja i integracija u renderer.

Pokretanje: python p1.docs/izvor_pdf/make_pdf_landform.py p1.docs/lab5_generator_terena/PRS_generator_terena.pdf

Brojke se čitaju iz p1.bench/results/landform_summary.csv i landform_micro.txt (ne upisuju
se ručno), pa PDF uvijek odgovara commitovanim mjerenjima. Slike: lf_*.jpg (predlošci
odozgo, make_landform_figures.py) i shot_lf_*.jpg (screenshotovi iz renderera).
Isti stil i paleta kao make_pdf_simd.py.
"""
import csv
import os
import re
import sys

from reportlab.graphics.charts.barcharts import VerticalBarChart
from reportlab.graphics.charts.lineplots import LinePlot
from reportlab.graphics.shapes import Drawing, Line, Rect, String
from reportlab.graphics.widgets.markers import makeMarker
from reportlab.lib import colors
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.units import mm
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (Image, KeepTogether, Paragraph, Preformatted, SimpleDocTemplate,
                                Spacer, Table, TableStyle)

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
RES = os.path.join(ROOT, 'p1.bench', 'results')
OUT = sys.argv[1]

F = 'C:/Windows/Fonts/'
pdfmetrics.registerFont(TTFont('Arial', F + 'arial.ttf'))
pdfmetrics.registerFont(TTFont('Arial-Bold', F + 'arialbd.ttf'))
pdfmetrics.registerFont(TTFont('Arial-Italic', F + 'ariali.ttf'))
pdfmetrics.registerFont(TTFont('Arial-BoldItalic', F + 'arialbi.ttf'))
pdfmetrics.registerFont(TTFont('Consolas', F + 'consola.ttf'))
pdfmetrics.registerFontFamily('Arial', normal='Arial', bold='Arial-Bold',
                              italic='Arial-Italic', boldItalic='Arial-BoldItalic')

INK = colors.HexColor('#1f2933')
MUTED = colors.HexColor('#5f6b76')
ACCENT = colors.HexColor('#1d5fa8')
RULE = colors.HexColor('#d5dbe1')
GRID = colors.HexColor('#e6eaee')
SHADE = colors.HexColor('#f2f5f8')
NOTE = colors.HexColor('#fff7e6')
NOTE_EDGE = colors.HexColor('#e0a526')
# Ista kategorijska paleta i redoslijed kao make_pdf_omp.py / make_pdf_simd.py
# (provjerena validatorom; svaki grafikon ima i tabelu s brojkama i direktne oznake).
SERIES = [colors.HexColor(h) for h in ('#257de0', '#f47230', '#00b894', '#f2a600')]

body = ParagraphStyle('body', fontName='Arial', fontSize=9.6, leading=13.4, textColor=INK, spaceAfter=5)
small = ParagraphStyle('small', parent=body, fontSize=8.4, leading=11.2, textColor=MUTED, spaceAfter=3)
caption = ParagraphStyle('caption', parent=small, spaceBefore=3, spaceAfter=9)
cell = ParagraphStyle('cell', parent=body, fontSize=8.7, leading=11.6, spaceAfter=0)
cellb = ParagraphStyle('cellb', parent=cell, fontName='Arial-Bold')
h1 = ParagraphStyle('h1', parent=body, fontName='Arial-Bold', fontSize=13.5, leading=17,
                    textColor=ACCENT, spaceBefore=12, spaceAfter=6, keepWithNext=1)
title = ParagraphStyle('title', parent=body, fontName='Arial-Bold', fontSize=19, leading=23, spaceAfter=4)
subtitle = ParagraphStyle('subtitle', parent=body, fontSize=9.6, textColor=MUTED, spaceAfter=10)
bullet = ParagraphStyle('bullet', parent=body, leftIndent=12, bulletIndent=2, spaceAfter=3)
code = ParagraphStyle('code', fontName='Consolas', fontSize=8.2, leading=10.6, textColor=INK,
                      backColor=SHADE, borderPadding=(5, 6, 5, 6), leftIndent=6, rightIndent=6,
                      spaceBefore=4, spaceAfter=9)

PAGE_W = A4[0] - 36 * mm


def P(text, style=body):
    return Paragraph(text, style)


def C(text):
    return f'<font name="Consolas" size="8.6">{text}</font>'


def bullets(items):
    return [Paragraph(t, bullet, bulletText='•') for t in items]


def table(rows, widths, header=True):
    data = [[P(c, cellb if header and r == 0 else cell) for c in row] for r, row in enumerate(rows)]
    t = Table(data, colWidths=widths, repeatRows=1 if header else 0)
    style = [
        ('VALIGN', (0, 0), (-1, -1), 'TOP'),
        ('LINEBELOW', (0, 0), (-1, -1), 0.4, RULE),
        ('TOPPADDING', (0, 0), (-1, -1), 3.5),
        ('BOTTOMPADDING', (0, 0), (-1, -1), 3.5),
        ('LEFTPADDING', (0, 0), (-1, -1), 4),
        ('RIGHTPADDING', (0, 0), (-1, -1), 4),
    ]
    if header:
        style += [('BACKGROUND', (0, 0), (-1, 0), SHADE), ('LINEBELOW', (0, 0), (-1, 0), 0.8, MUTED)]
    t.setStyle(TableStyle(style))
    return t


def note(text):
    t = Table([[P(text, cell)]], colWidths=[PAGE_W])
    t.setStyle(TableStyle([
        ('BACKGROUND', (0, 0), (-1, -1), NOTE),
        ('LINEBEFORE', (0, 0), (0, -1), 2.5, NOTE_EDGE),
        ('LEFTPADDING', (0, 0), (-1, -1), 8),
        ('TOPPADDING', (0, 0), (-1, -1), 6),
        ('BOTTOMPADDING', (0, 0), (-1, -1), 6),
    ]))
    return t


def on_page(canvas, doc):
    canvas.saveState()
    canvas.setFont('Arial', 7.8)
    canvas.setFillColor(MUTED)
    canvas.drawString(18 * mm, A4[1] - 11 * mm, 'PRS P11 – Erozija terena · Generator terena (slajderi)')
    canvas.drawRightString(A4[0] - 18 * mm, 10 * mm, f'strana {doc.page}')
    canvas.setStrokeColor(RULE)
    canvas.setLineWidth(0.5)
    canvas.line(18 * mm, A4[1] - 12.5 * mm, A4[0] - 18 * mm, A4[1] - 12.5 * mm)
    canvas.restoreState()


def jpeg_size(path):
    """(širina, visina) JPEG-a iz SOF markera (bez Pillow-a)."""
    with open(path, 'rb') as f:
        data = f.read()
    i = 2
    while i < len(data):
        if data[i] != 0xFF:
            i += 1
            continue
        marker = data[i + 1]
        length = int.from_bytes(data[i + 2:i + 4], 'big')
        if marker in (0xC0, 0xC1, 0xC2):
            h = int.from_bytes(data[i + 5:i + 7], 'big')
            w = int.from_bytes(data[i + 7:i + 9], 'big')
            return w, h
        i += 2 + length
    raise ValueError(path)


def img(name, width):
    path = os.path.join(HERE, name)
    w, h = jpeg_size(path)
    return Image(path, width=width, height=width * h / w)


# ── Podaci ───────────────────────────────────────────────────────────────────
def load(name):
    with open(os.path.join(RES, name), encoding='ascii') as f:
        return list(csv.DictReader(f))


DATA = load('landform_summary.csv')
SIZES = [256, 512, 1024, 2048]
THREADS = [1] + sorted({int(r['threads']) for r in DATA if int(r['threads']) > 1})


def get(size, tag):
    return next(r for r in DATA if int(r['size']) == size and r['tag'] == tag)


def simd_tag(n):
    return 'gensimd' if n == 1 else f'gensimd{n}'


def seq_tag(n):
    return 'genseq' if n == 1 else f'genseq{n}'


def best(size, prefix):
    cand = [r for r in DATA if int(r['size']) == size and re.fullmatch(prefix + r'\d*', r['tag'])]
    return max(cand, key=lambda r: float(r['speedup']))


def fmt(x, d=2):
    return f'{float(x):.{d}f}'.replace('.', ',')


def micro():
    """{'avx2'|'sse2': {naziv: (skalarno ns, simd ns, ubrzanje)}} iz landform_micro.txt."""
    out, cur = {}, None
    for line in open(os.path.join(RES, 'landform_micro.txt'), encoding='utf-8'):
        h = re.match(r'## (\w+)', line)
        if h:
            cur = out.setdefault(h.group(1).lower(), {})
            continue
        m = re.match(r'\s*(\w+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)x', line)
        if m and cur is not None:
            cur[m.group(1)] = (float(m.group(2)), float(m.group(3)), float(m.group(4)))
    return out


MICRO = micro()


# ── Grafikoni ────────────────────────────────────────────────────────────────
def axis_style(*axes):
    for ax in axes:
        ax.labels.fontName = 'Arial'
        ax.labels.fontSize = 7.8
        ax.labels.fillColor = MUTED
        ax.strokeColor = RULE


def legend(d, x, y, labels):
    for i, lab in enumerate(labels):
        d.add(Rect(x, y, 7, 7, fillColor=SERIES[i], strokeColor=None))
        d.add(String(x + 10, y + 1, lab, fontName='Arial', fontSize=7.8, fillColor=INK))
        x += 10 + pdfmetrics.stringWidth(lab, 'Arial', 7.8) + 14


BAR_LABELS = ['SIMD, 1 nit', 'samo OpenMP (najbolje)', 'SIMD + OpenMP (najbolje)']


def bar_values():
    return [
        [float(get(s, 'gensimd')['speedup']) for s in SIZES],
        [float(best(s, 'genseq')['speedup']) for s in SIZES],
        [float(best(s, 'gensimd')['speedup']) for s in SIZES],
    ]


def nice_max(v):
    return max(4, int(v) + (2 - int(v) % 2))


def variants_chart():
    W, H = PAGE_W, 60 * mm
    vals = bar_values()
    top = nice_max(max(max(v) for v in vals))
    d = Drawing(W, H)
    bc = VerticalBarChart()
    bc.x, bc.y = 14 * mm, 9 * mm
    bc.width, bc.height = W - 20 * mm, H - 24 * mm
    bc.data = vals
    bc.categoryAxis.categoryNames = [f'{s}²' for s in SIZES]
    bc.valueAxis.valueMin, bc.valueAxis.valueMax = 0, top
    bc.valueAxis.valueSteps = list(range(0, top + 1, 2))
    bc.valueAxis.labelTextFormat = lambda v: f'{v:.0f}'
    bc.valueAxis.visibleGrid = 1
    bc.valueAxis.gridStrokeColor = GRID
    bc.valueAxis.gridStrokeWidth = 0.4
    bc.groupSpacing = 10
    bc.barSpacing = 2
    for i in range(len(vals)):
        bc.bars[i].fillColor = SERIES[i]
        bc.bars[i].strokeColor = None
    axis_style(bc.categoryAxis, bc.valueAxis)
    bc.valueAxis.tickLeft = 0
    bc.categoryAxis.tickDown = 0
    d.add(bc)
    legend(d, bc.x, H - 8, BAR_LABELS)
    d.add(String(bc.x, H - 18, 'ubrzanje S = T(skalarno, 1 nit) / T', fontName='Arial', fontSize=7.5,
                 fillColor=MUTED))
    return d


def threads_chart():
    """SIMD + OpenMP: ubrzanje od niti S_simd = T(gensimd) / T(gensimdN), linija po veličini."""
    W, H = PAGE_W, 64 * mm
    data = [[(n, float(get(s, simd_tag(n))['S_simd'])) for n in THREADS] for s in SIZES]
    top = nice_max(max(v for line in data for _, v in line))
    d = Drawing(W, H)
    lp = LinePlot()
    lp.x, lp.y = 14 * mm, 9 * mm
    lp.width, lp.height = W - 34 * mm, H - 15 * mm
    lp.data = data
    for i, _ in enumerate(SIZES):
        lp.lines[i].strokeColor = SERIES[i]
        lp.lines[i].strokeWidth = 1.6
        lp.lines[i].symbol = makeMarker(['FilledCircle', 'FilledSquare', 'FilledDiamond', 'FilledTriangle'][i])
        lp.lines[i].symbol.fillColor = SERIES[i]
        lp.lines[i].symbol.strokeColor = colors.white
        lp.lines[i].symbol.strokeWidth = 0.6
        lp.lines[i].symbol.size = 5
    lp.xValueAxis.valueMin, lp.xValueAxis.valueMax = 1, THREADS[-1]
    lp.xValueAxis.valueSteps = THREADS
    lp.yValueAxis.valueMin, lp.yValueAxis.valueMax = 0, top
    lp.yValueAxis.valueSteps = list(range(0, top + 1, 1 if top <= 8 else 2))
    lp.yValueAxis.labelTextFormat = lambda v: f'{v:.0f}'
    axis_style(lp.xValueAxis, lp.yValueAxis)
    lp.xValueAxis.tickDown = 0
    lp.yValueAxis.tickLeft = 0
    lp.yValueAxis.visibleGrid = 1
    lp.yValueAxis.gridStrokeColor = GRID
    lp.yValueAxis.gridStrokeWidth = 0.4
    d.add(lp)
    ends = sorted(((data[i][-1][1], SIZES[i], i) for i in range(len(SIZES))), reverse=True)
    last_y = None
    for val, size, i in ends:
        y = lp.y + lp.height * val / top
        if last_y is not None and last_y - y < 9:
            y = last_y - 9
        last_y = y
        d.add(Line(lp.x + lp.width + 2, lp.y + lp.height * val / top, lp.x + lp.width + 6, y + 2.5,
                   strokeColor=SERIES[i], strokeWidth=1))
        d.add(String(lp.x + lp.width + 8, y, f'{size}²', fontName='Arial', fontSize=7.8, fillColor=INK))
    d.add(String(lp.x, H - 4, 'ubrzanje od niti (SIMD u oba): T(SIMD, 1 nit) / T(SIMD, N niti)',
                 fontName='Arial', fontSize=7.5, fillColor=MUTED))
    d.add(String(lp.x + lp.width / 2, 1, 'broj niti', fontName='Arial', fontSize=7.5,
                 fillColor=MUTED, textAnchor='middle'))
    return d


# ── Sadržaj ──────────────────────────────────────────────────────────────────
story = []
story.append(P('Generator terena po oblicima reljefa: slajderi, SIMD i OpenMP', title))
story.append(P('PRS P11 · Shallow-water + erozija terena · 8. 12. 2026 · i7-1355U (2 P + 8 E jezgara, AVX2), '
               'GCC 16.2, OpenMP 5.2', subtitle))

b256, b512 = best(256, 'gensimd'), best(512, 'gensimd')
story.append(note(
    '<b>Ukratko.</b> Asistent je na labu tražio slajdere koji utiču na generisanje terena (planinski, '
    'ravnica, uvale…). Napravljen je novi generator u našem DLL-u s 7 slajdera i 6 predložaka, uključen '
    'u scenu renderera. Svaka ćelija se računa nezavisno, pa je generisanje paralelizovano s '
    '<b>OpenMP nitima i SIMD-om (AVX2)</b>, bit-identično sa skalarnom verzijom. Ubrzanje prema skalarnoj '
    f'verziji s 1 niti: <b>{fmt(b256["speedup"])}×</b> na 256² ({fmt(b256["ms"], 2)} ms), '
    f'<b>{fmt(b512["speedup"])}×</b> na 512² ({fmt(b512["ms"], 2)} ms), pa se teren u rendereru '
    'regeneriše <b>dok se slajder vuče</b>. Za razliku od erozije (ograničena memorijom), ovo je čisto '
    'računanje, pa se dobro ubrzava i na velikim mrežama.'))
story.append(Spacer(1, 6))

story.append(P('1. Šta je urađeno', h1))
story += bullets([
    f'<b>Generator</b> {C("erosion::generateLandform")} ({C("p1.include/erosion/Landform.h")}, '
    f'{C("p1.src/Landform.cpp")}): visina ćelije iz slojeva šuma, svaki sloj vodi jedan slajder.',
    f'<b>SIMD i niti:</b> matematika jedne ćelije je u {C("p1.src/LandformCell.h")} (bez grananja, bez tabela); '
    f'skalarni red i {C("#pragma omp simd")} red ({C("p1.src/LandformSimd.cpp")}, AVX2 ili SSE2) koriste '
    f'istu funkciju; OpenMP dijeli redove ({C("schedule(dynamic, 2)")}).',
    f'<b>C API v4:</b> {C("prs_erosion_generate_terrain")} + {C("PrsTerrainSettings")} (ne treba handle, '
    'rezultat se daje kao teren u create/reset); ostatak API-ja nepromijenjen.',
    f'<b>CLI:</b> {C("--terrain landform")} i {C("--mountains --plains --valleys --karst --roughness")} '
    f'{C("--feature-size --warp")}, za mjerenje {C("--gen-backend --gen-threads --gen-repeat --gen-csv")}.',
    f'<b>Renderer:</b> sekcija <i>Terrain</i>: izbor generatora (naš ili enginov), predlošci, slajderi, '
    '<i>Live preview</i>, vrijeme generisanja.',
    '<b>Testovi</b> (ukupno 129): opseg, determinizam, bit-identičnost skalarno / SIMD / 1–12 niti za '
    'širine koje nisu višekratnik 8 (1, 2, 3, 7, 9, 17…), nezavisnost od rezolucije, da svaki slajder '
    'radi ono što kaže, DLL = statička biblioteka.',
    f'<b>Mjerenje:</b> {C("p1.bench/bench_landform.ps1")} (punjač, „Best performance“, 1 nit vezana za '
    'P-jezgro, isprepleteno, 5 procesa × 5 generisanja, medijan najkraćih).',
])

story.append(P('2. Kako generator radi', h1))
story.append(P('Visina je zbir slojeva u [0, 1] (pa × heightScale), <b>bez normalizacije po mapi</b>. Stari '
               'fBm generator razvuče svaki teren na pun opseg [min, max], pa bi „ravnica“ opet postala '
               'brdovita; ovdje svaki slajder ima isto značenje na svakom seedu. Koordinate su normalizovane '
               'preko mreže, pa isti seed daje isti oblik na 256², 512² i 1024² (test to provjerava tačno, bit '
               'po bit, na parnim tačkama mreže 2n−1).'))
story.append(table([
    ['Sloj', 'Šum', 'Slajder', 'Šta radi'],
    ['Krivudavost', 'fBm, 3 oktave (domain warp)', 'Warp', 'pomjeri koordinate svih slojeva: izvijeni grebeni i doline umjesto okruglih mrlja'],
    ['Osnova', 'fBm, 5 oktava', 'Roughness', 'blaga brda; hrapavost = persistence (udio sitnih oktava)'],
    ['Regije', 'fBm, 3 oktave, niska frekv.', 'Mountains, Plains', 'maske: gdje su planine, gdje ravnice (u ravnici nema planina)'],
    ['Planine', 'ridged multifractal, 5 okt.', 'Mountains', 'oštri grebeni (1 − |šum|)², detalji se gomilaju na grebenu; udio i visina'],
    ['Ravnice', 'fBm, 2 oktave', 'Plains', 'visina se povuče na nizak nivo i spljošti (ostane 12 % reljefa)'],
    ['Doline', '|fBm| blizu 0', 'Valleys', 'vijugave linije; teren se spusti, dublje u višem terenu (prosijeku i planine)'],
    ['Uvale', 'Worley (3×3 ćelije)', 'Karst', 'okrugla zatvorena udubljenja s ravnim dnom; voda ih napuni u jezera'],
    ['Veličina', '–', 'Feature size', 'osnovna frekvencija: 8 (sitno) do 1,5 (krupno) brda preko mape'],
], [22 * mm, 38 * mm, 25 * mm, PAGE_W - 85 * mm]))
story.append(P('Na kraju meko ograničenje na [0, 1] (racionalna funkcija iznad 0,8 i ispod 0,08), da vrhovi '
               'i dna ne budu odsječeni u ravne platoe. Slajder 0 isključuje sloj tačno (visina 0).', caption))

presets = [('lf_mixed.jpg', 'Mixed (zadano)'), ('lf_mountains.jpg', 'Mountains'), ('lf_plains.jpg', 'Plains'),
           ('lf_hills.jpg', 'Hills'), ('lf_rivers.jpg', 'River valleys'), ('lf_karst.jpg', 'Karst depressions')]
cw = (PAGE_W - 8) / 3
cells = [[img(f, cw - 6) for f, _ in presets[i:i + 3]] for i in (0, 3)]
labels = [[P(f'<b>{n}</b>', small) for _, n in presets[i:i + 3]] for i in (0, 3)]
grid = Table([cells[0], labels[0], cells[1], labels[1]], colWidths=[cw] * 3)
grid.setStyle(TableStyle([('ALIGN', (0, 0), (-1, -1), 'CENTER'), ('LEFTPADDING', (0, 0), (-1, -1), 2),
                          ('RIGHTPADDING', (0, 0), (-1, -1), 2), ('TOPPADDING', (0, 0), (-1, -1), 1),
                          ('BOTTOMPADDING', (0, 0), (-1, -1), 1)]))
story.append(KeepTogether([grid, P('Slika 1. Predlošci iz renderera, odozgo (seed 42, 256², osjenčeno, boja po '
                                   'visini: pijesak, trava, stijena, snijeg). Ista mapa, samo drugi slajderi.',
                                   caption)]))

story.append(P('3. Paralelizacija', h1))
story.append(P('Visina ćelije zavisi samo od njenih koordinata i slajdera: nema susjeda, nema globalnih suma '
               '(normalizacija po mapi je namjerno izbačena), nema stanja. To je idealan slučaj (<i>embarrassingly '
               'parallel</i>): OpenMP niti dobijaju redove, a unutar reda SIMD radi 8 ćelija odjednom.'))
story.append(Preformatted(
    '#pragma omp parallel for schedule(dynamic, 2) num_threads(threads)   // Landform.cpp\n'
    'for (int y = 0; y < height; ++y)\n'
    '    rowSimd(out + y * width, y, width, c);\n'
    '\n'
    'void rowSimd(float* out, int y, int width, const Consts& cref) {    // LandformSimd.cpp\n'
    '    const Consts c = cref;                 // lokalna kopija (vidi tabelu ispod)\n'
    '    #pragma omp simd\n'
    '    for (int x = 0; x < width; ++x)\n'
    '        out[x] = lfCell(x * c.coordScale, y * c.coordScale, c) * c.heightScale;\n'
    '}', code))
story.append(P('Redovi su jednako skupi, ali P-jezgro je ~2× brže od E-jezgra, pa je raspodjela '
               '<i>dynamic</i> (statička bi čekala E-jezgra). Ćelija ima oko 25 šumova (svaki 4 hash-a), pa '
               'je red dovoljno velik da cijena raspodjele ne smeta.', caption))
story.append(P('<b>Da bi GCC vektorizovao petlju</b> trebalo je riješiti četiri prepreke. Prva verzija s '
               f'{C("#pragma omp simd")} uopšte nije bila vektorizovana, a izvještaj ({C("-fopt-info-vec-all")}, '
               f'{C("-fdump-tree-ifcvt/vect")}) je redom pokazivao:'))
story.append(table([
    ['GCC poruka', 'Uzrok', 'Rješenje (isti rezultat bit po bit)'],
    ['unsupported control flow', f'{C("c ? a : b")} u ovako velikoj petlji GCC ostavi kao skokove (if-konverzija odustane)',
     f'izbor bitovnom maskom: {C("(a & m) | (b & ~m)")}, promjena predznaka = xor bita predznaka'],
    ['relevant stmt not supported: (bool)', f'maska {C("0 - ((h >> k) & 1)")}: GCC je prepozna i vrati u 1-bitni bool, koji ne zna vektorizovati',
     f'maska iz aritmetičkog pomaka: {C("(int)(h << (31-k)) >> 31")}'],
    ['unsupported control flow', f'floor preko {C("i - (i > x)")} i poređenje „ima li uvala“ postaju skokovi',
     f'floor: {C("i + (bits(x - i) >> 31)")}; uvala: {C("(r - prag) >> 31")}'],
    ['latch block not empty', f'upis u {C("out[x]")} (float*) može promijeniti polja {C("c")} (float), pa ih GCC čita u svakoj iteraciji',
     f'lokalna kopija {C("const Consts c = cref")} (adresa se ne vidi izvana)'],
], [36 * mm, 66 * mm, PAGE_W - 102 * mm]))
story.append(P('Poslije toga: „loop vectorized using 32 byte vectors“ (AVX2, 8 ćelija), ostatak reda s 16 B '
               '(SSE, 4 ćelije); bez AVX2 u buildu 16 B. Svi izbori su tačne kopije bitova, a +, −, ×, ÷ i √ su '
               'tačno zaokruženi u IEEE 754 (bez FMA: -ffp-contract=off), pa SIMD i skalarna verzija daju '
               'isti rezultat bit po bit. Isti header uključuju oba fajla (static always_inline), a AVX2 objekat '
               f'izvozi samo {C("rowSimd")} (provjereno s {C("nm")}).', caption))

story.append(P('4. Rezultati', h1))
rows_1 = [['N', 'skalarno, 1 nit', 'SIMD, 1 nit', 'samo OpenMP', 'SIMD + OpenMP']]
for s in SIZES:
    sq, sd, bo, bs = get(s, 'genseq'), get(s, 'gensimd'), best(s, 'genseq'), best(s, 'gensimd')
    rows_1.append([
        f'{s}²', f'{fmt(sq["ms"], 2)} ms<br/><font size="7.4" color="#5f6b76">{fmt(sq["mcells_per_s"], 1)} Mćel/s</font>',
        f'{fmt(sd["speedup"])}×<br/><font size="7.4" color="#5f6b76">{fmt(sd["ms"], 2)} ms</font>',
        f'{fmt(bo["speedup"])}×<br/><font size="7.4" color="#5f6b76">{bo["threads"]} niti, {fmt(bo["ms"], 2)} ms</font>',
        f'<b>{fmt(bs["speedup"])}×</b><br/><font size="7.4" color="#5f6b76">{bs["threads"]} niti, {fmt(bs["ms"], 2)} ms, '
        f'E = {fmt(bs["efficiency"])}</font>',
    ])
story.append(P('Ubrzanje S = T(skalarno, 1 nit) / T iz iste sesije; medijan 5 procesa, svaki uzima najkraće od 5 '
               f'generisanja ({C("p1.bench/results/landform_summary.csv")}). Zadani slajderi.'))
story.append(table(rows_1, [16 * mm, 32 * mm, 30 * mm, 38 * mm, PAGE_W - 116 * mm]))
story.append(Spacer(1, 6))
story.append(KeepTogether([
    variants_chart(),
    P('Slika 2. Ubrzanje po veličini mreže: SIMD s jednom niti, najbolje samo s nitima, najbolje SIMD + niti.',
      caption),
]))

rows_t = [['N'] + [str(n) for n in THREADS]]
for s in SIZES:
    v = [float(get(s, simd_tag(n))['S_simd']) for n in THREADS]
    topv = max(v)
    rows_t.append([f'{s}²'] + [f'<b>{fmt(x)}</b>' if x == topv else fmt(x) for x in v])
story.append(KeepTogether([
    threads_chart(),
    P('Slika 3. Koliko dodaju niti kad SIMD već radi: T(SIMD, 1 nit) / T(SIMD, N niti). Tabela ispod, najbolje '
      'podebljano. Do 2 niti rade oba P-jezgra; od 4 niti se dodaju E-jezgra (~2× sporija), pa idealno '
      'ubrzanje s 12 niti nije 12 nego oko 2 + 8/2 ≈ 6 „P-jezgara“ (uz HT drugu nit na P-jezgru i manje).',
      caption),
    table(rows_t, [16 * mm] + [(PAGE_W - 16 * mm) / len(THREADS)] * len(THREADS)),
]))

story.append(P('5. Zamka: „skalarna“ referenca je bila vektorizovana', h1))
av, ss = MICRO['avx2'], MICRO['sse2']
story.append(P('Prvo mjerenje je pokazalo da SIMD s jednom niti daje samo ~2,5×, iako AVX2 radi 8 ćelija '
               'odjednom. Mikro-mjerenje dijelova ćelije (ispod) je za istu matematiku dalo ~6×, a njegova '
               'skalarna ćelija je bila 2,3× sporija od „skalarnog“ generatora iz biblioteke. Uzrok: matematika '
               'je napisana bez grananja (zbog SIMD-a), pa je GCC -O3 i <b>skalarnu petlju</b> u '
               f'{C("Landform.cpp")} sam vektorizovao sa SSE2 (4 ćelije; „loop vectorized using 16 byte '
               'vectors“). Poređenje je dakle bilo AVX2 prema SSE2, a ne prema skalarnom kodu. Referentna petlja '
               f'sada ima {C("#pragma GCC novector")}, a sve brojke u ovom dokumentu su iz ponovljenog mjerenja.'))
names = {'hash': 'hash (3 množenja cijelih brojeva)', 'noise': 'jedan gradient šum (4 hash-a)',
         'karst': 'uvale: Worley 3×3 (9 hash-eva, √, ÷)', 'cell': 'cijela ćelija (lfCell)'}
rows_m = [['Dio ćelije', 'skalarno', 'SSE2 (4)', 'AVX2 (8)', 'SSE2 ×', 'AVX2 ×']]
for k in ('hash', 'noise', 'karst', 'cell'):
    a, b, sp = av[k]
    rows_m.append([names[k], f'{fmt(a, 1)} ns', f'{fmt(ss[k][1], 1)} ns', f'{fmt(b, 1)} ns',
                   f'{fmt(ss[k][2])}×', f'<b>{fmt(sp)}×</b>'])
story.append(P(f'Vrijeme po ćeliji, 1 nit na P-jezgru ({C("p1.bench/landform_micro.cpp")}, '
               f'{C("p1.bench/results/landform_micro.txt")}); SSE2 i AVX2 su ista {C("omp simd")} petlja prevedena '
               'bez i s -mavx2:'))
story.append(table(rows_m, [62 * mm, 22 * mm, 22 * mm, 22 * mm, 18 * mm, PAGE_W - 146 * mm]))
story.append(P(f'Sam hash (samo cjelobrojna množenja, xor i pomaci) dostiže {fmt(av["hash"][2])}× od mogućih 8×; '
               f'šum i uvale, gdje uz to ide float aritmetika, konverzije float ↔ int (floor, hash) i izbori '
               f'bitovnim maskama, oko {fmt(av["noise"][2], 1)}–{fmt(av["karst"][2], 1)}×, a cijela ćelija '
               f'{fmt(av["cell"][2])}×. Zašto baš toliko po instrukcijama nije posebno mjereno. SSE2 (4 trake) daje '
               f'{fmt(ss["cell"][2])}×, pa udvostručenje širine (AVX2) daje još '
               f'{fmt(av["cell"][2] / ss["cell"][2])}×. Za razliku od erozije na velikim mrežama ovdje nema '
               'čekanja na memoriju, pa se SIMD ubrzanje vidi na svim veličinama.', caption))

story.append(P('6. Generator i erozija: računanje prema memoriji', h1))
story.append(P('Generator po ćeliji računa ~25 šumova i upiše 4 B; erozija po koraku pročita i upiše ~112 B, a '
               'računa malo. Zato se ponašaju suprotno:'))
story.append(table([
    ['', 'Erozija (korak, lab 4)', 'Generator (ovaj lab)'],
    ['Ograničenje', 'propusnost RAM-a (~16 GB/s) od 1024²', 'računanje (ALU), na svim veličinama'],
    ['Niti na 2048²', 'stanu na ~2× (više niti ne čita brže)', f'{fmt(best(2048, "gensimd")["speedup"])}× ukupno (SIMD + niti)'],
    ['SIMD na 2048², 1 nit', '1,3× (čeka memoriju)', f'{fmt(get(2048, "gensimd")["speedup"])}× (isto kao na malim mrežama)'],
    ['Šta pomaže', 'manje prolaza kroz memoriju (spajanje faza, protočno)', 'više jezgara i šire SIMD jedinice'],
], [30 * mm, 70 * mm, PAGE_W - 100 * mm]))

story.append(P('7. U rendereru', h1))
story.append(P(f'Scena poziva {C("prs_erosion_generate_terrain")} sa svim nitima (generisanje ne zavisi od '
               f'slidera <i>Threads</i> simulacije), pa nove visine daje simulaciji preko {C("prs_erosion_reset")} '
               '(isti handle; stijena se ponovo postavi). Mesh se ionako obnavlja svaki frame, pa pomjeranje '
               f'slajdera košta samo generisanje: na 256² oko {fmt(best(256, "gensimd")["ms"], 1)} ms, na 512² oko '
               f'{fmt(best(512, "gensimd")["ms"], 1)} ms. Uz <i>Live preview</i> se teren mijenja dok se slajder '
               'vuče; bez njega tek kad se pusti.'))
story.append(KeepTogether([
    Table([[img('shot_lf_mixed.jpg', PAGE_W / 2 - 4), img('shot_lf_karst.jpg', PAGE_W / 2 - 4)]],
          colWidths=[PAGE_W / 2] * 2, style=[('LEFTPADDING', (0, 0), (-1, -1), 2),
                                             ('RIGHTPADDING', (0, 0), (-1, -1), 2)]),
    P('Slika 4. Renderer, tab <i>Terr</i>, sekcija <i>Terrain</i>. Lijevo predložak <i>Mixed</i> (planine sa '
      'snijegom, jezera u udubljenjima), desno uvale (<i>Karst</i> 0,9): poslije nekoliko sekundi kiše se '
      'udubljenja napune u jezera.', caption),
]))

story.append(P('8. Pokretanje', h1))
story.append(Preformatted(
    'cmake --build build\n'
    'build\\erosion_tests.exe                                    # 129 testova\n'
    'build\\erosion_cli.exe --size 512 --terrain landform --mountains 0.9 --karst 0.6 --out t.pgm\n'
    'build\\erosion_cli.exe --size 512 --terrain landform --gen-threads 8 --gen-repeat 5\n'
    'powershell -ExecutionPolicy Bypass -File p1.bench\\bench_landform.ps1\n'
    'cd ..\\opengl-forward-renderer\\build\\test-app; .\\TestApp.exe  # 7 = Erosion, tab Terr', code))

doc = SimpleDocTemplate(OUT, pagesize=A4, leftMargin=18 * mm, rightMargin=18 * mm,
                        topMargin=18 * mm, bottomMargin=16 * mm,
                        title='Generator terena po oblicima reljefa – PRS P11', author='PRS P11 tim')
doc.build(story, onFirstPage=on_page, onLaterPages=on_page)
print('upisano:', OUT)
