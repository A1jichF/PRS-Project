"""PDF o kiši četkicom (kiša ispod miša) u Erosion sceni renderera: novi C API v5
(prs_erosion_set_rain_brush), kako radi u simulaciji, testovi, upotreba u sceni.

Pokretanje: python p1.docs/izvor_pdf/make_pdf_rain.py p1.docs/lab5_generator_terena/PRS_kisa_cetkicom.pdf

Slike: rain_brush.jpg (ista kao docs/img/erosion_rain_brush.jpg u forku), rain_ui.jpg
(sekcija Rain brush u UI-ju). Isti stil i paleta kao make_pdf_observer.py.
"""
import os
import sys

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
    canvas.drawString(18 * mm, A4[1] - 11 * mm, 'PRS P11 – Erozija terena · Kiša četkicom')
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



# ── Sadržaj ──────────────────────────────────────────────────────────────────
story = []
story.append(P('Kiša četkicom (kiša ispod miša)', title))
story.append(P('PRS P11 · Shallow-water + erozija terena · 9. 12. 2026 · prs_erosion.dll (C API verzija 5) i '
               'Erosion scena u rendereru', subtitle))

story.append(note(
    '<b>Ukratko.</b> Asistent je tražio da se kiša može pustiti lokalno, ispod miša. U sceni se tipkom '
    '<b>R</b> uključi četkica: dok se drži lijevo dugme miša iznad terena, kiša pada samo u krugu ispod '
    'kursora, voda teče niz padine i erodira ih, a kad se dugme pusti, kiša staje. Za to je DLL simulacije '
    'dobio jednu funkciju (<b>C API verzija 5</b>), a kerneli simulacije (sekvencijalni, SIMD, OpenMP) nisu '
    'mijenjani: rezultat je i dalje bit-identičan za svaki broj niti. Engine nije mijenjan.'))
story.append(Spacer(1, 6))

story.append(KeepTogether([img('rain_brush.jpg', PAGE_W),
                           P('Slika 1. Kiša četkicom na padini (poluprečnik 15, jačina 0,5/s, ~15 s): plavi prsten '
                             'leži na terenu, kapi padaju iznad njega, a voda se skuplja u prstenu i otiče niz '
                             'padinu u jezero. Gore je posmatrač iz prošle faze.', caption)]))

story.append(P('1. Šta je urađeno', h1))
story += bullets([
    f'<b>PRS-Project</b>: {C("prs_erosion_set_rain_brush")} u {C("p1.include/prs_erosion.h")} i '
    f'{C("p1.src/ErosionApi.cpp")}; četkica u klasi {C("Simulation")} ({C("p1.include/erosion/Simulation.h")}, '
    f'{C("p1.src/Simulation.cpp")}); dva nova testa u {C("p1.tests/test_capi.cpp")} (ukupno 131, svi prolaze).',
    f'<b>Fork renderera</b>: novi DLL u {C("external/prs-erosion")}; sekcija <i>Rain brush</i> u '
    f'{C("ErosionScene")} (nišanjenje, poziv DLL-a prije koraka simulacije, prsten i kapi); opis u '
    f'{C("docs/erosion.md")}, sekcija <i>Rain brush</i>.',
])

story.append(P('2. Novi C API (verzija 5)', h1))
story.append(Preformatted(
    '/* Kiša četkicom (od verzije 5): kao jedan izvor, `rate` visine vode u sekundi\n'
    ' * svakoj ćeliji unutar kruga poluprečnika `radius` (u ćelijama) oko (x, y),\n'
    ' * u svakom koraku dok se ne promijeni. rate <= 0 ili radius <= 0 je gasi. */\n'
    'int prs_erosion_set_rain_brush(PrsErosion* sim, float x, float y,\n'
    '                               float radius, float rate);', code))
story += bullets([
    '<b>Zašto nova funkcija.</b> API je imao samo trajne izvore vode ('
    f'{C("prs_erosion_add_source")}) i brisanje svih izvora odjednom. Za kišu koja prati miš izvor bi se '
    'morao brisati i dodavati u svakom frejmu, a brisanje bi obrisalo i izvor rijeke iz riječnog scenarija. '
    'Četkica je zato poseban, jedan, privremeni izvor koji program pomjera ili gasi.',
    '<b>Kako radi.</b> Na početku svakog koraka simulacija napravi listu izvora za taj korak: trajni izvori '
    'i, ako je uključena, četkica. Ta lista ide u iste kernele kao i do sada (faza 1, dodavanje vode). '
    'Kerneli zato nisu mijenjani, pa sekvencijalna, SIMD i OpenMP verzija i dalje daju bit-identičan '
    'rezultat.',
    f'<b>Pravila.</b> Centar se zaokruži na najbližu ćeliju; krug smije zahvatiti rub mreže. '
    f'{C("prs_erosion_reset")} i {C("prs_erosion_setup_river")} prave novu simulaciju, pa gase četkicu '
    '(izvori ostaju). Neispravni argumenti (NaN, beskonačno, NULL) vraćaju 0 i poruku u '
    f'{C("prs_erosion_last_error")}. Verzija API-ja je povećana na 5, pa stari DLL i novi header ne '
    'mogu raditi zajedno.',
])
story.append(P('<b>Testovi</b> (kroz pravi DLL):'))
story.append(table([
    ['Test', 'Provjerava'],
    [C('capi_kisa_cetkicom_dodaje_vodu_samo_u_krugu'),
     'ravan teren bez kiše i isparavanja: poslije jednog koraka ukupna voda = 29 ćelija × dt × rate (krug '
     'poluprečnika 3); daleke ćelije suhe; ugašena četkica više ne dodaje vodu; greške vraćaju 0'],
    [C('capi_kisa_cetkicom_isto_kao_izvor_ne_brise_izvore_reset_je_gasi'),
     'izvor + četkica daje bit-identično polje vode kao dva izvora (na 1 i na 4 niti); poslije reseta '
     'ostaje samo izvor'],
], [78 * mm, PAGE_W - 78 * mm]))

story.append(P('3. Kako se koristi u sceni', h1))
ui = Table([[img('rain_ui.jpg', 62 * mm), table([
    ['Kontrola', 'Šta radi'],
    ['<b>Rain under the mouse</b> (R)', 'uključi/isključi četkicu; oslobodi miš'],
    ['lijevo dugme (držati)', 'kiša u prstenu ispod kursora; sa zarobljenim mišem (TAB) ispod centra ekrana'],
    ['Radius', 'poluprečnik prstena u jedinicama svijeta (zadano 15; teren je 512 širok)'],
    ['Intensity', 'visina vode u sekundi u prstenu (zadano 0,5, tj. 100× zadana kiša po cijeloj mapi)'],
], [34 * mm, PAGE_W - 62 * mm - 40 * mm])]], colWidths=[66 * mm, PAGE_W - 66 * mm])
ui.setStyle(TableStyle([('VALIGN', (0, 0), (-1, -1), 'TOP'), ('LEFTPADDING', (0, 0), (-1, -1), 0)]))
story.append(ui)
story.append(P('Slika 2. Sekcija <i>Rain brush</i> u tabu <i>Terr</i> (ispod je stanje: gdje pada kiša).', caption))
story += bullets([
    'Radi i iz očiju posmatrača: tamo lijevo dugme pušta kišu umjesto da okreće pogled (okreće se desnim '
    'dugmetom ili strelicama). Četkica i postavljanje posmatrača se međusobno isključuju (R i P).',
    'Voda se dodaje samo dok simulacija radi; na pauzi se kapi vide, ali vode nema (piše u panelu).',
])

story.append(P('4. Kako scena to radi', h1))
story += bullets([
    '<b>Nišanjenje</b>: ista zraka kao za postavljanje posmatrača (kroz kursor ili centar ekrana, korak '
    'pola ćelije po mreži visina, bisekcija). Tačka u svijetu se pretvori u ćelije: '
    f'{C("x_c = (x / 512 + 0,5) · (W − 1)")}, a poluprečnik se podijeli veličinom ćelije (512 / 255 ≈ 2 '
    'jedinice na 256²; zadanih 15 jedinica je ~7,5 ćelija, oko 177 ćelija u krugu).',
    '<b>Redoslijed u frejmu</b>: četkica se postavi prije koraka simulacije (dok se dugme drži na mjestu '
    'ispod kursora, inače jačina 0), pa voda pada već u koraku istog frejma.',
    '<b>Prikaz</b>: prsten je 72 tačke na visini terena ispod njih, a ~300 kapi pada kroz stub iznad kruga '
    'i kreće ponovo od vrha kad dođe do tla. Oboje se crta preko slike (ImGui), pa se vidi i iza brda.',
    '<b>Cijena</b> nije posebno mjerena: četkica dodaje vodu u ~180 ćelija po koraku (od 65 536 na 256²), '
    'a kapi su 300 linija.',
])

story.append(P('5. Pokretanje', h1))
story.append(Preformatted(
    'cmake --build build                  # u PRS-Project\n'
    'build\\erosion_tests.exe              # testovi (131)\n'
    'cmake --install build --prefix ..\\opengl-forward-renderer\\external\\prs-erosion\n'
    'cd ..\\opengl-forward-renderer\n'
    'cmake --build build --target TestApp\n'
    'cd build\\test-app; .\\TestApp.exe     # scena Erosion (PRS), R, držati lijevo dugme', code))

doc = SimpleDocTemplate(OUT, pagesize=A4, leftMargin=18 * mm, rightMargin=18 * mm,
                        topMargin=18 * mm, bottomMargin=16 * mm,
                        title='Kiša četkicom – PRS P11', author='PRS P11 tim')
doc.build(story, onFirstPage=on_page, onLaterPages=on_page)
print('upisano:', OUT)
