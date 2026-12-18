"""PDF o GPU verziji simulacije (drugi dio, lab 6): OpenGL compute shaderi, kako je
korak preslikan na grafičku, ispravnost, mjerenja na Intel UHD, paket za test na RTX 4070.

Pokretanje: python p2.docs/izvor_pdf/make_pdf_gpu.py p2.docs/lab6_GPU/PRS_GPU.pdf

Brojke se čitaju iz p2.bench/results/gpu_intel_uhd.csv i gpu_intel_uhd_log.txt (izlaz
gpu_bench --validate ... --csv ... --log ...), pa PDF uvijek odgovara commitovanim
mjerenjima. Slike gpu_teren_2048.jpg i gpu_erozija_2048.jpg su iz gpu_bench --erode
(BMP pretvoren u JPEG). Isti stil i paleta kao PDF-ovi prvog dijela (p1.docs/izvor_pdf).
"""
import csv
import os
import re
import sys

from reportlab.graphics.charts.barcharts import VerticalBarChart
from reportlab.graphics.shapes import Drawing, Rect, String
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
RES = os.path.join(ROOT, 'p2.bench', 'results')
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
# Ista kategorička paleta kao u prvom dijelu (provjerena validatorom: CVD ΔE 26,6; narandžasta
# ima kontrast 2,9:1 prema bijeloj, pa uz grafikon uvijek ide tabela s brojkama).
SERIES = [colors.HexColor(h) for h in ('#257de0', '#f47230')]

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


def table(rows, widths, header=True, right_from=None):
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
    canvas.drawString(18 * mm, A4[1] - 11 * mm, 'PRS P11 – Erozija terena · Drugi dio: GPU')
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


def fmt(x, d=2):
    return f'{float(x):.{d}f}'.replace('.', ',')


def sci(x):
    """1.23e-05 -> 1,2·10<super>-5</super> (za tekst)."""
    if float(x) == 0.0:
        return '0'
    m, e = f'{float(x):.1e}'.split('e')
    # <super>, ne Unicode eksponenti: Arial nema znak ⁻ (U+207B).
    return m.replace('.', ',') + f'·10<super>{int(e)}</super>'


# ── Podaci ───────────────────────────────────────────────────────────────────
with open(os.path.join(RES, 'gpu_intel_uhd.csv'), newline='', encoding='utf-8') as f:
    ROWS = list(csv.DictReader(f))
ROWS.sort(key=lambda r: int(r['size']))
SIZES = [int(r['size']) for r in ROWS]
BY = {int(r['size']): r for r in ROWS}

with open(os.path.join(RES, 'gpu_intel_uhd_log.txt'), encoding='utf-8') as f:
    LOG = f.read()
VALID = []  # (polje, p99.9, tol, max, tol, status)
for m in re.finditer(r'^  (\S.*?)\s{2,}([\d.e+-]+) \(([\d.e+-]+)\)\s+([\d.e+-]+) \(([\d.e+-]+)\)\s+(OK|GREŠKA)$',
                     LOG, re.M):
    VALID.append(m.groups())
MATERIAL = re.search(r'razlika ([\d.e+-]+) relativno', LOG).group(1)
GPU_NAME = re.search(r'^GPU:\s+(.*?) \(', LOG, re.M).group(1)
CPU_NAME = re.search(r'^CPU:\s+(.*?),', LOG, re.M).group(1)
CPU_THREADS = ROWS[0]['cpu_threads']

# Promet s memorijom kartice po ćeliji i koraku (gpu_bench, bytesPerCellStep).
BYTES_FLUX, BYTES_UPDATE, BYTES_THERMAL = 44, 56, 28
BYTES_STEP = BYTES_FLUX + BYTES_UPDATE + BYTES_THERMAL


def gbs(bytes_per_cell, size, ms):
    return bytes_per_cell * size * size / (float(ms) * 1e6)


# ── Grafikon ─────────────────────────────────────────────────────────────────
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


def throughput_chart():
    """Mćelija/s po veličini mreže: GPU i CPU (ista jedinica, jedna osa)."""
    W, H = PAGE_W, 62 * mm
    d = Drawing(W, H)
    bc = VerticalBarChart()
    bc.x, bc.y = 14 * mm, 9 * mm
    bc.width, bc.height = W - 20 * mm, H - 24 * mm
    gpu = [float(BY[s]['gpu_mcells_s']) for s in SIZES]
    cpu = [s * s / (float(BY[s]['cpu_ms_step']) * 1e3) for s in SIZES]
    bc.data = [gpu, cpu]
    bc.categoryAxis.categoryNames = [f'{s}²' for s in SIZES]
    top = max(gpu + cpu)
    step = 50 if top <= 400 else 100
    vmax = int((top // step + 1) * step)
    bc.valueAxis.valueMin, bc.valueAxis.valueMax = 0, vmax
    bc.valueAxis.valueSteps = list(range(0, vmax + 1, step))
    bc.valueAxis.labelTextFormat = lambda v: f'{v:.0f}'
    bc.valueAxis.visibleGrid = 1
    bc.valueAxis.gridStrokeColor = GRID
    bc.valueAxis.gridStrokeWidth = 0.4
    bc.groupSpacing = 12
    bc.barSpacing = 2
    for i in range(2):
        bc.bars[i].fillColor = SERIES[i]
        bc.bars[i].strokeColor = None
    axis_style(bc.categoryAxis, bc.valueAxis)
    bc.valueAxis.tickLeft = 0
    bc.categoryAxis.tickDown = 0
    d.add(bc)
    legend(d, bc.x, H - 8, [f'GPU ({GPU_NAME})', f'CPU (omp-pipe-avx2, {CPU_THREADS} niti)'])
    d.add(String(bc.x, H - 18, 'miliona ćelija u sekundi (više je bolje)', fontName='Arial', fontSize=7.5,
                 fillColor=MUTED))
    return d


# ── Sadržaj ──────────────────────────────────────────────────────────────────
story = []
story.append(P('GPU verzija simulacije erozije (OpenGL compute shaderi)', title))
story.append(P('PRS P11 · drugi dio, lab 6 · 18. 12. 2026 · razvoj na Intel UHD (i7-1355U), '
               'mjerenje na RTX 4070 (paket za kolegu)', subtitle))

big = max(SIZES)
small_sizes = [x for x in SIZES if float(BY[x]['gpu_mem_mb']) < 32]   # stanu u keš
large_sizes = [x for x in SIZES if x not in small_sizes]
sp_large = [float(BY[x]['speedup']) for x in large_sizes]
story.append(note(
    '<b>Ukratko.</b> Ista simulacija kao u prvom dijelu (virtual pipe, stijena, prigušenje talasa, '
    'ograničenje brzine, konzervativni transport, termalna erozija) radi na grafičkoj kartici: svaka '
    'ćelija je jedna nit OpenGL compute shadera, jedan korak su <b>2 prolaza</b> (+2 za termalnu eroziju). '
    f'Rezultat se s CPU verzijom slaže do zaokruživanja float-a (99,9 % ćelija bolje od {sci(max(float(v[1]) for v in VALID))} '
    f'relativno, ukupan materijal {sci(MATERIAL)}), a testovi padaju na namjerno ubačenim greškama. '
    f'Na kartici je <b>52 B po ćeliji</b>, pa 8192² (67 miliona ćelija) zauzima 3,3 GB, a 12288² 7,5 GB. '
    'Na laptopu (Intel UHD, dijeli RAM s procesorom) GPU je ' +
    ' i '.join(f'<b>{fmt(BY[x]["speedup"], 1)}×</b> brži na {x}²' for x in small_sizes) +
    f' (mreža stane u keš), a od {large_sizes[0]}² ga ograničava isti RAM kao i procesor '
    f'(~{fmt(float(BY[big]["gpu_gb_s_est"]), 0)} GB/s na {big}²), pa je {fmt(min(sp_large), 1)}–{fmt(max(sp_large), 1)}× '
    'od CPU-a. '
    'Za pravo mjerenje je napravljen paket koji kolega pokreće na RTX 4070 (vlastitih 504 GB/s).'))
story.append(Spacer(1, 6))

story.append(P('1. Zašto GPU i zašto OpenGL compute', h1))
story += bullets([
    '<b>Cilj drugog dijela:</b> mnogo veći tereni. CPU verzija je na 2048² ograničena propusnošću RAM-a '
    '(lab 4: ~28 float-ova po ćeliji, 27–29 ms po koraku), a grafička kartica ima 10–30× bržu memoriju '
    'i hiljade niti. Mei et al. (2007) su model i napisali za GPU: svaka ćelija čita samo svoje susjede.',
    '<b>OpenGL 4.3 compute shaderi, a ne CUDA:</b> rade na Intel UHD (laptop na kojem se razvija i testira '
    'ispravnost) i na NVIDIA/AMD karticama; grade se postojećim alatima (MSYS2 GCC), a za CUDA bi trebali '
    'CUDA Toolkit i MSVC i NVIDIA kartica za svaki test.',
    '<b>Renderer već koristi OpenGL.</b> Simulacija radi u <i>trenutnom</i> kontekstu, pa u rendereru '
    'može dijeliti bafere s crtanjem: teren se crta direktno iz memorije kartice, bez kopiranja preko '
    'procesora (sljedeći korak).',
    f'<b>Bez vanjskih biblioteka:</b> skriveni kontekst preko WGL-a i vlastiti učitavač funkcija '
    f'({C("p2.src/GlContext.cpp")}, {C("GlFunctions.h")}, zaglavlja {C("GL/glcorearb.h")} iz MSYS2). '
    f'{C("gpu_bench.exe")} zavisi samo od sistemskih DLL-ova (opengl32, gdi32, user32), pa radi na svakom '
    'Windows računaru s drajverom.',
])

story.append(P('2. Kako je korak preslikan na grafičku', h1))
story.append(P(
    f'Svaka nit računa jednu ćeliju (x, y); grupa je 32 × 8 niti, pa 32 susjedne niti (jedan NVIDIA warp) '
    f'čitaju 128 uzastopnih bajtova reda. Polja su u istom rasporedu kao na CPU (red po red, SoA), svako u '
    f'svom baferu ({C("std430")} SSBO). Formule su iste kao u {C("p1.src/KernelsSeq.cpp")}, istim redoslijedom '
    'operacija. Između prolaza je <b>glMemoryBarrier</b>: sve niti završe prolaz prije nego što ijedna počne '
    'sljedeći, isto kao barijera između prolaza u OpenMP verziji. Unutar prolaza nema sinhronizacije, atomika '
    'ni redukcija: svaka nit piše samo svoju ćeliju.'))
story.append(table([
    ['Prolaz', 'Računa', 'Čita od susjeda', 'Piše'],
    ['1', 'kiša i izvori, fluks kroz 4 cijevi, udio sedimenta po jedinici fluksa', 'b, d (4 susjeda)',
     'fL, fR, fT, fB, udio'],
    ['2', 'transport sedimenta, voda, brzina, erozija/depozicija, isparavanje', 'fluks, udio, s, b (4 susjeda)',
     "b', s', d, u, v, r"],
    ['3', 'termalna erozija: koliko svaka ćelija šalje', 'b (8 susjeda)', 'faktor'],
    ['4', 'termalna erozija: nova visina', 'b, faktor (8 susjeda)', "b'"],
], [14 * mm, 78 * mm, 42 * mm, PAGE_W - 134 * mm]))
story.append(P('Prolazi 3 i 4 se pokreću samo uz termalnu eroziju.', caption))
story += bullets([
    '<b>Kiša u letu.</b> Na CPU je dodavanje kiše i izvora poseban prolaz preko cijele mreže. Na GPU ga '
    'prolaz 1 računa u letu, i za sebe i za 4 susjeda (d + dt·kiša + izvori koji pokrivaju ćeliju), a '
    'prolaz 2 ponovi isto za svoju ćeliju. Tako nema ni prolaza ni bafera za vodu poslije kiše: jedan '
    'prolaz manje nego u spojenom OpenMP koraku (tamo A, B, C).',
    '<b>Ping-pong samo gdje treba.</b> Teren i sediment imaju po dva bafera: prolaz 2 čita susjede iz '
    'jednog, a piše u drugi. Voda se piše na mjestu, jer prolaz 2 čita samo vodu svoje ćelije (susjedi su '
    'potrebni samo u prolazu 1). Fluks se piše na mjestu u prolazu 1 iz istog razloga.',
    f'<b>Memorija:</b> 13 float polja (b ×2, d, s ×2, 4 fluksa, u, v, stijena, udio) = <b>52 B po ćeliji</b>. '
    'Intel UHD dozvoljava 16 bafera po shaderu i najviše 1 GB po baferu, pa je najveća mreža 16384²; '
    'na RTX 4070 (12 GB) je granica memorija kartice: 12288² zauzima 7,5 GB.',
    f'<b>Promet s memorijom</b> (svako polje pročitano/upisano jednom, susjedi iz keša): prolaz 1 '
    f'{BYTES_FLUX} B, prolaz 2 {BYTES_UPDATE} B, termalna {BYTES_THERMAL} B, ukupno <b>~{BYTES_STEP} B po ćeliji i '
    'koraku</b>. Računa je malo (nekoliko desetina operacija po ćeliji), pa je i na GPU-u usko grlo memorija.',
])

story.append(P('3. Ispravnost', h1))
story.append(P(
    'Za razliku od OpenMP i SIMD verzija, GPU rezultat <b>nije bit-identičan</b>: shader kompajler smije '
    'spojiti a·b + c u jednu FMA instrukciju, a sqrt i dijeljenje mogu biti drugačije zaokruženi. Zato se '
    'polja porede s tolerancijom, relativno prema najvećoj vrijednosti polja. Provjera iz '
    f'{C("gpu_bench --validate")}: 512², 300 koraka, sve uključeno (kiša, izvor, četkica, stijena s '
    'erodibilnošću 0,05, prigušenje, ograničenje brzine, termalna erozija), CPU je referentna verzija:'))
story.append(table(
    [['Polje', '99,9 % ćelija', 'tolerancija', 'najveća razlika', 'tolerancija', '']] +
    [[v[0], sci(v[1]), sci(v[2]), sci(v[3]), sci(v[4]), v[5]] for v in VALID],
    [48 * mm, 27 * mm, 22 * mm, 27 * mm, 22 * mm, PAGE_W - 146 * mm]))
story.append(P(
    f'Ukupan materijal (teren + sediment) se razlikuje relativno {sci(MATERIAL)}. Ocjenjuje se i 99,9. '
    'percentil i najveća razlika: najveća sama nije dobra mjera, jer u par ćelija mali pomak zaokruživanja '
    'prebaci prag (npr. ograničenje brzine) i razlika tamo naraste. Prava greška u kodu pomjeri cijelo polje.',
    caption))
story.append(P(
    f'<b>Testovi</b> ({C("p2.tests/test_gpu.cpp")}, 7, bez GPU-a se preskaču): prenos stanja na karticu i '
    'nazad je tačan bit po bit; postavljanje stijene je tačno kao na CPU; samo voda (rušenje brane, 400 '
    'koraka) prema CPU i očuvanje zapremine; puni korak prema CPU na neparnoj mreži 97 × 131 (nije '
    'višekratnik grupe 32 × 8); očuvanje vode i materijala kroz 500 koraka; mreže 1 × 1, 1 × 40, 53 × 1, '
    '2 × 2; izvori i četkica dodaju tačno očekivanu vodu. Da testovi stvarno hvataju greške, u shader su '
    'namjerno ubačene 4 greške:'))
story.append(table([
    ['Ubačena greška', 'Šta test pokaže'],
    ['dolazni fluks od pogrešnog susjeda (fT umjesto fB)', 'voda relativno 158 (tolerancija 10<super>-4</super>), zapremina +1137 %'],
    ['transport koristi udio svoje umjesto susjedne ćelije', 'sediment 10<super>36</super>, materijal NaN'],
    ['pogrešan znak u brzini (u)', 'brzina relativno 2,7 (tolerancija 10<super>-3</super>)'],
    ['ugao talusa 1 % drugačiji, samo u prolazu 3', 'teren 4,4·10<super>-4</super> (tolerancija 10<super>-4</super>); --validate: 1,5·10<super>-4</super> '
     'na 99,9 % ćelija (tolerancija 10<super>-5</super>)'],
], [72 * mm, PAGE_W - 72 * mm]))
story.append(P('Sve 4 greške padaju i u testovima i u --validate. Najmanja (1 % u jednom prolazu) je i '
               'dalje 4–15× iznad tolerancije.', caption))

story.append(P('4. Mjerenja na laptopu (Intel UHD)', h1))
steps = ROWS[0]['steps']
story.append(P(
    f'{GPU_NAME}, {CPU_NAME} ({CPU_THREADS} niti), Windows režim Balanced, punjač priključen. Teren iz '
    f'generatora (prvi dio), stijena 1 ispod površine, kiša 0,01, termalna erozija, parametri kao u '
    f'rendereru. GPU: {steps} koraka poslije zagrijavanja, vrijeme do glFinish; faze posebno GPU tajmerima. '
    'CPU: najbrža verzija iz prvog dijela (omp-pipe-avx2, sve niti), 10 koraka (zato su vremena CPU-a na '
    'malim mrežama manje precizna).'))
rows = [['Mreža', 'GPU ms/korak', 'Mćelija/s', '~GB/s', 'prolaz 1 / 2 / termal [ms]', 'GPU memorija',
         'CPU ms/korak', 'Ubrzanje']]
for s in SIZES:
    r = BY[s]
    mem = float(r['gpu_mem_mb'])
    rows.append([f'{s}²', fmt(r['gpu_ms_step'], 3 if float(r['gpu_ms_step']) < 10 else 1),
                 fmt(r['gpu_mcells_s'], 0), fmt(r['gpu_gb_s_est'], 0),
                 f'{fmt(r["flux_ms"], 2)} / {fmt(r["update_ms"], 2)} / {fmt(r["thermal_ms"], 2)}',
                 f'{fmt(mem / 1024, 1)} GB' if mem >= 1024 else f'{mem:.0f} MB',
                 fmt(r['cpu_ms_step'], 2 if float(r['cpu_ms_step']) < 100 else 0), f'{fmt(r["speedup"], 1)}×'])
story.append(table(rows, [16 * mm, 21 * mm, 18 * mm, 14 * mm, 40 * mm, 21 * mm, 21 * mm, PAGE_W - 151 * mm]))
story.append(P('~GB/s je procjena iz modela prometa (128 B po ćeliji i koraku), ne mjerenje brojača.', caption))
story.append(KeepTogether([throughput_chart(),
                           P('Slika 1. Propusnost GPU i CPU verzije na laptopu (brojke u tabeli iznad).',
                             caption)]))

r4 = BY[4096] if 4096 in BY else BY[big]
s4 = 4096 if 4096 in BY else big
growth = [float(BY[b]['gpu_ms_step']) / float(BY[a]['gpu_ms_step'])
          for a, b in zip(large_sizes, large_sizes[1:])]
story += bullets([
    '<b>Male mreže stanu u keš.</b> ' + ' i '.join(f'{x}² ({float(BY[x]["gpu_mem_mb"]):.0f} MB)' for x in small_sizes) +
    ' su u kešu procesora i grafičke, pa GPU tu radi ' +
    ' i '.join(f'{fmt(BY[x]["speedup"], 1)}×' for x in small_sizes) + ' brže od svih 12 niti procesora.',
    f'<b>Od {large_sizes[0]}² isti zid kao na CPU.</b> Intel UHD nema vlastitu memoriju nego dijeli RAM s '
    f'procesorom. Na {s4}² prolazi postižu ~{fmt(gbs(BYTES_FLUX, s4, r4["flux_ms"]), 0)}, '
    f'~{fmt(gbs(BYTES_UPDATE, s4, r4["update_ms"]), 0)} i ~{fmt(gbs(BYTES_THERMAL, s4, r4["thermal_ms"]), 0)} GB/s, '
    'što je propusnost RAM-a izmjerena u labu 4 (15–17 GB/s). Obje verzije čekaju istu memoriju, pa je '
    f'GPU {fmt(min(sp_large), 1)}–{fmt(max(sp_large), 1)}× od CPU-a; na {big}² je čak malo sporiji '
    f'({fmt(BY[big]["speedup"], 2)}×), jer CPU verzija (protočna obrada) iz RAM-a čita manje.',
    f'<b>Vrijeme raste skoro linearno s brojem ćelija:</b> {fmt(min(growth), 1)}–{fmt(max(growth), 1)}× po '
    'udvostručenju stranice (4× više ćelija); malo više od 4× jer propusnost polako pada '
    f'({fmt(BY[large_sizes[0]]["gpu_gb_s_est"], 0)} → {fmt(BY[big]["gpu_gb_s_est"], 0)} GB/s). '
    f'{big}² radi i na laptopu ({fmt(float(BY[big]["gpu_mem_mb"]) / 1024, 1)} GB dijeljene memorije).',
    '<b>Raspodjela po prolazima prati promet:</b> prolaz 2 (56 B) traje najduže, prolaz 1 (44 B) manje, '
    'termalna (28 B) najkraće. To potvrđuje da je ograničenje memorija, a ne računanje.',
    '<b>Zaključak za laptop:</b> integrisana grafička pokazuje da je GPU verzija ispravna i da radi na '
    'ogromnim mrežama, ali ubrzanje na velikim mrežama može dati samo kartica s vlastitom, bržom memorijom.',
])

story.append(P('5. Test na RTX 4070 (paket za kolegu)', h1))
story.append(P(
    f'{C("p2.bench/napravi_paket.ps1")} gradi Release verziju, pokrene GPU testove i pravi '
    f'{C("p2.bench/dist/PRS_GPU_test.zip")} (~0,5 MB: {C("gpu_bench.exe")}, {C("pokreni.bat")}, '
    f'{C("pokreni.ps1")}, {C("UPUTSTVO.txt")}). Kolega ga raspakuje i dvoklikne {C("pokreni.bat")}; ništa se '
    'ne instalira. Skripta za 5–10 minuta uradi 4 koraka i sve spakuje u '
    f'{C("rezultati_&lt;računar&gt;_&lt;datum&gt;.zip")} za slanje nazad:'))
story.append(table([
    ['Korak', 'Šta', 'Izlaz'],
    ['1. Provjera', 'GPU prema CPU, 512², 300 koraka (isto kao poglavlje 3)', 'OK / GREŠKA po polju'],
    ['2. Mjerenje', '1024², 2048², 4096², 8192², 12288² na GPU; CPU do 8192²', 'mjerenja.csv, ubrzanje'],
    ['3. Opterećenje', '8192², 2 minute bez prekida; ms/korak svakih 10 s', 'da li kartica usporava kad se zagrije'],
    ['4. Erozija', '8192², 5000 koraka (100 s simuliranog vremena)', 'teren_8192.bmp, erozija_8192.bmp'],
], [26 * mm, 92 * mm, PAGE_W - 118 * mm]))
story.append(P(
    f'Uz to: {C("log.txt")} (sav ispis), {C("sistem.txt")} (procesor, RAM, grafička, drajver, režim '
    f'napajanja) i {C("nvidia_smi.csv")} (temperatura, takt, potrošnja i memorija kartice svake 2 s dok test '
    'traje). Prije slanja kolegi, paket je na laptopu raspakovan u prazan folder i pokrenut u brzom načinu '
    f'({C("pokreni.ps1 -Quick")}, male mreže): svi koraci i zip rade.', caption))
low = BYTES_STEP * 8192 * 8192 / 504e6
story.append(P(
    f'<b>Šta očekujemo.</b> Na 8192² korak prenosi ~{fmt(BYTES_STEP * 8192 * 8192 / 1e9, 1)} GB. Uz 504 GB/s '
    f'je donja granica <b>{fmt(low, 0)} ms</b> po koraku; uz realnih 70–85 % propusnosti to je '
    f'<b>{fmt(low / 0.85, 0)}–{fmt(low / 0.70, 0)} ms</b> (oko {1000 / (low / 0.70):.0f}–{1000 / (low / 0.85):.0f} '
    f'koraka u sekundi), {float(BY[8192]["gpu_ms_step"]) / (low / 0.70):.0f}–'
    f'{float(BY[8192]["gpu_ms_step"]) / (low / 0.85):.0f}× brže nego na laptopu. Ovo je procjena iz modela prometa; prave brojke stižu iz paketa i biće dodane ovdje.'))

story.append(P('6. Erodiran teren', h1))
story.append(P(
    f'{C("gpu_bench --erode N --erode-size S --images DIR")} pokrene N koraka na mreži S × S i upiše dvije '
    'BMP slike (smanjene na najviše 2048 × 2048): reljef sa sjenčenjem, bojom po visini i vodom, i mapu '
    'promjene terena. Ispod: 2048², 4000 koraka (80 s simuliranog vremena), na laptopu.'))
iw = (PAGE_W - 6 * mm) / 2
pair = Table([[img('gpu_teren_2048.jpg', iw), img('gpu_erozija_2048.jpg', iw)]],
             colWidths=[iw + 3 * mm, iw + 3 * mm])
pair.setStyle(TableStyle([('LEFTPADDING', (0, 0), (-1, -1), 0), ('RIGHTPADDING', (0, 0), (-1, -1), 0)]))
story.append(pair)
story.append(P('Slika 2. Lijevo: teren poslije erozije (voda plavo). Desno: promjena terena, crveno je '
               'odneseno (padine, korita), plavo nataloženo (dna dolina i jezera), sivo bez promjene.',
               caption))

story.append(P('7. Ograničenja i sljedeći koraci', h1))
story += bullets([
    '<b>Nije bit-identično s CPU-om</b> (poglavlje 3); za poređenje se koriste tolerancije.',
    '<b>Samo konzervativni transport</b> sedimenta (zadani). Semi-Lagrangian (Mei) nije prenesen: gubi masu '
    'i ne koristi se nigdje.',
    '<b>Najviše 31 izvor</b> vode + četkica (niz uniform varijabli); renderer koristi 1–2.',
    '<b>Samo Windows</b> (kontekst preko WGL-a). Sama simulacija ne zavisi od WGL-a; na Linuxu bi trebao '
    'samo drugi način pravljenja konteksta.',
    '<b>Sljedeće:</b> rezultati s RTX 4070; GPU simulacija u rendereru (ogroman teren crtan direktno iz '
    'bafera simulacije); optimizacije prema mjerenjima na RTX 4070 (npr. manje bajta po ćeliji, '
    'spajanje termalne erozije s prolazom 2 gdje je moguće).',
])

story.append(P('8. Pokretanje', h1))
story.append(Preformatted(
    'cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release   # -DPRS_BUILD_GPU=OFF bez GPU dijela\n'
    'cmake --build build\n'
    'build\\erosion_gpu_tests.exe\n'
    'build\\gpu_bench.exe --validate --no-bench\n'
    'build\\gpu_bench.exe --sizes 1024,2048,4096,8192 --cpu --csv rezultati.csv\n'
    'build\\gpu_bench.exe --no-bench --erode 4000 --erode-size 2048 --images slike\n'
    'powershell -ExecutionPolicy Bypass -File p2.bench\\napravi_paket.ps1', code))

doc = SimpleDocTemplate(OUT, pagesize=A4, leftMargin=18 * mm, rightMargin=18 * mm,
                        topMargin=18 * mm, bottomMargin=16 * mm,
                        title='GPU verzija simulacije erozije – PRS P11', author='PRS P11 tim')
doc.build(story, onFirstPage=on_page, onLaterPages=on_page)
print('upisano:', OUT)
