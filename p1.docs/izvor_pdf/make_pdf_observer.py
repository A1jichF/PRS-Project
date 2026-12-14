"""PDF o posmatraču („čikica“) u Erosion sceni renderera: figura na terenu i pogled iz njenih očiju
kao Google Street View (okretanje bez kretanja), postavljanje klikom, praćenje erozije.

Pokretanje: python p1.docs/izvor_pdf/make_pdf_observer.py p1.docs/lab5_generator_terena/PRS_posmatrac.pdf

Slike: obs_figure.jpg i obs_view.jpg (iste kao docs/img/erosion_observer_*.jpg u forku),
obs_preview.jpg (isječak: nišan i plavi pregled), obs_ui.jpg (sekcija Observer u UI-ju).
Isti stil i paleta kao make_pdf_textures.py.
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
    canvas.drawString(18 * mm, A4[1] - 11 * mm, 'PRS P11 – Erozija terena · Posmatrač (Street View)')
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
story.append(P('Posmatrač („čikica“) u Erosion sceni', title))
story.append(P('PRS P11 · Shallow-water + erozija terena · 8. 12. 2026 · opengl-forward-renderer, '
               'grana feature/erosion-scene', subtitle))

story.append(note(
    '<b>Ukratko.</b> Asistent je tražio da se na mapu može postaviti posmatrač koji se, kao na Google Street '
    'View-u, samo okreće i gleda oko sebe (hodanje nije obavezno). U sceni sada na terenu stoji mala figura; '
    'klikom na teren se premješta, a dugme <i>Look around</i> (tipka <b>V</b>) stavlja kameru u njene oči, gdje '
    'miš samo okreće pogled. Figura i oči svaki frejm prate tlo, pa posmatrač tone dok voda odnosi zemlju i '
    'diže se na nanosima. Engine nije mijenjan: sve je u sceni, novom shaderu i novim fajlovima.'))
story.append(Spacer(1, 6))

story.append(P('1. Šta je urađeno', h1))
story += bullets([
    f'{C("test-app/src/ErosionObserver.h/.cpp")}: mreža figure (15 kutija i okrugla glava, ~510 verteksa) i '
    'žutog romba (markera) iznad nje; zraka iz kamere kroz tačku na ekranu i presjek zrake s terenom.',
    f'{C("assets/shaders/erosion_observer.frag")}: figura i marker se osvjetljavaju istim kodom kao teren '
    '(sunce, kaskadne sjene, ambijent, magla); figura baca sjenu.',
    f'{C("test-app/src/ErosionScene.*")}: postavljanje, pogled iz očiju, praćenje tla i nova sekcija '
    '<i>Observer</i> u tabu <i>Terr</i>.',
    f'Opis i kontrole na engleskom: {C("docs/erosion.md")} u forku, sekcija <i>Observer</i>.',
])

half = PAGE_W / 2
grid = Table([[img('obs_figure.jpg', half - 4), img('obs_view.jpg', half - 4)],
              [P('<b>Iz slobodne kamere</b>: figura (3× uvećana) i marker', small),
               P('<b>Iz očiju posmatrača</b> (visina očiju 1,7)', small)]],
             colWidths=[half] * 2)
grid.setStyle(TableStyle([('ALIGN', (0, 0), (-1, -1), 'CENTER'), ('LEFTPADDING', (0, 0), (-1, -1), 2),
                          ('RIGHTPADDING', (0, 0), (-1, -1), 2), ('TOPPADDING', (0, 0), (-1, -1), 2),
                          ('BOTTOMPADDING', (0, 0), (-1, -1), 2)]))
story.append(KeepTogether([grid, P('Slika 1. Isto mjesto na padini, poslije ~15 s kiše (voda u koritu ispod). '
                                   'U pogledu iz očiju figura i marker se ne crtaju.', caption)]))

story.append(P('2. Kako se koristi', h1))
ui = Table([[img('obs_ui.jpg', 58 * mm), table([
    ['Kontrola', 'Šta radi'],
    ['<b>Place</b> (P)', 'oslobodi miš; plava figura prati kursor po terenu, lijevi klik postavlja posmatrača tu. '
                         'Ponovo P otkazuje.'],
    ['<b>Look around</b> (V)', 'kamera u oči posmatrača; ponovo V vraća slobodnu kameru tamo gdje je bila'],
    ['Look around after placing', 'postavljanje odmah ulazi u pogled (zadano)'],
    ['Position X, Z', 'pomjeranje slajderom (jedinice svijeta, teren je 512 širok)'],
    ['Eye height', 'visina očiju iznad tla; 1,7 = čovjek, više = vidikovac'],
    ['Figure size, Map marker', 'veličina figure gledano izdaleka (zadano 3×); romb iznad nje'],
    ['Walk (WASD)', 'u pogledu WASD hoda po tlu (Shift 3×); isključeno = samo okretanje'],
], [36 * mm, PAGE_W - 58 * mm - 42 * mm])]], colWidths=[62 * mm, PAGE_W - 62 * mm])
ui.setStyle(TableStyle([('VALIGN', (0, 0), (-1, -1), 'TOP'), ('LEFTPADDING', (0, 0), (-1, -1), 0)]))
story.append(ui)
story.append(P('Slika 2. Sekcija <i>Observer</i> u tabu <i>Terr</i> i njene kontrole.', caption))
story.append(P('<b>U pogledu iz očiju</b> se okreće kao na Street View-u: prevlačenje lijevim dugmetom (slika '
               'prati kursor), držanje desnog dugmeta ili <b>TAB</b> (miš zarobljen, kao u igri), strelice; '
               'točkić miša zumira (mijenja vidni ugao).'))

story.append(P('3. Postavljanje klikom', h1))
pv = Table([[img('obs_preview.jpg', 70 * mm), [
    P('Kad se uključi postavljanje, miš se oslobodi (nije potreban TAB). Svaki frejm se kroz kursor pusti zraka '
      'i na mjestu gdje pogodi teren crta se <b>plava kopija figure</b> s plavim rombom: tu će posmatrač stati '
      'na klik. Ako se miš zarobi (TAB), u centru ekrana se pojavi <b>nišan</b> i zraka ide kroz centar; '
      'kamera se okreće dok se ne nacilja.'),
    P('Figura se okrene od kamere, pa pogled iz očiju počinje u istom smjeru u kojem je gledala kamera.'),
]]], colWidths=[74 * mm, PAGE_W - 74 * mm])
pv.setStyle(TableStyle([('VALIGN', (0, 0), (-1, -1), 'TOP'), ('LEFTPADDING', (0, 0), (-1, -1), 0)]))
story.append(pv)
story.append(P('Slika 3. Postavljanje sa zarobljenim mišem: nišan u centru, plavi pregled ispod njega; iznad je '
               'trenutni posmatrač sa žutim markerom.', caption))
story.append(P('<b>Zraka.</b> Tačka na ekranu se pretvori u normalizovane koordinate (x, y u [−1, 1]) i '
               'pomnoži inverznom matricom pogleda i projekcije na bliskoj i dalekoj ravni; razlika daje smjer. '
               'Zraka se odsiječe na pravougaonik terena i ide korakom od pola ćelije (1 jedinica na 256²), '
               'svaki put upoređujući svoju visinu s bilinearnom visinom terena iz simulacije. Na prvom koraku '
               'ispod tla presjek se suzi bisekcijom (16 koraka). Najviše ~730 uzoraka po frejmu, pa je cijena '
               'zanemariva.'))
story.append(Preformatted(
    'ScreenRay(inverse(viewProj), ndc, origin, dir);          // ErosionObserver.cpp\n'
    'for (t = t0 + step; t <= t1; t += step)                  // step = pola ćelije\n'
    '    if (origin.y + t*dir.y <= teren(origin + t*dir)) {  // prvi put ispod tla\n'
    '        bisekcija(tPrev, t);  return pogodak;\n'
    '    }', code))

story.append(P('4. Pogled iz očiju i praćenje erozije', h1))
story += bullets([
    '<b>Kamera.</b> Standardni kontroler enginea i dalje radi (okretanje mišem, zoom točkićem), a scena poslije '
    'njega samo postavi poziciju kamere u oči. Tako se ne mijenja engine, a slobodno letenje kamere je '
    'isključeno.',
    '<b>Prevlačenje kao Street View.</b> Pomak miša se pretvara u ugao: stepeni po pikselu = vidni ugao / visina '
    'prozora, pa tačka ispod kursora (približno) ostaje ispod kursora; smjer je obrnut od pomaka (vučeš sliku).',
    '<b>Prati tlo.</b> Svaki frejm, poslije koraka simulacije, figura i oči uzmu bilinearnu visinu terena '
    'ispod sebe. Posmatrač tako tone kad voda odnese tlo i diže se na nanosu. Visina očiju se glača '
    '(vremenska konstanta ~0,08 s), da stepenice mreže i talasi ne tresu sliku. U vodi dubljoj od visine '
    'očiju oči ostaju malo iznad površine.',
    '<b>Crtanje.</b> Figura, marker i dvije plave kopije su četiri dodatna objekta u istom formatu verteksa kao '
    'teren, nacrtani sa terrain.vert i erosion_observer.frag; boja je upisana u polja verteksa koja teren '
    'koristi za podatke simulacije. Marker se skalira s udaljenošću (0,03 · udaljenost), pa je na ekranu uvijek '
    'iste veličine. Nišan je crtež ImGui-ja preko slike.',
])

story.append(P('5. Pokretanje', h1))
story.append(Preformatted(
    'cd ..\\opengl-forward-renderer\n'
    'cmake --build build --target TestApp\n'
    'cd build\\test-app; .\\TestApp.exe     # scena Erosion (PRS), tab Terr, sekcija Observer\n'
    '                                     # P, klik na teren -> pogled iz očiju; V za izlaz', code))

doc = SimpleDocTemplate(OUT, pagesize=A4, leftMargin=18 * mm, rightMargin=18 * mm,
                        topMargin=18 * mm, bottomMargin=16 * mm,
                        title='Posmatrač u Erosion sceni – PRS P11', author='PRS P11 tim')
doc.build(story, onFirstPage=on_page, onLaterPages=on_page)
print('upisano:', OUT)
