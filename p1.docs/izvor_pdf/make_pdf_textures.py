"""PDF o 4K foto teksturama terena u Erosion sceni renderera: odakle su, kako ih simulacija
raspoređuje, pakovanje i kompresija, paralelno učitavanje (mjerenje po broju niti), izgled i cijena.

Pokretanje: python p1.docs/izvor_pdf/make_pdf_textures.py p1.docs/lab5_generator_terena/PRS_teksture_4K.pdf

Brojke učitavanja se čitaju iz p1.bench/results/texture_load.csv (kopija
opengl-forward-renderer/tools/erosion_textures/results/load_bench.csv; ne upisuju se ručno).
Slike: tex_<sloj>.jpg (isječci albedo tekstura), tex_*_procedural/textured.jpg (renderer).
Isti stil i paleta kao make_pdf_landform.py.
"""
import csv
import os
import statistics
import sys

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
    canvas.drawString(18 * mm, A4[1] - 11 * mm, 'PRS P11 – Erozija terena · 4K teksture terena')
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


# ── Podaci: medijan 5 krugova po (veličina, niti) ────────────────────────────
with open(os.path.join(RES, 'texture_load.csv'), encoding='ascii') as f:
    RAW = list(csv.DictReader(f))
SIZES = sorted({int(r['size']) for r in RAW}, reverse=True)
THREADS = sorted({int(r['threads']) for r in RAW})


def med(size, threads, key):
    return statistics.median(float(r[key]) for r in RAW
                             if int(r['size']) == size and int(r['threads']) == threads)


def spread(size, threads):
    v = [float(r['wall_ms']) for r in RAW if int(r['size']) == size and int(r['threads']) == threads]
    return 100.0 * (max(v) - min(v)) / statistics.median(v)


def speedup(size, threads):
    return med(size, 1, 'wall_ms') / med(size, threads, 'wall_ms')


def best_threads(size):
    return max(THREADS, key=lambda n: speedup(size, n))


ROUNDS = len({r['repeat'] for r in RAW})


# ── Grafikon ─────────────────────────────────────────────────────────────────
def axis_style(*axes):
    for ax in axes:
        ax.labels.fontName = 'Arial'
        ax.labels.fontSize = 7.8
        ax.labels.fillColor = MUTED
        ax.strokeColor = RULE


def threads_chart():
    W, H = PAGE_W, 62 * mm
    data = [[(n, speedup(s, n)) for n in THREADS] for s in SIZES]
    top = max(4, int(max(v for line in data for _, v in line)) + 1)
    d = Drawing(W, H)
    lp = LinePlot()
    lp.x, lp.y = 14 * mm, 9 * mm
    lp.width, lp.height = W - 34 * mm, H - 15 * mm
    lp.data = data
    for i, _ in enumerate(SIZES):
        lp.lines[i].strokeColor = SERIES[i]
        lp.lines[i].strokeWidth = 1.6
        lp.lines[i].symbol = makeMarker(['FilledCircle', 'FilledSquare', 'FilledDiamond'][i])
        lp.lines[i].symbol.fillColor = SERIES[i]
        lp.lines[i].symbol.strokeColor = colors.white
        lp.lines[i].symbol.strokeWidth = 0.6
        lp.lines[i].symbol.size = 5
    lp.xValueAxis.valueMin, lp.xValueAxis.valueMax = 1, THREADS[-1]
    lp.xValueAxis.valueSteps = THREADS
    lp.yValueAxis.valueMin, lp.yValueAxis.valueMax = 0, top
    lp.yValueAxis.valueSteps = list(range(0, top + 1))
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
    d.add(String(lp.x, H - 4, 'ubrzanje učitavanja (CPU dio): T(1 nit) / T(N niti)',
                 fontName='Arial', fontSize=7.5, fillColor=MUTED))
    d.add(String(lp.x + lp.width / 2, 1, 'broj niti', fontName='Arial', fontSize=7.5,
                 fillColor=MUTED, textAnchor='middle'))
    return d


# ── Sadržaj ──────────────────────────────────────────────────────────────────
story = []
story.append(P('4K teksture terena u Erosion sceni', title))
story.append(P('PRS P11 · Shallow-water + erozija terena · 8. 12. 2026 · i7-1355U (2 P + 8 E jezgara), '
               'Intel UHD Graphics, GCC 16.2', subtitle))

S4 = 4096
t1, bt = med(S4, 1, 'wall_ms'), best_threads(S4)
story.append(note(
    '<b>Ukratko.</b> Asistent je tražio ljepši izgled terena („4K teksture“). Teren u sceni renderera sada '
    'koristi <b>šest foto-skeniranih tekstura u 4K</b> (trava, zemlja, stijena, pijesak, snijeg, šljunak; '
    'CC0, Poly Haven). Gdje se koja vidi i dalje određuje <b>simulacija</b>: erodirano tlo je zemlja, nanos '
    'pijesak, tanko tlo iznad stijene šljunak, gola stijena i litice stijena. Teksture se pri pokretanju '
    'dekodiraju i kompresuju <b>paralelno</b>: 4K set na 1 niti '
    f'{fmt(t1 / 1000, 1)} s, na {bt} niti {fmt(med(S4, bt, "wall_ms") / 1000, 2)} s '
    f'(<b>{fmt(speedup(S4, bt))}×</b>), a na GPU zauzima 320 MB umjesto ~1 GB. Engine nije mijenjan: sve je u '
    'sceni, shaderu i novim fajlovima.'))
story.append(Spacer(1, 6))

story.append(P('1. Šta je urađeno', h1))
story += bullets([
    f'<b>Teksture</b> ({C("assets/textures/erosion/")}, ~120 MB): 6 slojeva × 3 JPEG-a u 4096², '
    f'spakovani iz originalnih Poly Haven mapa (~220 MB) alatom {C("tools/erosion_textures/pack_textures.cpp")}; '
    f'preuzimanje izvora: {C("download_sources.ps1")}.',
    f'<b>Učitavanje</b> ({C("test-app/src/ErosionTextureData.cpp")}): dekodiranje, mipmape i blok-kompresija '
    f'(BC1/BC5) na više niti; {C("ErosionTextures.cpp")}: tri niza tekstura (texture array) na GPU, '
    'anizotropno filtriranje 16×.',
    f'<b>Shader</b> ({C("assets/shaders/erosion_terrain.frag")}): novi put s teksturama; stari proceduralni '
    'ostaje za poređenje i kao rezerva ako teksture nedostaju.',
    '<b>UI</b>, sekcija <i>Ground textures</i>: uključi/isključi, rezolucija 4K/2K/1K, veličina ponavljanja, '
    'koliko se boja uklapa u paletu, jačina normal mape, miješanje po visini; prikaz memorije i vremena učitavanja.',
    f'<b>Mjerenje</b> učitavanja po broju niti: {C("tools/erosion_textures/load_bench.cpp")} '
    f'(rezultati {C("p1.bench/results/texture_load.csv")}).',
])

story.append(P('2. Teksture', h1))
layers = [('grass', 'Trava', 'rocky_terrain_02', 'Amal Kumar', '90 m, iz zraka', 40),
          ('dirt', 'Zemlja', 'brown_mud_dry', 'Rob Tuytel', '1,3 m', 7),
          ('rock', 'Stijena', 'rock_wall_02', 'Rob Tuytel', '2 m', 6),
          ('sand', 'Pijesak', 'coast_sand_01', 'Rob Tuytel', '15 m, iz zraka', 20),
          ('snow', 'Snijeg', 'snow_02', 'Rob Tuytel', '2 m', 10),
          ('gravel', 'Šljunak', 'river_small_rocks', 'Rob Tuytel, Rico Cilliers', '2,9 m', 6)]
cw = PAGE_W / 6
thumbs = Table([[img(f'tex_{k}.jpg', cw - 4) for k, *_ in layers],
                [P(f'<b>{n}</b>', small) for _, n, *_ in layers]], colWidths=[cw] * 6)
thumbs.setStyle(TableStyle([('ALIGN', (0, 0), (-1, -1), 'CENTER'), ('LEFTPADDING', (0, 0), (-1, -1), 2),
                            ('RIGHTPADDING', (0, 0), (-1, -1), 2), ('TOPPADDING', (0, 0), (-1, -1), 1),
                            ('BOTTOMPADDING', (0, 0), (-1, -1), 1)]))
story.append(KeepTogether([thumbs, P('Slika 1. Isječci albedo tekstura (četvrtina širine, prije prebojavanja u '
                                     'paletu).', caption)]))
story.append(table([['Sloj', 'Poly Haven', 'Autor', 'Snimljena površina', 'Ponavljanje u sceni']] +
                   [[n, C(a), au, sz, f'{t} jedinica'] for _, n, a, au, sz, t in layers],
                   [20 * mm, 36 * mm, 44 * mm, 34 * mm, PAGE_W - 134 * mm]))
story.append(P('Sve su CC0 (slobodne za svaku upotrebu, bez obaveze navođenja; navedeno ipak, i u '
               f'{C("assets/textures/erosion/README.md")}). Teren je 512 jedinica širok.', caption))

story.append(P('3. Kako simulacija bira teksturu', h1))
story.append(P('Pravila su ista kao u dosadašnjoj proceduralnoj paleti; svaki piksel dobije težine šest slojeva '
               'iz stanja simulacije (po vrhu mreže: promjena visine od početka, debljina tla iznad stijene, '
               'mokrina, maska gole stijene) i iz nagiba i visine:'))
story.append(table([
    ['Gdje', 'Sloj', 'Dodatno'],
    ['netaknuto tlo', 'trava', 'suša (visoko, strmo) mijenja boju u žućkastu'],
    ['umjerene strmine', 'zemlja', ''],
    ['visoko i ravno', 'snijeg', ''],
    ['visina smanjena erozijom', 'zemlja', 'crvenkasta boja podtla, brazde niz padinu'],
    ['visina povećana taloženjem', 'pijesak', 'tanki nanos sivi mulj, debeli pijesak'],
    ['tanko tlo iznad stijene', 'šljunak', ''],
    ['gola stijena, litice', 'stijena', 'triplanarno (vidi ispod)'],
    ['pod vodom ili nedavno', '(svi)', 'tamnije i sjajnije; suši se ~8 s'],
], [50 * mm, 22 * mm, PAGE_W - 72 * mm]))
story += bullets([
    '<b>Boja iz palete, detalj iz fotografije.</b> Prosječna boja svakog skena (iz mipmape 1×1) se pomjeri na '
    'boju koju traži paleta (bujna ili suha trava, tlo ili podtlo, mulj ili pijesak); svjetlina skena množi tu '
    'boju, a njegova odstupanja u boji (narandžasto kamenje u travi) se dodaju. Bez toga je trava bila '
    'prežuta, a obično množenje po kanalima je kamenje u travi bojilo u ružičasto. Za stijenu je cilj '
    'proceduralna stijena (blokovi, slojevi, tragovi kiše), pa sken dodaje samo zrnatost.',
    '<b>Miješanje po visini.</b> Na granici dva sloja pobjeđuju viši tekseli svakog (pijesak se slegne '
    'između kamenja, trava preraste zemlju iz busena), umjesto prelijevanja.',
    '<b>Bez vidljivog ponavljanja.</b> Niskofrekventni šum bira jedan od 8 nasumičnih pomaka teksture po '
    'području i miješa susjedne (I. Quilez, <i>texture repetition</i>); van prelaza se čita samo jedna kopija.',
    '<b>Stijena triplanarno</b>: projekcija s tri ose (odozgo bi se na liticama razvukla), čitaju se samo '
    'projekcije koje se vide (obično 2); normale prema B. Golus, <i>Normal mapping for a triplanar shader</i>.',
    '<b>Hrapavost</b> iz skena se koristi samo u gornjem dijelu (0,72–1): mape su za krupne planove, a mokra '
    'zemlja (0,5) je izdaleka imala odsjaj neba.',
])

story.append(P('4. Pakovanje i memorija', h1))
story.append(table([
    ['Fajl po sloju', 'Sadržaj', 'Na GPU'],
    [C('&lt;sloj&gt;_albedo.jpg'), 'boja (sRGB), okluzija skena upola utisnuta', 'BC1 sRGB, 4 bita/teksel'],
    [C('&lt;sloj&gt;_normal.jpg'), 'R, G = normala x, y; B = visina (razvučena na pun opseg)', 'BC5: normala x, y, 8 bita/teksel'],
    [C('&lt;sloj&gt;_rough.jpg'), 'hrapavost', 'BC5 zajedno s visinom, 8 bita/teksel'],
], [36 * mm, 76 * mm, PAGE_W - 112 * mm]))
story.append(P('z normale se računa u shaderu, pa normala i visina dijele fajl; on je JPEG kvaliteta 95, gdje '
               f'{C("stb_image_write")} ne poduzorkuje boju (4:4:4), pa se kanali ne miješaju.', caption))
story.append(table([
    ['Rezolucija', 'Kompresovano (BC1 + BC5 + BC5)', 'Nekompresovano (RGBA8 + RG8 + RG8)'],
    ['4K (4096²)', '<b>320 MB</b> (izmjereno)', '1024 MB'],
    ['2K (2048²)', '80 MB', '256 MB'],
    ['1K (1024²)', '20 MB', '64 MB'],
], [30 * mm, 66 * mm, PAGE_W - 96 * mm]))
story.append(P('6 slojeva s punim lancem mipmapa (+1/3). 2K i 1K su izračunati iz 4K (četvrtina, šesnaestina). '
               'Integrisana grafika dijeli RAM s procesorom, pa je kompresija ovdje važna i za brzinu čitanja.',
               caption))

story.append(P('5. Paralelno učitavanje', h1))
story.append(P('Pri pokretanju scene se 18 JPEG-ova dekodira, prepakuje, napravi se lanac mipmapa i svaki nivo '
               'se blok-kompresuje (stb_dxt). Posao je podijeljen na 12 nezavisnih poslova (po sloju: boja, '
               'te normala + visina/hrapavost); niti ih uzimaju iz zajedničkog brojača '
               f'({C("std::atomic<int>")}), pa brža P-jezgra uzmu više poslova. Na GPU se šalje tek na kraju, '
               'iz glavne niti (OpenGL kontekst je samo njen).'))
story.append(Preformatted(
    'std::atomic<int> next{0};                         // ErosionTextureData.cpp\n'
    'auto worker = [&] {\n'
    '    for (int job; (job = next.fetch_add(1)) < 12;) {\n'
    '        int layer = job / 2;\n'
    '        if (job % 2 == 0) albedo[layer] = BuildChain(Decode(layer + "_albedo.jpg"), BC1);\n'
    '        else { normal[layer] = ...BC5; material[layer] = ...BC5; }  // 2 JPEG-a, 2 lanca\n'
    '    }\n'
    '};\n'
    'for (int t = 0; t < threads; ++t) pool.emplace_back(worker);  // zadano min(hw, 12) niti', code))

rows = [['Veličina'] + [f'{n} {"nit" if n == 1 else "niti"}' for n in THREADS]]
for s in SIZES:
    b = best_threads(s)
    rows.append([f'{s}²'] + [
        (f'<b>{fmt(med(s, n, "wall_ms") / 1000, 2)} s</b>' if n == b else f'{fmt(med(s, n, "wall_ms") / 1000, 2)} s')
        + f'<br/><font size="7.4" color="#5f6b76">{fmt(speedup(s, n))}×</font>'
        for n in THREADS])
story.append(P(f'CPU dio učitavanja (bez slanja na GPU), medijan {ROUNDS} krugova; konfiguracije naizmjenično, '
               '1 nit vezana za P-jezgro (CPU 0), punjač, „Best performance“. Ispod vremena ubrzanje prema 1 niti '
               'iste veličine; najbrže podebljano.'))
story.append(table(rows, [18 * mm] + [(PAGE_W - 18 * mm) / len(THREADS)] * len(THREADS)))
story.append(Spacer(1, 4))
story.append(KeepTogether([threads_chart(),
                           P('Slika 2. Ubrzanje CPU dijela učitavanja po broju niti, za tri rezolucije.', caption)]))

d1, e1 = med(S4, 1, 'decode_ms'), med(S4, 1, 'encode_ms')
story.append(P(f'<b>Od čega se sastoji</b> (4K, 1 nit): dekodiranje JPEG-a {fmt(d1 / 1000, 2)} s '
               f'({fmt(100 * d1 / (d1 + e1), 0)} %), prepakivanje + mipmape + kompresija {fmt(e1 / 1000, 2)} s '
               f'({fmt(100 * e1 / (d1 + e1), 0)} %).'))
d12, e12 = med(S4, 12, 'decode_ms'), med(S4, 12, 'encode_ms')
story += bullets([
    '<b>Gornja granica je 12 poslova</b> nejednake veličine: posao „normala + visina/hrapavost“ dekodira 2 '
    'JPEG-a i pravi 2 lanca, oko 2× više od posla „boja“. Sa 12 niti najduži posao određuje kraj, pa '
    'idealno ubrzanje nije 12.',
    '<b>Hibridni procesor i dijeljena memorija</b>: zbir vremena svih niti raste s brojem niti (4K: '
    f'{fmt((d1 + e1) / 1000, 1)} s na 1 niti, {fmt((d12 + e12) / 1000, 1)} s na 12), jer su 8 E-jezgara '
    '~2× sporija od 2 P-jezgra (kao u ranijim labovima), a niti dijele L3 i propusnost RAM-a '
    '(slike od 64 MB po teksturi ne stanu u cache).',
    f'<b>2K i 1K nisu mnogo brži</b> ({fmt(med(2048, 12, "wall_ms") / 1000, 2)} s i '
    f'{fmt(med(1024, 12, "wall_ms") / 1000, 2)} s na 12 niti): JPEG-ovi su 4K i uvijek se dekodiraju cijeli '
    f'(~{fmt(med(1024, 1, "decode_ms") / 1000, 1)} s na 1 niti, isto za sve veličine), a manja rezolucija '
    'štedi samo kompresiju i video memoriju.',
    '<b>Posljedica za scenu</b>: zadano je bilo min(broj hardverskih niti, 8); prema ovom mjerenju je '
    f'promijenjeno na min(…, 12) (4K: {fmt(med(S4, 8, "wall_ms") / 1000, 2)} → '
    f'{fmt(med(S4, 12, "wall_ms") / 1000, 2)} s). Svaka nit drži do ~130 MB međurezultata na 4K. Cijelo '
    'učitavanje u sceni, sa slanjem na GPU (~0,2–0,3 s): 1,7–2,2 s.',
])

pairs = [('tex_close_procedural.jpg', 'tex_close_textured.jpg'),
         ('tex_eroded_procedural.jpg', 'tex_eroded_textured.jpg')]
half = PAGE_W / 2
grid = Table([[img(a, half - 4), img(b, half - 4)] for a, b in pairs] +
             [[P('<b>Proceduralna paleta</b> (prije)', small), P('<b>Foto teksture</b> (sada)', small)]],
             colWidths=[half] * 2)
grid.setStyle(TableStyle([('ALIGN', (0, 0), (-1, -1), 'CENTER'), ('LEFTPADDING', (0, 0), (-1, -1), 2),
                          ('RIGHTPADDING', (0, 0), (-1, -1), 2), ('TOPPADDING', (0, 0), (-1, -1), 2),
                          ('BOTTOMPADDING', (0, 0), (-1, -1), 2)]))
story.append(KeepTogether([P('6. Izgled', h1), grid, P('Slika 3. Gore: netaknut teren izbliza. Dolje: poslije ~75 s kiše (tlo '
                                   'skinuto do stijene na padinama, pijesak u udolinama, jezera). Isti seed, '
                                   'ista kamera.', caption)]))
story.append(P('<b>Cijena na GPU.</b> Intel UHD (i7-1355U), prozor 1920×1080, simulacija pauzirana, isti pogled '
               'izbliza: 37 FPS s proceduralnom paletom, 29–30 FPS s teksturama (oko +6 ms po frejmu). Izdaleka, '
               'gdje se čitaju male mipmape, razlika je manja. Očitano s brojača FPS u rendereru, ne posebnim '
               'mjerenjem.'))

story.append(P('7. Pokretanje', h1))
story.append(Preformatted(
    'cd ..\\opengl-forward-renderer\n'
    'cmake --build build\n'
    'cd build\\test-app; .\\TestApp.exe          # scena Erosion (PRS), tab Terr, sekcija Ground textures\n'
    '\n'
    '# mjerenje učitavanja (bez prozora):\n'
    'cmake --build build --target ErosionTextureBench\n'
    'build\\test-app\\ErosionTextureBench.exe assets\\textures\\erosion --csv load_bench.csv\n'
    '\n'
    '# ponovno pakovanje tekstura iz Poly Haven izvora:\n'
    'powershell -ExecutionPolicy Bypass -File tools\\erosion_textures\\download_sources.ps1\n'
    'cmake --build build --target ErosionTexturePack\n'
    'build\\test-app\\ErosionTexturePack.exe build\\erosion_texture_sources assets\\textures\\erosion', code))

doc = SimpleDocTemplate(OUT, pagesize=A4, leftMargin=18 * mm, rightMargin=18 * mm,
                        topMargin=18 * mm, bottomMargin=16 * mm,
                        title='4K teksture terena – PRS P11', author='PRS P11 tim')
doc.build(story, onFirstPage=on_page, onLaterPages=on_page)
print('upisano:', OUT)
