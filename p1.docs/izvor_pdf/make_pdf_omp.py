"""PDF o OpenMP paralelizaciji (lab: OpenMP): šta je urađeno, mjerenja, zaključci.

Pokretanje: python p1.docs/izvor_pdf/make_pdf_omp.py p1.docs/lab4_OpenMP/PRS_OpenMP.pdf

Brojke se čitaju iz p1.bench/results/*_summary.csv i micro_limits.txt (ne upisuju
se ručno), pa PDF uvijek odgovara commitovanim mjerenjima.
Screenshot iz renderera (opciono): shot_omp_threads.jpg.
"""
import csv
import os
import sys

from reportlab.graphics.charts.barcharts import VerticalBarChart
from reportlab.graphics.charts.lineplots import LinePlot
from reportlab.graphics.shapes import Drawing, Line, String
from reportlab.graphics.widgets.markers import makeMarker
from reportlab.lib import colors
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.units import mm
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (Image, KeepTogether, Paragraph, Preformatted,
                                SimpleDocTemplate, Spacer, Table, TableStyle)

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
# Kategorijska paleta (fiksni redoslijed, provjerena validatorom: CVD ΔE >= 11.8).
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


def img(name, width):
    from reportlab.lib.utils import ImageReader
    path = os.path.join(HERE, name)
    w, h = ImageReader(path).getSize()
    return Image(path, width=width, height=width * h / w)


def on_page(canvas, doc):
    canvas.saveState()
    canvas.setFont('Arial', 7.8)
    canvas.setFillColor(MUTED)
    canvas.drawString(18 * mm, A4[1] - 11 * mm, 'PRS P11 – Erozija terena · OpenMP paralelizacija')
    canvas.drawRightString(A4[0] - 18 * mm, 10 * mm, f'strana {doc.page}')
    canvas.setStrokeColor(RULE)
    canvas.setLineWidth(0.5)
    canvas.line(18 * mm, A4[1] - 12.5 * mm, A4[0] - 18 * mm, A4[1] - 12.5 * mm)
    canvas.restoreState()


# ── Podaci iz p1.bench/results ──────────────────────────────────────────────────
def load(name):
    with open(os.path.join(RES, name), encoding='ascii') as f:
        return list(csv.DictReader(f))


FIRST = load('omp_summary.csv')          # korak 4: prvo mjerenje (omp)
FUSED = load('omp_fused_summary.csv')    # korak 5.2: omp vs omp-fused, static
SCHED = load('omp_schedule_summary.csv') # korak 5.3: raspodjele za omp-fused
SIZES = [256, 512, 1024, 2048]
THREADS = [2, 4, 6, 8, 10, 12]


def rows(data, size):
    return [r for r in data if int(r['size']) == size]


def tseq(data, size):
    return float(next(r for r in rows(data, size) if r['tag'] == 'seq')['ms_per_step'])


def best(data, size, pred):
    c = [r for r in rows(data, size) if pred(r['tag']) and int(r['threads']) > 1]
    return max(c, key=lambda r: float(r['speedup']))


def get(data, size, tag):
    return next(r for r in rows(data, size) if r['tag'] == tag)


def fmt(x, d=2):
    return f'{float(x):.{d}f}'.replace('.', ',')


def sched_name(tag):
    if '-' not in tag:
        return 'static'
    s = tag.split('-', 1)[1]
    return {'dyn1': 'dynamic,1', 'dyn4': 'dynamic,4', 'guided': 'guided'}.get(s, s)


is_omp = lambda t: t.startswith('omp') and not t.startswith('ompf')
is_ompf_static = lambda t: t.startswith('ompf') and '-' not in t
is_ompf_any = lambda t: t.startswith('ompf')

micro = []
with open(os.path.join(RES, 'micro_limits.txt'), encoding='utf-8') as f:
    for line in f:
        parts = [p.strip() for p in line.split('|')]
        if len(parts) == 6 and parts[0].isdigit():
            micro.append({
                'n': int(parts[0]),
                'cs': parts[1].split()[-1].rstrip('x'),
                'cd': parts[2].split()[-1].rstrip('x'),
                'gbs': parts[3], 'reg': parts[4], 'bar': parts[5],
            })


# ── Grafikoni ────────────────────────────────────────────────────────────────
def speedup_chart():
    """Ubrzanje omp-fused + guided po broju niti, jedna linija po veličini mreže."""
    W, H = PAGE_W, 66 * mm
    d = Drawing(W, H)
    lp = LinePlot()
    lp.x, lp.y = 14 * mm, 9 * mm
    lp.width, lp.height = W - 34 * mm, H - 15 * mm
    data = []
    for size in SIZES:
        pts = [(1, 1.0)]  # 1 nit = T_seq (referenca)
        for n in THREADS:
            pts.append((n, float(get(SCHED, size, f'ompf{n}-guided')['speedup'])))
        data.append(pts)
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
    lp.xValueAxis.valueSteps = [1, 2, 4, 6, 8, 10, 12]
    lp.yValueAxis.valueMin, lp.yValueAxis.valueMax = 0, 3
    lp.yValueAxis.valueSteps = [0, 0.5, 1, 1.5, 2, 2.5, 3]
    for ax in (lp.xValueAxis, lp.yValueAxis):
        ax.labels.fontName = 'Arial'
        ax.labels.fontSize = 7.5
        ax.labels.fillColor = MUTED
        ax.strokeColor = RULE
    lp.xValueAxis.tickDown = 0
    lp.yValueAxis.tickLeft = 0
    lp.yValueAxis.labelTextFormat = lambda v: fmt(v, 1)
    lp.yValueAxis.visibleGrid = 1
    lp.yValueAxis.gridStrokeColor = GRID
    lp.yValueAxis.gridStrokeWidth = 0.4
    d.add(lp)
    # Direktne oznake na kraju linija (identitet nije samo boja); tekst u boji teksta.
    ends = sorted(((data[i][-1][1], SIZES[i], i) for i in range(len(SIZES))), reverse=True)
    last_y = None
    for val, size, i in ends:
        y = lp.y + lp.height * val / 3.0
        if last_y is not None and last_y - y < 9:
            y = last_y - 9
        last_y = y
        d.add(Line(lp.x + lp.width + 2, lp.y + lp.height * val / 3.0, lp.x + lp.width + 6, y + 2.5,
                   strokeColor=SERIES[i], strokeWidth=1))
        d.add(String(lp.x + lp.width + 8, y, f'{size}²', fontName='Arial', fontSize=7.8, fillColor=INK))
    d.add(String(lp.x, H - 4, 'ubrzanje S', fontName='Arial', fontSize=7.5, fillColor=MUTED))
    d.add(String(lp.x + lp.width / 2, 1, 'broj niti', fontName='Arial', fontSize=7.5,
                 fillColor=MUTED, textAnchor='middle'))
    return d


def variants_chart():
    """Najbolje ubrzanje po veličini: omp, omp-fused static, omp-fused najbolja raspodjela."""
    W, H = PAGE_W, 58 * mm
    d = Drawing(W, H)
    bc = VerticalBarChart()
    bc.x, bc.y = 14 * mm, 9 * mm
    bc.width, bc.height = W - 20 * mm, H - 22 * mm
    bc.data = [
        [float(best(FIRST, s, is_omp)['speedup']) for s in SIZES],
        [float(best(SCHED, s, is_ompf_static)['speedup']) for s in SIZES],
        [float(best(SCHED, s, is_ompf_any)['speedup']) for s in SIZES],
    ]
    bc.categoryAxis.categoryNames = [f'{s}²' for s in SIZES]
    bc.valueAxis.valueMin, bc.valueAxis.valueMax = 0, 3
    bc.valueAxis.valueSteps = [0, 0.5, 1, 1.5, 2, 2.5, 3]
    bc.valueAxis.labelTextFormat = lambda v: fmt(v, 1)
    bc.valueAxis.visibleGrid = 1
    bc.valueAxis.gridStrokeColor = GRID
    bc.valueAxis.gridStrokeWidth = 0.4
    bc.groupSpacing = 10
    bc.barSpacing = 2  # razmak između stubića iste grupe
    for i in range(3):
        bc.bars[i].fillColor = SERIES[i]
        bc.bars[i].strokeColor = None
    for ax in (bc.categoryAxis, bc.valueAxis):
        ax.labels.fontName = 'Arial'
        ax.labels.fontSize = 7.8
        ax.labels.fillColor = MUTED
        ax.strokeColor = RULE
    bc.valueAxis.tickLeft = 0
    bc.categoryAxis.tickDown = 0
    d.add(bc)
    # Legenda u jednom redu iznad grafikona.
    labels = ['omp (kernel po kernel)', 'omp-fused, static', 'omp-fused, najbolja raspodjela']
    x = bc.x
    for i, lab in enumerate(labels):
        from reportlab.graphics.shapes import Rect
        d.add(Rect(x, H - 8, 7, 7, fillColor=SERIES[i], strokeColor=None))
        d.add(String(x + 10, H - 7, lab, fontName='Arial', fontSize=7.8, fillColor=INK))
        x += 10 + pdfmetrics.stringWidth(lab, 'Arial', 7.8) + 14
    d.add(String(bc.x, H - 17, 'najbolje ubrzanje S', fontName='Arial', fontSize=7.5, fillColor=MUTED))
    return d


# ── Sadržaj ──────────────────────────────────────────────────────────────────
story = []
story.append(P('OpenMP paralelizacija simulacije erozije', title))
story.append(P('PRS P11 · Shallow-water + erozija terena (virtual pipe, Mei et al. 2007) · '
               '29. 11. 2026 · i7-1355U, GCC 16.2, libgomp (OpenMP 5.2)', subtitle))

b256 = best(SCHED, 256, is_ompf_any)
b512 = best(SCHED, 512, is_ompf_any)
b1024 = best(SCHED, 1024, is_ompf_any)
b2048 = best(SCHED, 2048, is_ompf_any)
story.append(note(
    f'<b>Ukratko.</b> Svaki korak simulacije je paralelizovan po redovima mreže i daje '
    f'<b>bit-identičan</b> rezultat kao sekvencijalna verzija, za svaki broj niti. Najbolje ubrzanje: '
    f'<b>{fmt(b256["speedup"])}×</b> na 256², <b>{fmt(b512["speedup"])}×</b> na 512², '
    f'<b>{fmt(b1024["speedup"])}×</b> na 1024² i <b>{fmt(b2048["speedup"])}×</b> na 2048². '
    f'Više od ~2–3× ovaj laptop ne može dati: velike mreže ograničava propusnost RAM-a (zasiti je već '
    f'jedna nit), a male cijena sinhronizacije niti u libgomp-u na Windowsu. Oba ograničenja su '
    f'izmjerena posebnim mikro-testom.'))
story.append(Spacer(1, 6))

story.append(P('1. Šta je urađeno', h1))
story += bullets([
    f'<b>Infrastruktura:</b> CMake opcija {C("PRS_ENABLE_OPENMP")}; na MinGW-u se linkuje s '
    f'{C("-fopenmp")}, pa je OpenMP runtime statički i u {C(".exe")} i u {C("prs_erosion.dll")} '
    f'(renderer i dalje dobija jedan DLL). Sve radi i bez OpenMP-a.',
    f'<b>Dva OpenMP backenda</b> uz referentni {C("seq")}: {C("omp")} (svaki kernel sa svojim '
    f'{C("parallel for")}) i {C("omp-fused")} (cijeli korak u jednoj regiji, 3 prolaza, 2 barijere).',
    f'<b>Raspodjela</b> se bira pri pokretanju ({C("schedule(runtime)")}, opcija {C("--schedule")}): '
    f'{C("static")}, {C("dynamic[,N]")}, {C("guided[,N]")}.',
    f'<b>Testovi:</b> svih 10 polja mreže bit po bit za 1, 2, 3, 4, 7 i 12 niti, sve raspodjele, '
    f'neparne dimenzije, mreže s manje redova nego niti. Provjereno da test pada kad se ukloni potrebna '
    f'barijera. Ukupno 100 testova, prolaze i bez OpenMP-a.',
    f'<b>Mjerenje:</b> {C("p1.bench/bench_omp.ps1")} mjeri {C("seq")} i sve varijante u istoj sesiji '
    f'(isprepleteno, 5 ponavljanja, medijan; punjač, „Best performance“). '
    f'{C("p1.bench/micro_limits.cpp")} mjeri granice same mašine.',
    f'<b>Renderer:</b> novi DLL ({C("prs_erosion_set_threads")}) i slider <i>Threads</i> u sceni.',
])

story.append(P('2. Zašto se korak može paralelizovati', h1))
story.append(P('Svaka faza piše samo polja <b>vlastite ćelije</b>, a od susjeda čita samo ono što se u toj '
               'fazi ne mijenja (ili je u drugom baferu, double buffering). Nema redukcija ni zavisnosti '
               'od redoslijeda obrade, pa nema ni data race-a, a rezultat ne zavisi od podjele posla.'))
story.append(table([
    ['Faza', 'Čita od susjeda', 'Piše'],
    ['fluks', f'{C("b")}, {C("d")} (ne mijenjaju se)', 'svoj fluks (4 smjera)'],
    ['transport sedimenta, prolaz 1 / 2', f'– / fluks, {C("r")}, stari {C("s")}', f'svoj {C("r")} / {C("sNext")}'],
    ['voda + brzina', 'fluks (ne mijenja se)', f'svoje {C("d")}, {C("u")}, {C("v")}'],
    ['erozija i depozicija', f'stari {C("b")}', f'{C("bNext")}, svoje {C("s")} i stijena'],
    ['kiša, izvori, isparavanje', '–', f'svoje {C("d")}'],
], [48 * mm, 62 * mm, PAGE_W - 110 * mm]))
story.append(P('Posao se dijeli po redovima mreže; unutrašnja petlja po x ostaje ista (za kasniji SIMD). '
               'Izvori vode se dodaju red po red, istim redoslijedom kao u seq, pa ni preklopljeni izvori '
               'ne pišu istovremeno u istu ćeliju.', caption))

story.append(P('3. Spojeni korak (omp-fused)', h1))
story.append(P('Prvo mjerenje (omp, kernel po kernel) dalo je samo 1,25–2,1×. Mikro-test je pokazao zašto: '
               'barijera u libgomp-u na Windowsu košta skoro koliko i cijela paralelna regija, a korak ih ima '
               'oko 7; uz to RAM zasiti već jedna nit. Zato je korak preuređen u jednu regiju s 3 prolaza '
               'kroz mrežu:'))
story.append(Preformatted(
    '#pragma omp parallel\n'
    '{\n'
    '  A: kiša + izvori (po redovima)            // fluks treba d SUSJEDA poslije kiše\n'
    '     -- barijera --\n'
    '  B: fluks + udio sedimenta r               // r zavisi samo od vlastitog fluksa\n'
    '     -- barijera --\n'
    '  C: transport + voda + erozija + isparavanje, sve za istu ćeliju\n'
    '}   // zamjena bafera b/bNext i s/sNext poslije regije', code))
story.append(P('U prolazu C niko ne piše ono što susjedi čitaju (fluks, r, stari s, stari b), a redoslijed '
               'float operacija po ćeliji je isti kao u seq, pa je i ova varijanta bit-identična. '
               'Umjesto ~7 tačaka sinhronizacije i 7 prolaza kroz memoriju, korak ima 3 i 3.'))

story.append(P('4. Rezultati', h1))
story.append(P(f'Ubrzanje S = T<sub>seq</sub> / T<sub>p</sub>, efikasnost E = S / p. Scenarij kao za T<sub>seq</sub> '
               f'(sloj vode + kiša, sve faze), medijan 5 ponavljanja. Kolona omp je iz prvog mjerenja '
               f'({C("omp_summary.csv")}), ostale iz mjerenja raspodjela ({C("omp_schedule_summary.csv")}); '
               f'svako mjerenje ima vlastiti T<sub>seq</sub> iz iste sesije.'))
rows_best = [['N', 'T<sub>seq</sub>', 'omp', 'omp-fused, static', 'omp-fused, najbolje']]
for s in SIZES:
    o = best(FIRST, s, is_omp)
    fs = best(SCHED, s, is_ompf_static)
    fb = best(SCHED, s, is_ompf_any)
    rows_best.append([
        f'{s}²', f'{fmt(tseq(SCHED, s), 2)} ms',
        f'{fmt(o["speedup"])}× ({o["threads"]} niti)',
        f'{fmt(fs["speedup"])}× ({fs["threads"]})',
        f'<b>{fmt(fb["speedup"])}×</b> ({sched_name(fb["tag"])}, {fb["threads"]} niti, {fmt(fb["ms_per_step"], 2)} ms)',
    ])
story.append(table(rows_best, [16 * mm, 22 * mm, 30 * mm, 32 * mm, PAGE_W - 100 * mm]))
story.append(Spacer(1, 6))
story.append(KeepTogether([variants_chart(),
                           P('Slika 1. Najbolje ubrzanje po veličini mreže za tri varijante (brojke u tabeli iznad).',
                             caption)]))

rows_g = [['N'] + [f'{n} niti' for n in THREADS]]
for s in SIZES:
    vals = [get(SCHED, s, f'ompf{n}-guided') for n in THREADS]
    top = max(float(v['speedup']) for v in vals)
    rows_g.append([f'{s}²'] + [
        (f'<b>{fmt(v["speedup"])}</b>' if float(v['speedup']) == top else fmt(v['speedup'])) +
        f' / {fmt(v["efficiency"])}' for v in vals])
story.append(KeepTogether([
    speedup_chart(),
    P('Slika 2. omp-fused s guided raspodjelom: ubrzanje po broju niti (1 nit = T<sub>seq</sub>). '
      'Tabela ispod: S / E, najbolje podebljano.', caption),
    table(rows_g, [16 * mm] + [(PAGE_W - 16 * mm) / 6] * 6),
]))

story.append(P('5. Uticaj raspodjele i cijena OpenMP-a', h1))
s256_4 = fmt(get(SCHED, 256, 'ompf4')['speedup'])
g256_4 = fmt(get(SCHED, 256, 'ompf4-guided')['speedup'])
one = [(s, get(SCHED, s, 'ompf1')['speedup']) for s in SIZES]
one_f = [(s, get(FUSED, s, 'omp1')['speedup']) for s in SIZES]
story += bullets([
    f'<b>guided / dynamic,4</b> pomažu na mrežama koje staju u keš, najviše na srednjem broju niti: '
    f'256², 4 niti: static {s256_4}×, guided {g256_4}×. Uzrok su P- i E-jezgra: uz static sve niti '
    f'dobiju isto redova, pa brže niti čekaju sporije na barijeri.',
    '<b>Na 1024² i 2048²</b> raspodjela ne mijenja ništa (razlike u granicama šuma): ograničava memorija.',
    '<b>dynamic,1</b> je uglavnom najgori: dodjela red po red košta više nego što izjednačava.',
    '<b>S 1 niti</b> (S prema seq): omp ' +
    ', '.join(f'{fmt(v)}× ({s}²)' for s, v in one_f) + '; omp-fused ' +
    ', '.join(f'{fmt(v)}× ({s}²)' for s, v in one) +
    '. Na 256²–1024² je OpenMP s 1 niti sporiji (regije, schedule(runtime), složenija spojena petlja); '
    'na 2048² je malo brži, jer tu vrijeme određuje RAM, a spojeni korak manje puta prolazi kroz njega.',
])

story.append(P('6. Granice mašine (micro_limits)', h1))
story.append(P('Mjereno nezavisno od simulacije, da se rezultati mogu porediti s plafonom hardvera '
               f'({C("p1.bench/results/micro_limits.txt")}):'))
rows_m = [['Niti', 'računanje, static', 'računanje, dynamic', 'RAM [GB/s]', 'regija [µs]', 'barijera [µs]']]
for m in micro:
    rows_m.append([str(m['n']), fmt(m['cs']) + '×', fmt(m['cd']) + '×', fmt(m['gbs'], 1),
                   fmt(m['reg'], 1), fmt(m['bar'], 1)])
story.append(table(rows_m, [14 * mm, 30 * mm, 32 * mm, 26 * mm, 26 * mm, PAGE_W - 128 * mm]))
story.append(P('Računanje: lanac sqrt/div bez pristupa memoriji. RAM: triad a = b + s·c na 3 × 64 MB. '
               f'{C("OMP_WAIT_POLICY=active")}, {C("GOMP_SPINCOUNT=infinite")} i {C("OMP_PROC_BIND")} '
               'ne mijenjaju cijenu regije ni barijere (libgomp na MinGW-u čeka preko OS semafora; '
               'vezivanje niti za jezgra nije podržano).', caption))

story.append(P('7. Zaključci', h1))
story += bullets([
    '<b>Velike mreže (1024², 2048²) ograničava RAM.</b> Stanje simulacije je 52 odnosno 208 MB, a jedna '
    'nit već uzme ~14 od ~16–18 GB/s. Najbolje je 2–4 niti; s više niti postaje sporije. Pomaže samo '
    'manje prolazaka kroz memoriju, zato omp-fused (3 prolaza umjesto 7) najviše dobija upravo ovdje.',
    '<b>Male mreže (256²) ograničava sinhronizacija.</b> Korak traje ~1 ms, a svaka barijera 8–48 µs. '
    'U omp verziji kiša i isparavanje traju po ~45 µs, prema 3,5 µs u seq: čist overhead. Bitan je '
    'manji broj barijera, ne samo jedna regija.',
    '<b>Plafon ovog CPU-a je ~6–8×, ne 12×</b> (2 P + 8 E jezgara, 15 W), i to za čisto računanje.',
    '<b>Najbolja varijanta:</b> omp-fused s guided (ili dynamic,4) raspodjelom; 8–12 niti za male, '
    '4 niti za velike mreže. Nju koristi DLL u rendereru.',
    '<b>Moguće dalje:</b> vlastita barijera s aktivnim čekanjem (spin) umjesto libgomp-ove, SIMD '
    'unutrašnjih petlji, blokovska (tiled) obrada za manje čitanja iz RAM-a.',
])

story.append(P('8. Pokretanje', h1))
story.append(Preformatted(
    'cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release\n'
    'cmake --build build\n'
    'build\\erosion_tests.exe\n'
    'build\\erosion_cli.exe --size 512 --rain 0.02 --steps 300 --backend omp-fused --threads 8 --schedule guided\n'
    'build\\micro_limits.exe\n'
    'powershell -ExecutionPolicy Bypass -File p1.bench\\bench_omp.ps1 -Backends omp,omp-fused -Schedules "static;guided"',
    code))

if os.path.exists(os.path.join(HERE, 'shot_omp_threads.jpg')):
    story.append(KeepTogether([
        img('shot_omp_threads.jpg', PAGE_W),
        P('Slika 3. Scena „Erosion (PRS)“ u rendereru: slider <i>Threads</i> (zadano 8) bira broj niti '
          'simulacije preko prs_erosion_set_threads; 1 = sekvencijalna verzija.', caption)]))

doc = SimpleDocTemplate(OUT, pagesize=A4, leftMargin=18 * mm, rightMargin=18 * mm,
                        topMargin=18 * mm, bottomMargin=16 * mm,
                        title='OpenMP paralelizacija – PRS P11', author='PRS P11 tim')
doc.build(story, onFirstPage=on_page, onLaterPages=on_page)
print('upisano:', OUT)
