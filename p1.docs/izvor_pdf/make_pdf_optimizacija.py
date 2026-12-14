"""PDF samo o fazi A (sekvencijalna optimizacija): po dva VTune runa prije i poslije.

Pokretanje: python p1.docs/izvor_pdf/make_pdf_optimizacija.py p1.docs/lab3_VTune_optimizacija/PRS_VTune_optimizacija.pdf

Screenshotovi iz VTune GUI-ja (opciono, uključuju se ako postoje, JPEG):
  shot_opt_prije_1.jpg, shot_opt_prije_2.jpg, shot_opt_poslije_1.jpg, shot_opt_poslije_2.jpg
"""
import os
import sys

from reportlab.lib import colors
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.units import mm
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (Image, KeepTogether, Paragraph, Preformatted,
                                SimpleDocTemplate, Spacer, Table, TableStyle)

HERE = os.path.dirname(os.path.abspath(__file__))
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
SHADE = colors.HexColor('#f2f5f8')
NOTE = colors.HexColor('#fff7e6')
NOTE_EDGE = colors.HexColor('#e0a526')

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


def table(rows, widths, header=True, bold_last=False):
    data = [[P(c, cellb if (header and r == 0) or (bold_last and r == len(rows) - 1) else cell)
             for c in row] for r, row in enumerate(rows)]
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
    canvas.drawString(18 * mm, A4[1] - 11 * mm, 'PRS P11 – Erozija terena · VTune: dva mjerenja prije i poslije optimizacije')
    canvas.drawRightString(A4[0] - 18 * mm, 10 * mm, f'strana {doc.page}')
    canvas.setStrokeColor(RULE)
    canvas.setLineWidth(0.5)
    canvas.line(18 * mm, A4[1] - 12.5 * mm, A4[0] - 18 * mm, A4[1] - 12.5 * mm)
    canvas.restoreState()


# ── Podaci (p1.vtune/reports/ponovljeno_*: collect_log.txt, summary.txt, functions.csv) ──
RUNS = ['prije #1', 'prije #2', 'poslije #1', 'poslije #2']
TOTAL = [4.4075, 4.4844, 4.3272, 4.3464]          # ms/korak, tajmer programa
PHASES = [                                          # ms/korak po fazama
    ('dodavanje vode', [0.0232, 0.0250, 0.0225, 0.0239]),
    ('fluks', [0.8030, 0.8126, 0.8221, 0.8263]),
    ('voda + brzina', [0.6342, 0.6429, 0.6534, 0.6524]),
    ('erozija / depozicija', [2.1105, 2.1675, 2.0071, 2.0216]),
    ('transport sedimenta', [0.7817, 0.7851, 0.7719, 0.7708]),
    ('isparavanje', [0.0548, 0.0512, 0.0502, 0.0514]),
]
ELAPSED = [13.438, 13.783, 13.196, 13.254]          # s, VTune Elapsed Time
CPUTIME = [12.553, 12.623, 12.140, 12.260]          # s, VTune CPU Time
MCELLS = [59.5, 58.5, 60.6, 60.3]
FUNCS = [                                           # s CPU Time, VTune Hotspots
    ('erodeDeposit', [4.534, 4.605, 3.951, 4.167]),
    ('computeFlux', [2.334, 2.237, 2.212, 1.918]),
    ('transportSedimentFlux', [2.053, 1.941, 2.295, 2.052]),
    ('updateWaterAndVelocity', [1.922, 2.300, 1.694, 1.933]),
    ('std::sqrt', [1.078, 0.882, 1.106 + 0.178, 1.037 + 0.314]),
    ('std::min', [0.424, 0.440, 0.472, 0.494]),
]


def n(x, d=3):
    return f'{x:.{d}f}'.replace('.', ',')


def pct(x, d=1, sign=True):
    s = f'{x:+.{d}f}' if sign else f'{x:.{d}f}'
    return s.replace('.', ',').replace('-', '−') + ' %'


def avg(a, b):
    return (a + b) / 2


def spread(a, b):
    return abs(a - b) / min(a, b) * 100


def row(label, v, d=3):
    """label | prije 1 | prije 2 | razlika | poslije 1 | poslije 2 | razlika | promjena prosjeka"""
    pa, po = avg(v[0], v[1]), avg(v[2], v[3])
    return [label, n(v[0], d), n(v[1], d), pct(spread(v[0], v[1]), sign=False),
            n(v[2], d), n(v[3], d), pct(spread(v[2], v[3]), sign=False),
            pct((po - pa) / pa * 100)]


HDR = ['', 'prije #1', 'prije #2', 'razlika run 1/2', 'poslije #1', 'poslije #2', 'razlika run 1/2',
       'prosjek: prije → poslije']
W8 = [41 * mm, 16 * mm, 16 * mm, 17 * mm, 16 * mm, 16 * mm, 17 * mm, PAGE_W - 139 * mm]

tot_pa, tot_po = avg(*TOTAL[:2]), avg(*TOTAL[2:])
ero = PHASES[3][1]
ero_pa, ero_po = avg(*ero[:2]), avg(*ero[2:])
tot_gain = (tot_po - tot_pa) / tot_pa * 100
ero_gain = (ero_po - ero_pa) / ero_pa * 100

s = []

# ── Naslov ───────────────────────────────────────────────────────────────────
s += [
    P('VTune: dva mjerenja prije i dva poslije optimizacije', title),
    P('PRS P11 · Hidraulična erozija terena (virtual pipe model) · sekvencijalna verzija, faza A · '
      'mjereno 18. novembra 2026.', subtitle),
    P('Ukratko', h1),
]
s += bullets([
    '<b>Šta je mjereno:</b> samo matematički model erozije (svi koraci simulacije) kroz konzolni program '
    f'{C("erosion_cli")}, bez 3D prikaza i bez zapisivanja na disk. Alat je Intel VTune Profiler, analiza '
    '<i>Hotspots</i>.',
    '<b>Kako:</b> isti program pokrenut je dvaput sa starim kodom (prije optimizacije) i dvaput s novim '
    '(poslije), jedan run za drugim, pod istim uslovima. Dva runa istog koda pokazuju koliko je mjerenje '
    'ponovljivo, a poređenje prosjeka pokazuje efekat optimizacije.',
    f'<b>Ponovljivost:</b> dva runa istog koda razlikuju se za {pct(spread(*TOTAL[:2]), sign=False)} (prije) '
    f'i {pct(spread(*TOTAL[2:]), sign=False)} (poslije) u ukupnom vremenu po koraku.',
    f'<b>Rezultat:</b> ukupno vrijeme po koraku {n(tot_pa)} → {n(tot_po)} ms (<b>{pct(tot_gain)}</b>), '
    f'faza erozije {n(ero_pa)} → {n(ero_po)} ms (<b>{pct(ero_gain)}</b>). Rezultati simulacije su '
    'bit-identični prije i poslije (test kontrolnih zbirova, 88 testova prolazi).',
])

# ── 1. Uslovi ────────────────────────────────────────────────────────────────
s += [P('1. Uslovi mjerenja', h1)]
s += [table([
    ['', ''],
    ['Računar', 'Intel Core i7-1355U (2 P-jezgra + 8 E-jezgara), laptop na punjaču, Windows power mode '
                '<i>Best performance</i>, ostali programi zatvoreni (osim VS Code-a)'],
    ['Program', f'{C("erosion_cli")} (konzolni, bez prikaza), vezan za CPU 0 (P-jezgro), jedna nit'],
    ['Komanda', C('erosion_cli --size 512 --steps 3000 --out NUL --water-out NUL --scenario layer --depth 1 '
                  '--rain 0.02')],
    ['Scenarij', 'mreža 512 × 512 ćelija, fBm teren, sloj vode 1 m + kiša 0,02, sve faze modela uključene; '
                 '3000 koraka (~13 s po runu). Isti scenarij kao kod mjerenja sekvencijalnog vremena T_seq.'],
    ['Build', 'GCC (MSYS2), ' + C('-O3 -g -fno-omit-frame-pointer') + '. „Prije" = commit ' + C('f384d23') +
              ' (folder ' + C('build-vtune-before') + '), „poslije" = commit ' + C('53847c5') +
              ' (folder ' + C('build-vtune') + '). Kod simulacije se od tada nije mijenjao.'],
    ['VTune', 'Hotspots, softversko uzorkovanje (' + C('p1.bench\\vtune.ps1 -Analysis hotspots -Size 512') + ')'],
    ['Redoslijed', 'prije #1 → prije #2 → poslije #1 → poslije #2, jedan za drugim'],
    ['Rezultati', C('p1.vtune/reports/ponovljeno_prije_1 … ponovljeno_poslije_2') +
                  ' (summary, funkcije, linije koda, ' + C('info.txt') + ' s uslovima)'],
], [26 * mm, PAGE_W - 26 * mm], header=False)]

# ── 2. Šta je optimizovano ───────────────────────────────────────────────────
s += [P('2. Šta je optimizovano (faza A)', h1),
      P('Prvi VTune profil (10. 11.) pokazao je dva glavna uska grla u sekvencijalnom kodu: jedinica za '
        'dijeljenje zauzeta je u 52 % ciklusa, a 16 % rada propada na pogrešno predviđena grananja, '
        f'najviše u funkciji {C("erodeDeposit")} (erozija i taloženje). Na osnovu toga urađene su dvije izmjene:')]
s += [table([
    ['Izmjena', 'Zašto (iz profila)', 'Zadržano'],
    [C('-fno-math-errno') + ' (CMakeLists.txt)',
     f'{C("std::sqrt")} je imao dodatnu provjeru i poziv biblioteke za {C("errno")}; sada je jedna instrukcija '
     f'({C("sqrtss")}), rezultat isti', 'da'],
    [C('invX') + ' / ' + C('invY') + ' računati jednom, ne u svakoj ćeliji (' + C('erodeDeposit') + ')',
     'dijeljenje u svakoj ćeliji, a rezultat je uvijek isti broj (1/l ili 1/2l)', 'da'],
    ['erozija/depozicija bez grananja', 'pogrešna predviđanja grane erozija/depozicija',
     'ne: u mjerenju 1,9× sporije'],
    [C('computeFlux') + ': dijeljenje samo kad je K < 1', 'dijeljenje u svakoj ćeliji',
     'ne: brže na 2048², sporije na 512²'],
], [55 * mm, PAGE_W - 85 * mm, 30 * mm])]
s += [KeepTogether([P('Izmjena s ' + C('invX') + ' u kodu:', small),
      Preformatted('''// prije: dijeljenje u svakoj ćeliji
const float invX = xr > xl ? 1.0f / (static_cast<float>(xr - xl) * l) : 0.0f;

// poslije: dvije vrijednosti izračunate jednom prije petlje
const float invOneL = 1.0f / (1.0f * l);
const float invTwoL = 1.0f / (2.0f * l);
...
const float invX = invSpacing(xl, xr);   // invTwoL, invOneL ili 0''', code)])]

# ── 3. Rezultati ─────────────────────────────────────────────────────────────
s += [P('3. Rezultati: vrijeme po koraku (tajmer programa)', h1),
      P('Vremena mjeri sam program za svaku fazu simulacije; ona su najpouzdanija mjera za poređenje dva '
        'različita builda. Pod VTune-om program radi nešto sporije nego bez njega (T_seq na 512² je '
        'oko 3,4 ms/korak), ali to važi jednako za sva četiri runa.')]
rows = [HDR, row('<b>ukupno ms/korak</b>', TOTAL)]
rows += [row(name, v, 4) for name, v in PHASES]
rows += [row('Mćelija/s', MCELLS, 1)]
s += [table(rows, W8)]
s += [P('„razlika run 1/2" = koliko se razlikuju dva runa istog koda; „prosjek" = srednja vrijednost dva runa. '
        'Za Mćelija/s pozitivna promjena znači brže.', caption)]

s += [P('4. Rezultati: VTune sažetak i funkcije', h1)]
s += [table([HDR, row('Elapsed Time (s)', ELAPSED), row('CPU Time (s)', CPUTIME)], W8)]
s += [Spacer(1, 6)]
s += [table([HDR] + [row(name, v) for name, v in FUNCS], W8)]
s += [P('CPU Time po funkciji u sekundama (VTune Hotspots, 3000 koraka). ' + C('std::sqrt') + ' i ' +
        C('std::min') + ' su ugrađeni u kernele, ali ih VTune prikazuje odvojeno.', caption)]
s += [note('<b>Napomena o tumačenju.</b> VTune raspodjelu vremena po funkcijama između dva različita builda ne '
           'prikazuje pouzdano: kod istog kernela uzorci se mogu drugačije pripisati susjednim linijama i funkcijama '
           f'(npr. dio vremena {C("erodeDeposit")} pripisan {C("std::sqrt")}). Zato su za poređenje mjerodavni '
           'tajmeri programa (poglavlje 3) i ukupno vrijeme (Elapsed / CPU Time), a tabela po funkcijama služi da se '
           'vidi gdje se vrijeme troši.')]

# ── 5. Zaključak ─────────────────────────────────────────────────────────────
s += [P('5. Zaključak', h1)]
s += bullets([
    '<b>Mjerenje je ponovljivo.</b> Dva runa istog koda razlikuju se za 0,4–1,7 % u ukupnom vremenu, a CPU Time '
    'za 0,6–1,0 %.',
    f'<b>Optimizacija ubrzava fazu erozije za {pct(-ero_gain, sign=False)}</b>, i to u oba runa: najsporiji run '
    f'„poslije" ({n(ero[3], 4)} ms) brži je od najbržeg runa „prije" ({n(ero[0], 4)} ms). Erozija je jedina faza '
    'čiji se kod mijenjao.',
    f'<b>Ukupno je simulacija {pct(-tot_gain, sign=False)} brža</b> (CPU Time {pct((avg(*CPUTIME[2:]) - avg(*CPUTIME[:2])) / avg(*CPUTIME[:2]) * 100)}). '
    'Dobitak je mali jer je erozija oko polovine vremena koraka, a ostale faze nisu mijenjane. Faze fluks i '
    'voda + brzina imaju identičan strojni kod u oba builda; njihova razlika od oko 2 % je varijacija mjerenja.',
    'Ranije mjerenje (10. 11., po jedan run) dalo je ukupno −5,8 % i eroziju −8,7 %. Današnji dobitak je manji, '
    'ali istog smjera; zajedno pokazuju ukupno ubrzanje od 2,5–6 % i ubrzanje erozije od 6–9 %.',
    '<b>Preostala uska grla</b> (dijeljenja i korijeni koji zavise od podataka, grana erozija/depozicija) su '
    'svojstvo algoritma. Na jednom jezgru ih smanjuje SIMD (AVX2, 8 ćelija odjednom), a zatim OpenMP koristi '
    'više jezgara. To su sljedeće faze.',
])

# ── Screenshotovi (opciono) ──────────────────────────────────────────────────
SHOTS = [('shot_opt_prije_1.jpg', 'prije #1'), ('shot_opt_prije_2.jpg', 'prije #2'),
         ('shot_opt_poslije_1.jpg', 'poslije #1'), ('shot_opt_poslije_2.jpg', 'poslije #2')]
present = [(f, lbl) for f, lbl in SHOTS if os.path.exists(os.path.join(HERE, f))]
if present:
    s += [P('Prilog: VTune Summary za svaki run', h1)]
    for f, lbl in present:
        s += [KeepTogether([img(f, PAGE_W * 0.92),
                            P(f'VTune Hotspots, Summary: run {lbl} '
                              f'({C("p1.vtune/results/ponovljeno_" + lbl.replace(" #", "_"))}).', caption)])]

doc = SimpleDocTemplate(OUT, pagesize=A4, leftMargin=18 * mm, rightMargin=18 * mm,
                        topMargin=18 * mm, bottomMargin=17 * mm,
                        title='VTune: dva mjerenja prije i poslije optimizacije', author='PRS P11')
doc.build(s, onFirstPage=on_page, onLaterPages=on_page)
print('PDF:', OUT)
