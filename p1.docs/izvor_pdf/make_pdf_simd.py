"""PDF o SIMD vektorizaciji (lab: OpenMP + SIMD): šta je urađeno, mjerenja, zaključci.

Pokretanje: python p1.docs/izvor_pdf/make_pdf_simd.py p1.docs/lab4_OpenMP/PRS_SIMD.pdf

Brojke se čitaju iz p1.bench/results/simd_summary.csv, simd_pipe_summary.csv,
vec_seq.txt i vec_simd.txt (ne upisuju se ručno), pa PDF uvijek odgovara
commitovanim mjerenjima. Isti stil i paleta kao make_pdf_omp.py.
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
from reportlab.platypus import (KeepTogether, Paragraph, Preformatted, SimpleDocTemplate,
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
# Kategorijska paleta, fiksni redoslijed (validate_palette.js: sve PASS, CVD ΔE >= 11,8;
# kontrast < 3:1 pa svaki grafikon ima tabelu s brojkama i direktne oznake).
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
    canvas.drawString(18 * mm, A4[1] - 11 * mm, 'PRS P11 – Erozija terena · SIMD (AVX2) vektorizacija')
    canvas.drawRightString(A4[0] - 18 * mm, 10 * mm, f'strana {doc.page}')
    canvas.setStrokeColor(RULE)
    canvas.setLineWidth(0.5)
    canvas.line(18 * mm, A4[1] - 12.5 * mm, A4[0] - 18 * mm, A4[1] - 12.5 * mm)
    canvas.restoreState()


# ── Podaci ───────────────────────────────────────────────────────────────────
def load(name):
    with open(os.path.join(RES, name), encoding='ascii') as f:
        return list(csv.DictReader(f))


SIMD = load('simd_summary.csv')       # korak 5: seq, simd, avx2, ompf/ompfsimd/ompfavx
PIPE = load('simd_pipe_summary.csv')  # korak 6: ompfavx vs omppavx/omppsimd (druga sesija)
SIZES = [256, 512, 1024, 2048]
THREADS = [1, 2, 4, 6, 8, 10, 12]


def rows(data, size):
    return [r for r in data if int(r['size']) == size]


def get(data, size, tag):
    return next(r for r in rows(data, size) if r['tag'] == tag)


def best(data, size, pred):
    return max((r for r in rows(data, size) if pred(r['tag'])), key=lambda r: float(r['speedup']))


def fmt(x, d=2):
    return f'{float(x):.{d}f}'.replace('.', ',')


def plain_ompf(t):
    return t.startswith('ompf') and not t.startswith('ompfsimd') and not t.startswith('ompfavx')


def simd_threads(t):
    return t.startswith('ompfsimd') or t.startswith('ompfavx')


def pipe(t):
    return t.startswith('ompp')


BACKEND = {'ompfavx': 'omp-fused-avx2', 'ompfsimd': 'omp-fused-simd', 'ompf': 'omp-fused',
           'omppavx': 'omp-pipe-avx2', 'omppsimd': 'omp-pipe-simd'}


def describe(r):
    """'omp-fused-avx2, 8 niti, guided' iz oznake (npr. ompfavx8-guided)."""
    m = re.match(r'([a-z]+?)(\d+)(?:-(.*))?$', r['tag'])
    name, n, sched = m.group(1), m.group(2), m.group(3) or 'static'
    return f'{BACKEND.get(name, name)}, {n} niti{", " + sched if sched != "static" else ""}'


def vec_report(name):
    """(vektorizovano, ukupno, [(red, petlja, DA/NE, razlog)]) iz p1.bench/vec_report.ps1 izlaza."""
    loops, total = [], None
    with open(os.path.join(RES, name), encoding='utf-8-sig') as f:
        lines = f.read().splitlines()
    for i, line in enumerate(lines):
        m = re.match(r'\s*(\d+): (for .*)$', line)
        if m and i + 1 < len(lines):
            st = re.match(r'\s*-> (DA|NE)\s+\((.*)\)$', lines[i + 1])
            loops.append((int(m.group(1)), m.group(2), st.group(1), st.group(2)))
        t = re.match(r'Vektorizovano: (\d+) od (\d+)', line)
        if t:
            total = (int(t.group(1)), int(t.group(2)))
    return total, loops


VEC_SEQ, VEC_SEQ_LOOPS = vec_report('vec_seq.txt')
VEC_SIMD, _ = vec_report('vec_simd.txt')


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


BAR_LABELS = ['samo OpenMP (omp-fused)', 'AVX2, 1 nit', 'SIMD + niti (spojeno)', 'SIMD + niti, protočno']


def bar_values():
    return [
        [float(best(SIMD, s, plain_ompf)['speedup']) for s in SIZES],
        [float(get(SIMD, s, 'avx2')['speedup']) for s in SIZES],
        [float(best(SIMD, s, simd_threads)['speedup']) for s in SIZES],
        [float(best(PIPE, s, pipe)['speedup']) for s in SIZES],
    ]


def variants_chart():
    """Najbolje ubrzanje po veličini za 4 varijante (stubići, jedna osa)."""
    W, H = PAGE_W, 62 * mm
    d = Drawing(W, H)
    bc = VerticalBarChart()
    bc.x, bc.y = 14 * mm, 9 * mm
    bc.width, bc.height = W - 20 * mm, H - 24 * mm
    bc.data = bar_values()
    bc.categoryAxis.categoryNames = [f'{s}²' for s in SIZES]
    bc.valueAxis.valueMin, bc.valueAxis.valueMax = 0, 9
    bc.valueAxis.valueSteps = list(range(0, 10))
    bc.valueAxis.labelTextFormat = lambda v: f'{v:.0f}'
    bc.valueAxis.visibleGrid = 1
    bc.valueAxis.gridStrokeColor = GRID
    bc.valueAxis.gridStrokeWidth = 0.4
    bc.groupSpacing = 10
    bc.barSpacing = 2
    for i in range(4):
        bc.bars[i].fillColor = SERIES[i]
        bc.bars[i].strokeColor = None
    axis_style(bc.categoryAxis, bc.valueAxis)
    bc.valueAxis.tickLeft = 0
    bc.categoryAxis.tickDown = 0
    d.add(bc)
    legend(d, bc.x, H - 8, BAR_LABELS)
    d.add(String(bc.x, H - 18, 'najbolje ubrzanje S = T_seq / T', fontName='Arial', fontSize=7.5, fillColor=MUTED))
    return d


def threads_chart():
    """omp-fused-avx2 (static): ubrzanje po broju niti, linija po veličini mreže."""
    W, H = PAGE_W, 66 * mm
    d = Drawing(W, H)
    lp = LinePlot()
    lp.x, lp.y = 14 * mm, 9 * mm
    lp.width, lp.height = W - 34 * mm, H - 15 * mm
    data = [[(n, float(get(SIMD, s, f'ompfavx{n}')['speedup'])) for n in THREADS] for s in SIZES]
    lp.data = data
    for i, _ in enumerate(SIZES):
        lp.lines[i].strokeColor = SERIES[i]
        lp.lines[i].strokeWidth = 1.6
        lp.lines[i].symbol = makeMarker(['FilledCircle', 'FilledSquare', 'FilledDiamond', 'FilledTriangle'][i])
        lp.lines[i].symbol.fillColor = SERIES[i]
        lp.lines[i].symbol.strokeColor = colors.white
        lp.lines[i].symbol.strokeWidth = 0.6
        lp.lines[i].symbol.size = 5
    lp.xValueAxis.valueMin, lp.xValueAxis.valueMax = 1, 12
    lp.xValueAxis.valueSteps = THREADS
    lp.yValueAxis.valueMin, lp.yValueAxis.valueMax = 0, 9
    lp.yValueAxis.valueSteps = list(range(0, 10))
    lp.yValueAxis.labelTextFormat = lambda v: f'{v:.0f}'
    axis_style(lp.xValueAxis, lp.yValueAxis)
    lp.xValueAxis.tickDown = 0
    lp.yValueAxis.tickLeft = 0
    lp.yValueAxis.visibleGrid = 1
    lp.yValueAxis.gridStrokeColor = GRID
    lp.yValueAxis.gridStrokeWidth = 0.4
    d.add(lp)
    # Direktne oznake na kraju linija (identitet nije samo boja); tekst u boji teksta.
    ends = sorted(((data[i][-1][1], SIZES[i], i) for i in range(len(SIZES))), reverse=True)
    last_y = None
    for val, size, i in ends:
        y = lp.y + lp.height * val / 9.0
        if last_y is not None and last_y - y < 9:
            y = last_y - 9
        last_y = y
        d.add(Line(lp.x + lp.width + 2, lp.y + lp.height * val / 9.0, lp.x + lp.width + 6, y + 2.5,
                   strokeColor=SERIES[i], strokeWidth=1))
        d.add(String(lp.x + lp.width + 8, y, f'{size}²', fontName='Arial', fontSize=7.8, fillColor=INK))
    d.add(String(lp.x, H - 4, 'ubrzanje S (omp-fused-avx2, static)', fontName='Arial', fontSize=7.5,
                 fillColor=MUTED))
    d.add(String(lp.x + lp.width / 2, 1, 'broj niti', fontName='Arial', fontSize=7.5,
                 fillColor=MUTED, textAnchor='middle'))
    return d


# ── Sadržaj ──────────────────────────────────────────────────────────────────
story = []
story.append(P('SIMD (AVX2) vektorizacija simulacije erozije', title))
story.append(P('PRS P11 · Shallow-water + erozija terena (virtual pipe, Mei et al. 2007) · '
               '30. 11. 2026 · i7-1355U (AVX2, bez AVX-512), GCC 16.2, OpenMP 5.2', subtitle))

bests = [max((best(SIMD, s, simd_threads), best(PIPE, s, pipe)), key=lambda r: float(r['speedup']))
         for s in SIZES]
story.append(note(
    '<b>Ukratko.</b> Kerneli su vektorizovani na dva načina, s <b>#pragma omp simd</b> (kompajler) i '
    'ručnim <b>AVX2 intrinsics</b>, i spojeni s OpenMP nitima. Sve verzije daju <b>bit-identičan</b> '
    'rezultat kao sekvencijalna. Najbolje ubrzanje: ' +
    ', '.join(f'<b>{fmt(b["speedup"])}×</b> na {s}²' for s, b in zip(SIZES, bests)) +
    f' (samo OpenMP: {fmt(best(SIMD, 256, plain_ompf)["speedup"])}× do '
    f'{fmt(best(SIMD, 512, plain_ompf)["speedup"])}×). Jedna AVX2 nit je na 256² brža od svih niti '
    'bez SIMD-a. Velike mreže ograničava propusnost RAM-a; tu je pomoglo samo manje čitanja iz '
    'memorije (spojeni i protočni korak).'))
story.append(Spacer(1, 6))

story.append(P('1. Šta je urađeno', h1))
story += bullets([
    f'<b>Analiza:</b> {C("p1.bench/vec_report.ps1")} iz GCC izvještaja ({C("-fopt-info-vec")}) pravi listu '
    f'petlji s razlogom zašto nisu vektorizovane.',
    f'<b>Varijanta A</b> ({C("p1.src/KernelsSimd.cpp")}): matematika ćelije prepisana bez grananja '
    f'({C("p1.src/CellOps.h")}), unutrašnjost reda u {C("#pragma omp simd")} petlji.',
    f'<b>Varijanta B</b> ({C("p1.src/KernelsAvx2.cpp")}): ručni AVX2 ({C("__m256")}, 8 float-ova), izbor '
    f'umjesto grana ({C("_mm256_blendv_ps")}), maskirani upis stijene.',
    f'<b>Spajanje s nitima:</b> SIMD funkcije za jedan red ({C("p1.src/RowKernels.h")}) koje poziva spojeni '
    f'OpenMP korak; za velike mreže protočna obrada kroz cache.',
    f'<b>Backendi:</b> {C("simd")}, {C("avx2")}, {C("omp-fused-simd")}, {C("omp-fused-avx2")}, '
    f'{C("omp-pipe-simd")}, {C("omp-pipe-avx2")} ({C("--backend")} u CLI-ju, CSV oznake).',
    '<b>Prenosivost:</b> AVX2 kod je samo u fajlovima prevedenim s <i>-mavx2</i>; pri pokretanju se '
    'provjerava procesor, a bez AVX2 se pada na SSE2 (<i>omp simd</i>) ili skalarnu verziju. Radi i bez '
    'OpenMP-a i bez AVX2 u buildu.',
    '<b>Testovi:</b> svih 10 polja bit po bit za sve backende, širine koje nisu višekratnik 8, mreže '
    'od 1–3 ćelije, 1–12 niti i sve raspodjele, sve kombinacije parametara (stijena, prigušenje, '
    'Froude, termalna, SL). Provjereno da test pada kad se promijeni redoslijed sabiranja ili izostavi '
    'upis stijene. Ukupno 121 test.',
    f'<b>Mjerenje:</b> {C("p1.bench/bench_simd.ps1")} (seq i sve varijante u istoj sesiji, isprepleteno, '
    '5 ponavljanja, medijan, punjač, „Best performance“).',
    '<b>Renderer:</b> nova DLL; <i>set_threads</i> sam bira najbržu varijantu; zadano 2 niti.',
])

story.append(P('2. Polazna tačka: šta kompajler sam vektorizuje', h1))
story.append(P(f'GCC {C("-O3 -mavx2")} je u sekvencijalnom kodu vektorizovao <b>{VEC_SEQ[0]} od {VEC_SEQ[1]}</b> '
               f'petlji, samo kišu i isparavanje (petlje bez susjeda i bez grananja). Sve glavne petlje '
               f'odbija ({C("p1.bench/results/vec_seq.txt")}):'))
reasons = {}
for _, src, st, why in VEC_SEQ_LOOPS:
    if st == 'NE':
        key = 'unsupported control flow' if 'control flow' in why else (
            'nepravilno čitanje (gather)' if 'data ref' in why else (
                'vanjska petlja (gnijezdo)' if ('loop nest' in why or why == '?') else why))
        reasons[key] = reasons.get(key, 0) + 1
story.append(table([['Razlog (GCC)', 'Petlji', 'Uzrok u kodu']] + [
    ['unsupported control flow', str(reasons.get('unsupported control flow', 0)),
     f'rubovi mreže ({C("if (x > 0)")}), grana erozija/depozicija, uslovno dijeljenje '
     f'({C("if (sum > 0) K = …/sum")})'],
    ['vanjska petlja (gnijezdo)', str(reasons.get('vanjska petlja (gnijezdo)', 0)),
     'petlja po y: vektorizuje se samo unutrašnja (po x), to je očekivano'],
    ['nepravilno čitanje (gather)', str(reasons.get('nepravilno čitanje (gather)', 0)),
     'semi-Lagrangian advekcija čita s(x − u·dt) na adresi koja zavisi od brzine'],
], [44 * mm, 16 * mm, PAGE_W - 60 * mm]))

story.append(P('3. Kako je kod pripremljen za vektorizaciju', h1))
story.append(P('Isti matematički izrazi i isti redoslijed operacija kao u seq; mijenja se samo <i>kada</i> '
               'se nešto računa, ne i <i>kako</i>:'))
story += bullets([
    '<b>Nema uslovnog dijeljenja:</b> dijeli se uvijek, a rezultat se odbaci izborom kad ne treba '
    '(npr. uz sum = 0 je 0/0 = NaN, ali se uzme K = 1).',
    '<b>Obje grane pa izbor:</b> erozija i depozicija (i grana „tlo odneseno do stijene“) se računaju '
    'obje, a rezultat bira maska. U skalarnom kodu je to bilo 1,9× sporije (izmjereno u fazi A), u '
    'SIMD-u je to jedini način.',
    '<b>Rubovi odvojeno:</b> prvi i zadnji stupac i red su skalarni (ista funkcija, s provjerama), a '
    'unutrašnjost reda nema nijedan if.',
    f'<b>{C("-fno-trapping-math")}</b> (samo SIMD fajlovi): uz zadani {C("-ftrapping-math")} GCC i '
    f'množenje u jednoj grani {C("c ? a*b : x")} smatra mogućim FP izuzetkom, pa ga ne smije izračunati '
    f'unaprijed i petlja ostaje skalarna. Ne mijenja nijednu vrijednost (nije {C("-ffast-math")}).',
])
story.append(Preformatted(
    '// seq (grana, uslovno dijeljenje)          // SIMD (izbor, dijeljenje uvijek)\n'
    'if (sum > 0) {                               kRaw = min(1, d*l2 / (sum*dt));\n'
    '    K = min(1, d*l2 / (sum*dt));             K    = sum > 0 ? kRaw : 1;  // blendv\n'
    '    f *= K;                                  f   *= K;                   // f*1 == f\n'
    '}', code))
story.append(P(f'Rezultat: vektorizovano svih 8 ciljanih petlji, 8 float-ova po instrukciji '
               f'({VEC_SIMD[0]} od {VEC_SIMD[1]} petlji u fajlu; ostale su vanjske petlje po y, izvori vode i '
               f'skalarni rubni red; {C("p1.bench/results/vec_simd.txt")}).', caption))

story.append(P('4. Bit-identičnost', h1))
story.append(P('SIMD verzija daje <b>isti rezultat bit po bit</b> kao sekvencijalna, za svaki backend i broj '
               'niti, pa se ne koristi tolerancija u testovima. To vrijedi jer:'))
story += bullets([
    'AVX2 sabiranje, množenje, dijeljenje i korijen su tačno zaokruženi po IEEE 754, isto kao skalarni;',
    f'nema FMA: {C("-mavx2")} bez {C("-mfma")} i {C("-ffp-contract=off")} (a·b+c u jednoj instrukciji '
    'zaokružuje drugačije);',
    'redoslijed sabiranja je isti, npr. ((l + r) + t) + b, a ne (l + r) + (t + b);',
    f'{C("std::max(a, b)")} = {C("_mm256_max_ps(b, a)")}: MAXPS vraća drugi operand kad su jednaki '
    f'(+0/−0) ili je jedan NaN; poređenja su uređena ({C("_CMP_GT_OQ")}).',
])

story.append(P('5. Spajanje s nitima i protočna obrada', h1))
story.append(P('SIMD kerneli rade po redovima, pa ih spojeni OpenMP korak (jedna regija, 2 barijere) poziva '
               'za svaki red: OpenMP niti × 8 SIMD traka. Za velike mreže je dodana protočna varijanta:'))
story.append(Preformatted(
    '#pragma omp parallel                          // omp-pipe-avx2 / omp-pipe-simd\n'
    '{\n'
    '  A: kiša + izvori                  -- barijera --\n'
    '  svaka nit, svoj blok redova [y0, y1):\n'
    '    B(y0), B(y1-1)                  -- barijera --   // granični redovi prije susjeda\n'
    '    za y = y0+1 .. y1-1:  B(y); C(y-1)                // C čita B-ov rezultat iz L2\n'
    '    C(y1-1)                         -- barijera --\n'
    '  (D: termalna erozija)\n'
    '}', code))
story.append(P('B = fluks + udio sedimenta, C = transport + voda + erozija + isparavanje. Unutar bloka B(y) '
               'čita d redova y−1..y+1, a C je do tada napisao d samo za redove ≤ y−2; granični redovi '
               'susjednih blokova su izračunati prije barijere. Raspodjela je uvijek statička.', caption))

story.append(P('6. Rezultati', h1))
rows_1 = [['N', 'T<sub>seq</sub>', 'simd (1 nit)', 'avx2 (1 nit)', 'omp-fused-avx2, 1 nit']]
for s in SIZES:
    rows_1.append([f'{s}²', f'{fmt(get(SIMD, s, "seq")["ms_per_step"], 2)} ms',
                   f'{fmt(get(SIMD, s, "simd")["speedup"])}×', f'{fmt(get(SIMD, s, "avx2")["speedup"])}×',
                   f'{fmt(get(SIMD, s, "ompfavx1")["speedup"])}×'])
story.append(P('<b>Jedna nit.</b> Ubrzanje S = T<sub>seq</sub> / T prema seq iz iste sesije, medijan 5 '
               f'pokretanja ({C("p1.bench/results/simd_summary.csv")}). Zadnja kolona je spojeni korak s 1 niti '
               '(isti kod kao s nitima, ali manje prolaza kroz memoriju).'))
story.append(table(rows_1, [16 * mm, 24 * mm, 30 * mm, 30 * mm, PAGE_W - 100 * mm]))
story.append(Spacer(1, 6))

vals = bar_values()
rows_b = [['N'] + BAR_LABELS]
for j, s in enumerate(SIZES):
    picks = [best(SIMD, s, plain_ompf), get(SIMD, s, 'avx2'), best(SIMD, s, simd_threads), best(PIPE, s, pipe)]
    top = max(v[j] for v in vals)
    out = [f'{s}²']
    for k, r in enumerate(picks):
        txt = f'{fmt(vals[k][j])}×'
        txt = f'<b>{txt}</b>' if vals[k][j] == top else txt
        out.append(txt + (f'<br/><font size="7.4" color="#5f6b76">{describe(r)}, {fmt(r["ms_per_step"], 3)} ms</font>'
                          if k != 1 else f'<br/><font size="7.4" color="#5f6b76">{fmt(r["ms_per_step"], 3)} ms</font>'))
    rows_b.append(out)
story.append(KeepTogether([
    variants_chart(),
    P('Slika 1. Najbolje ubrzanje po veličini mreže (svaka varijanta s najboljim brojem niti i '
      'raspodjelom). Protočna varijanta je iz posebnog mjerenja istog dana '
      f'({C("simd_pipe_summary.csv")}), s vlastitim T<sub>seq</sub>.', caption),
    table(rows_b, [16 * mm] + [(PAGE_W - 16 * mm) / 4] * 4),
]))
story.append(Spacer(1, 10))

rows_t = [['N'] + [f'{n}' for n in THREADS]]
for s in SIZES:
    v = [float(get(SIMD, s, f'ompfavx{n}')['speedup']) for n in THREADS]
    top = max(v)
    rows_t.append([f'{s}²'] + [f'<b>{fmt(x)}</b>' if x == top else fmt(x) for x in v])
story.append(KeepTogether([
    threads_chart(),
    P('Slika 2. omp-fused-avx2 (static): ubrzanje po broju niti. Na 256² je najbolje 2 niti, na '
      '1024²/2048² se sve zaustavi na ~2× (RAM). Tabela: S po broju niti, najbolje podebljano.', caption),
    table(rows_t, [16 * mm] + [(PAGE_W - 16 * mm) / len(THREADS)] * len(THREADS)),
]))

story.append(P('7. Zašto velike mreže ne idu dalje: propusnost RAM-a', h1))
t2048_f = float(get(PIPE, 2048, 'ompfavx2')['ms_per_step'])
t2048_p = float(best(PIPE, 2048, pipe)['ms_per_step'])
t1024_f = float(get(PIPE, 1024, 'ompfavx2')['ms_per_step'])
t1024_p = float(best(PIPE, 1024, pipe)['ms_per_step'])
cells = 2048 * 2048
story.append(P('Broj float-ova koje jedan korak prenese kroz RAM po ćeliji (čitanje + upis), procjena po '
               'prolazima spojenog koraka:'))
story.append(table([
    ['Prolaz', 'Čita', 'Piše', 'spojeno', 'protočno'],
    ['A: kiša', 'd', 'd', '2', '2'],
    ['B: fluks + udio', 'b, d, fluks ×4', 'fluks ×4, rate', '11', '11'],
    ['C: transport, voda, erozija, isparavanje', 's, fluks ×4, rate, d, b, r', 'sn, d, u, v, bn, r', '15',
     '7 (fluks, rate, d, b iz L2; r samo gdje se mijenja)'],
    ['<b>ukupno</b>', '', '', '<b>28 (112 B)</b>', '<b>20 (80 B)</b>'],
], [46 * mm, 38 * mm, 30 * mm, 18 * mm, PAGE_W - 132 * mm]))
mb_f, mb_p = cells * 112 / 1e6, cells * 80 / 1e6
story.append(P(f'Na 2048² je to {fmt(mb_f, 0)} MB odnosno {fmt(mb_p, 0)} MB po koraku. Uz izmjerenih ~16 GB/s '
               f'(micro_limits) to daje ≈ {fmt(mb_f / 16, 1)} ms i ≈ {fmt(mb_p / 16, 1)} ms, a izmjereno je '
               f'{fmt(t2048_f, 1)} ms (spojeno, 2 niti) i {fmt(t2048_p, 1)} ms (protočno). Dakle oba su na '
               f'zidu memorije, a protočna obrada dobija upravo onoliko koliko manje čita. Na 1024²: '
               f'{fmt(t1024_f, 2)} → {fmt(t1024_p, 2)} ms. Na 256²/512² protočnost ne pomaže, jer cijelo '
               f'stanje (3,4 / 13 MB) ionako stoji u cacheu.'))

story.append(P('8. Zaključci', h1))
story += bullets([
    '<b>Na malim mrežama SIMD daje više od niti.</b> Jedna AVX2 nit (~6× na 256²) je brža od najboljeg '
    'OpenMP rezultata bez SIMD-a (~2,6×): dijeljenje, koje je bilo usko grlo (VTune: FP divider 52 % '
    'ciklusa), sada ide 8 odjednom.',
    '<b>Ručni AVX2 ≈ #pragma omp simd.</b> Razlika je u granicama šuma. Kad je kod pripremljen (bez grana '
    'i uslovnog dijeljenja, -fno-trapping-math), kompajler vektorizuje jednako dobro; omp simd je kraći '
    'i prenosiv, AVX2 daje punu kontrolu (maskirani upis).',
    '<b>Niti uz SIMD: manje je više na malim mrežama.</b> Korak na 256² traje ~0,2 ms, a barijera '
    '8–48 µs; s više od 2 niti dolaze i E-jezgra (2× sporija). Zato 2 niti (oba P-jezgra) daju najviše.',
    '<b>Velike mreže ograničava RAM</b>, pa SIMD sam daje samo 1,3–1,6×. Pomaže manje prolaza kroz '
    'memoriju: spojeni korak (već s 1 niti ~2×) i protočna obrada kroz cache (još −20 do −30 %).',
    '<b>DLL bira sam:</b> 1 nit = avx2; više niti = omp-fused-avx2 + guided; od 1024² omp-pipe-avx2. '
    'Renderer (256²) koristi zadano 2 niti.',
    '<b>Napomena o mjerenju:</b> apsolutna vremena u ovoj sesiji su ~45 % veća nego ranije (seq 256²: '
    f'{fmt(get(SIMD, 256, "seq")["ms_per_step"], 2)} ms prema 0,97 ms); provjereno je da je seq iz commita '
    'prije SIMD-a jednako brz kao sadašnji, pa je to stanje mašine. Ubrzanja su iz iste sesije i važe.',
])

story.append(P('9. Pokretanje', h1))
story.append(Preformatted(
    'cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release   # -DPRS_ENABLE_AVX2=OFF za SSE2\n'
    'cmake --build build\n'
    'build\\erosion_tests.exe\n'
    'build\\erosion_cli.exe --size 256 --rain 0.02 --steps 1000 --backend avx2\n'
    'build\\erosion_cli.exe --size 2048 --rain 0.02 --steps 20 --backend omp-pipe-avx2 --threads 4\n'
    'powershell -File p1.bench\\vec_report.ps1 -Source p1.src/KernelsSimd.cpp\n'
    'powershell -ExecutionPolicy Bypass -File p1.bench\\bench_simd.ps1', code))

doc = SimpleDocTemplate(OUT, pagesize=A4, leftMargin=18 * mm, rightMargin=18 * mm,
                        topMargin=18 * mm, bottomMargin=16 * mm,
                        title='SIMD (AVX2) vektorizacija – PRS P11', author='PRS P11 tim')
doc.build(story, onFirstPage=on_page, onLaterPages=on_page)
print('upisano:', OUT)
