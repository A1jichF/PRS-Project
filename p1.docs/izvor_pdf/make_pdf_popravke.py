"""PDF o popravkama simulacije i prikaza poslije OpenMP laba (29. 11. 2026).

Pokretanje: python p1.docs/izvor_pdf/make_pdf_popravke.py p1.docs/lab4_OpenMP/PRS_popravke_voda_erozija.pdf

Slike fix_*.jpg su screenshotovi iz renderera (problemi koje je tim prijavio i
stanje poslije popravke) i mape iz mjerenja. Brojke su iz mjerenja opisanih u
README-u (sekcije "Termalna erozija", "Prigušenje talasa", "Ograničenje brzine").
"""
import os
import sys

from reportlab.lib import colors
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.units import mm
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (Image, KeepTogether, PageBreak, Paragraph, Preformatted,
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
h2 = ParagraphStyle('h2', parent=body, fontName='Arial-Bold', fontSize=10.6, leading=14,
                    spaceBefore=6, spaceAfter=3, keepWithNext=1)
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


def pair(left, right, cap_left, cap_right, text):
    """Dvije slike jedna do druge, s kratkim natpisom ispod svake i opisom ispod para."""
    gap = 4 * mm
    w = (PAGE_W - gap) / 2
    t = Table([[img(left, w), img(right, w)], [P(cap_left, small), P(cap_right, small)]],
              colWidths=[w + gap / 2, w + gap / 2])
    t.setStyle(TableStyle([('LEFTPADDING', (0, 0), (-1, -1), 0), ('RIGHTPADDING', (0, 0), (-1, -1), 0),
                           ('VALIGN', (0, 0), (-1, -1), 'TOP')]))
    return KeepTogether([t, P(text, caption)])


def single(name, width, text):
    return KeepTogether([img(name, width), P(text, caption)])


def on_page(canvas, doc):
    canvas.saveState()
    canvas.setFont('Arial', 7.8)
    canvas.setFillColor(MUTED)
    canvas.drawString(18 * mm, A4[1] - 11 * mm, 'PRS P11 – Erozija terena · Popravke vode, erozije i prikaza')
    canvas.drawRightString(A4[0] - 18 * mm, 10 * mm, f'strana {doc.page}')
    canvas.setStrokeColor(RULE)
    canvas.setLineWidth(0.5)
    canvas.line(18 * mm, A4[1] - 12.5 * mm, A4[0] - 18 * mm, A4[1] - 12.5 * mm)
    canvas.restoreState()


story = []
story.append(P('Popravke vode, erozije i prikaza', title))
story.append(P('PRS P11 · poslije OpenMP laba · 29. 11. 2026 · PRS-Project i fork opengl-forward-renderer '
               '(grana feature/erosion-scene)', subtitle))
story.append(note(
    '<b>Ukratko.</b> Dok smo gledali simulaciju u rendereru, primijetili smo šest problema: uske kanale u '
    'jednom smjeru, "plivajuće" linije na tlu, nazubljenu vodu u jezerima, bijele linije na vodi, doline '
    'zatrpane ravnim naslagama i jezera bez potoka između njih. Svaki je izmjeren i uzrok pronađen. '
    'Pet je popravljeno (termalna erozija, dvije popravke shadera, prigušenje talasa, ograničenje brzine), '
    'a za šesti je objašnjeno zašto je takav i šta je isprobano. <b>U biblioteci su sve nove opcije po '
    'defaultu isključene</b>, pa su golden test i sva OpenMP mjerenja nepromijenjeni; renderer ih '
    'uključuje. Ukupno 110 testova, svi prolaze i s OpenMP-om i bez njega, i svaka nova opcija je '
    'bit-identična za svaki broj niti.'))
story.append(Spacer(1, 6))

story.append(P('Pregled', h1))
story.append(table([
    ['Problem', 'Uzrok', 'Popravka', 'U rendereru'],
    ['uski kanali u jednom smjeru', 'voda kopa, ništa ne obrušava strme stranice', 'termalna erozija', 'uključena, talus 33°'],
    ['linije na erodiranom tlu se pomjeraju', 'šum u koordinatama rotiranim oko centra mape', 'shader: dvije teksture po osama', '–'],
    ['nazubljena voda u jezerima ("piramide")', 'model vode nema prigušenja + erozija dna', 'prigušenje toka protiv nagiba', 'Wave damping 1,0'],
    ['bijele linije na vodi', 'pjena: pomak brzina × vrijeme raste bez granice', 'shader: pjena s dvije faze', '–'],
    ['doline zatrpane ravnim naslagama', 'tanak sloj vode dobija brzinu 100 m/s', 'ograničenje brzine (Froude)', 'Max Froude 1,0'],
    ['nema potoka između jezera', 'oticanje tanje od 2 cm; jezera se ne prelijevaju', 'objašnjeno, nije mijenjano', '–'],
], [42 * mm, 52 * mm, 44 * mm, PAGE_W - 138 * mm]))
story.append(P('Uz to je u rendereru Bedrock po defaultu <i>Uniform soil layer</i> (1 m tla iznad stijene).', caption))

# ── 1. Termalna erozija ───────────────────────────────────────────────────────
story.append(P('1. Termalna erozija (odronjavanje)', h1))
story.append(P('<b>Problem.</b> Na padinama su nastajali uski, oštri kanali širine 1–3 ćelije, svi u istom smjeru. '
               'Smjer je ispravan (niz padinu), ali oblik nije: gdje voda malo više teče, više i erodira, pa tu '
               'teče još više, a ništa ne obrušava strme stranice kanala. Model vode uz to šalje vodu samo '
               'prema 4 susjeda, pa se kanali lako "zaključaju" u kolone mreže.'))
story.append(pair('fix_channels_before.jpg', 'fix_channels_after.jpg',
                  'Prije: uski paralelni kanali (bez stijene).', 'Poslije: širi, zaobljeni kanali.',
                  'Slika 1. Kanali na padini prije i poslije termalne erozije (screenshotovi iz renderera).'))
story.append(P('<b>Rješenje</b> (Musgrave et al. 1989; Olsen 2004): gdje je nagib prema nekom od <b>8 susjeda</b> '
               'veći od ugla talusa, dio tla sklizne niže. Klizi samo tlo iznad stijene, a materijal se čuva.'))
story.append(Preformatted(
    'višak prema susjedu k:  e_k = max(0, (b - b_k) - dist_k * tan(talus))     dist_k = l ili l*sqrt(2)\n'
    'odneseno iz ćelije:     min(tlo, Kt*dt * max_k(e_k) / 2)                  tlo = b - stijena\n'
    'raspodjela susjedima:   proporcionalno e_k', code))
story += bullets([
    f'Dva prolaza (udio po jedinici viška, pa gather), kao konzervativni transport sedimenta: nema '
    f'konflikta pisanja, pa je paralelna verzija bit-identična. U {C("omp-fused")} su to prolazi D1 i D2 u istoj '
    f'regiji. Formula je na jednom mjestu ({C("p1.src/ThermalCell.h")}) za {C("seq")}, {C("omp")} i {C("omp-fused")}.',
    f'Parametri: {C("thermalEnabled")} (biblioteka: isključeno), {C("talusAngleDeg = 33")}, {C("thermalRate = 1/s")}; '
    f'CLI {C("--thermal --talus --thermal-rate")}.',
    'Cijena: korak je oko 2× sporiji (8 susjeda, dva prolaza više): na 256² s 8 niti 0,56 → 1,16 ms.',
])
story.append(table([
    ['fBm 256², kiša 0,005, 20 000 koraka', '"izbrazdanost" (|Laplacian|) prema početnom', 'najdublji usjek'],
    ['bez stijene', '<b>+389 %</b>', '−34,4'],
    ['bez stijene + termalna', '−59 %', '−20,2'],
    ['tlo 1,0 iznad stijene', '+50 %', '−1,0'],
    ['tlo 1,0 + termalna', '<b>+4,5 %</b>', '−1,0'],
], [62 * mm, 70 * mm, PAGE_W - 132 * mm]))
story.append(single('fix_thermal_maps.jpg', PAGE_W,
                    'Slika 2. Promjena terena (siva = bez promjene, tamno = erozija, svijetlo = taloženje). '
                    'Redom: bez stijene, bez stijene + termalna, tlo 1,0, tlo 1,0 + termalna. Gusta mreža tankih '
                    'kanala nestaje uz termalnu eroziju.'))

# ── 2. Shader ─────────────────────────────────────────────────────────────────
story.append(P('2. Shaderi: linije koje "plivaju"', h1))
story.append(P('2.1 Brazde na erodiranom tlu', h2))
story.append(P('Erodirano tlo je bilo prekriveno izduženim šumom ("brazde" niz padinu) u koordinatama '
               'rotiranim prema normali, i to <b>oko centra mape</b>. Na 250 jedinica od centra zaokret normale '
               'od samo 1° pomjeri šum za cijelu brazdu. Normala se mijenja na svakoj ivici trougla i u svakom '
               'koraku simulacije, pa su nastajale cik-cak linije koje prate trouglove i stalno se pomjeraju. '
               'Isto je bilo i s tamnim tragovima kiše na strmim stijenama.'))
story.append(P(f'<b>Popravka:</b> dvije obične izdužene teksture (jedna po x, druga po z) miješaju se prema pravcu '
               f'padine ({C("DownhillAlongZ")}). Koordinate šuma više ne zavise od normale, nego samo težina '
               f'miješanja, i to glatko (oko 0,03 za 1°). Commit {C("558e233")} u forku.'))
story.append(P('2.2 Bijele linije na vodi', h2))
story.append(P(f'Pjena na vodi je uzimala šum na poziciji {C("xz − brzina·vrijeme")}, a vrijeme raste bez granice. '
               'Poslije nekoliko minuta i razlika u brzini od 0,01 između susjednih piksela pomjeri šum za cijeli '
               'uzorak (300 s · 0,01 · 0,6 = 1,8 jedinica), pa se pjena raspadne u tanke bijele linije koje prate '
               'polje brzine, sve više što scena duže radi. <b>Popravka:</b> pjena koristi istu tehniku kao talasići '
               f'(dvije faze koje se smjenjuju, pomak ostaje ograničen). Commit {C("81416f3")}.'))
story.append(pair('fix_rill_lines.jpg', 'fix_foam_lines.jpg',
                  'Cik-cak linije na erodiranom tlu.', 'Bijele linije pjene na ušću u jezero.',
                  'Slika 3. Oba problema prije popravke (screenshotovi tima). Uzrok je u oba slučaja isti: '
                  'koordinate šuma koje se pojačano pomjeraju (rotacija oko centra, odnosno brzina × vrijeme).'))

# ── 3. Prigušenje talasa ──────────────────────────────────────────────────────
story.append(P('3. Nazubljena voda u jezerima: prigušenje talasa', h1))
story.append(P('<b>Problem.</b> Uz kišu bez isparavanja teren se puni i nastaju duboka jezera. Njihova površina je '
               'postajala nazubljena ("piramide" koje skakuću), i to sve više s vremenom.'))
story.append(pair('fix_spiky_water.jpg', 'fix_water_mound.jpg',
                  'Nazubljena površina dubokog jezera.', 'Prvi pokušaj (obično trenje): brdo vode kod izvora rijeke.',
                  'Slika 4. Lijevo problem, desno greška prvog pokušaja popravke.'))
story.append(P('<b>Mjerenje uzroka</b> (fBm 256², kiša 0,01, isparavanje 0; nazubljenost = prosjek |h − prosjek 4 '
               'susjeda| u dubokoj vodi):'))
story.append(table([
    ['Postavka', 'nazubljenost (40 000 koraka)'],
    ['bez erozije', '0,013 (mirno)'],
    ['samo termalna erozija', '0,006 (mirno)'],
    ['samo hidraulička erozija', '<b>1,82</b> i raste'],
    ['hidraulička + termalna', '<b>2,50</b> i raste'],
    ['manji dt (0,02 / 0,01 / 0,005, 400 s)', '1,17 / 1,14 / 1,28: isto, nije nestabilnost koraka'],
], [70 * mm, PAGE_W - 70 * mm]))
story.append(P('Mehanizam je zatvoren krug: Mei-jev model vode <b>nema prigušenja</b>, pa talasi nikad ne zamru → '
               'talasi daju lažnu brzinu u mirnoj vodi (~0,5) → ta brzina erodira i taloži dno → svaka promjena dna '
               'odmah pomjeri površinu (h = b + d) → novi talasi. Termalna erozija nije uzrok.'))
story.append(P('<b>Prvi pokušaj, obično trenje</b> (stari fluks se svaki korak smanji), smirio je jezera, ali je '
               'usporio i <b>svu</b> tekuću vodu: trenje ograničava brzinu toka, pa se kod jakog izvora voda gomilala '
               'u brdo i sporo se slivala (slika 4 desno). Zato je zamijenjeno.'))
story.append(P(f'<b>Konačno rješenje: prigušenje samo protiv nagiba</b> ({C("p1.src/PipeFlux.h")}). Stari fluks se '
               f'pomnoži s {C("1 − fluxDamping·dt")} samo kad razlika visina djeluje <b>protiv</b> toka, a to je '
               'upravo ljuljanje talasa i penjanje vode uzbrdo. Voda koja teče niz nagib se ne usporava.'))
story.append(table([
    ['', 'dubina kod izvora rijeke (100 s)', 'doseg rijeke', 'jezero: nazubljenost (400 s)'],
    ['bez prigušenja (Mei)', '0,64', '249', '<b>1,80</b> i raste'],
    ['obično trenje 0,5 (odbačeno)', '<b>14,7</b>', '205', '0,001'],
    ['<b>prigušenje protiv nagiba 1,0</b>', '1,81', '<b>249</b>', '<b>0,004</b>'],
    ['prigušenje protiv nagiba 3,0', '2,59', '249', '0,005'],
], [52 * mm, 44 * mm, 28 * mm, PAGE_W - 124 * mm]))
story.append(P('Rijeka (scenarij river, izvor 2,0) stiže jednako daleko i jednako brzo kao bez prigušenja, a jezero je '
               'mirno. Udio toka koji ide uz nagib površine vode pao je sa 45 % na 4 %. Isproban je i '
               f'parametar koji slabi eroziju u dubokoj vodi: pomogao je samo djelimično (1,80 → 0,79) i uklonjen je. '
               f'Parametar {C("fluxDamping")} (biblioteka: 0), CLI {C("--damping")}.', caption))
story.append(single('fix_river_ok.jpg', PAGE_W * 0.62,
                    'Slika 5. Scenarij rijeke s izvorom 2,0 poslije popravke: voda teče niz korito, bez brda kod izvora.'))

# ── 4. Froude ─────────────────────────────────────────────────────────────────
story.append(P('4. Doline zatrpane naslagama: ograničenje brzine', h1))
story.append(P('<b>Problem.</b> Uz jaku kišu i veliko isparavanje (0,01 / 0,2) ravna bež površina je rasla u dolinama i '
               'izgledala kao voda koja se penje. To nije voda, nego <b>naslage</b>: doline su se zatrpavale do ravnog '
               'nivoa (shader nataloženi materijal boji svijetlo bež).'))
story.append(P(f'<b>Uzrok</b> je poznati artefakt modela: ćelija s tankim slojem vode se isprazni u jednom koraku, pa '
               f'formula {C("u = ΔW / (l·d)")} daje brzinu ≈ l/dt = <b>100 m/s</b> za sloj od nekoliko centimetara. '
               'Kapacitet nošenja raste s brzinom, pa kiša na padini odnese cijelo tlo za sekundu, a voda nosi '
               'sedimenta koliko pola svoje zapremine. Faktor dubine Kdmax to samo ublažava.'))
story.append(P(f'<b>Rješenje:</b> {C("|v| ≤ maxFroude · √(g·d)")}. √(g·d) je brzina talasa u vodi dubine d, a prirodni '
               'tokovi rijetko idu brže od toga (Froudeov broj ~1). Ograničava se samo brzina koju koriste erozija, '
               'SL transport i prikaz; <b>tok vode (fluks) ostaje isti</b>.'))
story.append(table([
    ['tlo 1,0, termalna, prigušenje 1; 250 s', 'kiša 0,005 / isp. 0,015: naslage > 2 m / najviše',
     'kiša 0,01 / isp. 0,2: naslage > 2 m / najviše', 'najveća brzina'],
    ['bez ograničenja', '12,4 % / +15,2', '12,2 % / +16,2', '100'],
    ['<b>Froude 1</b>', '<b>6,0 % / +9,6</b>', '<b>5,7 % / +10,4</b>', '4–5'],
    ['Froude 2', '6,5 % / +10,0', '6,1 % / +10,8', '7–9'],
], [46 * mm, 46 * mm, 46 * mm, PAGE_W - 138 * mm]))
story.append(pair('fix_froude0.jpg', 'fix_froude1.jpg',
                  'Bez ograničenja: ogoljene padine, doline pune naslaga.', 'Froude 1: padine zadržavaju tlo, male bare.',
                  'Slika 6. Isti teren (engine, seed 43), kiša 0,01, isparavanje 0,2, 40 s simulacije, ista kamera.'))
story.append(P(f'Parametar {C("maxFroude")} (biblioteka: 0), CLI {C("--froude")}. Ko želi jaču eroziju, može ga u '
               'rendereru povećati na 2.', caption))

# ── 5. Potoci ─────────────────────────────────────────────────────────────────
story.append(P('5. Zašto nema potoka između dva jezera', h1))
story.append(pair('fix_no_stream.jpg', 'fix_lake_rising.jpg',
                  'Jezero na visoravni, bez vidljivog potoka prema donjem.', 'Isparavanje 0: jezero se penje uz padine.',
                  'Slika 7. Dva česta utiska koja nisu greške u kodu.'))
story += bullets([
    '<b>Voda se stvarno sliva, ali kao sloj tanji od 2 cm</b> raširen po cijeloj padini, a ne kao potok. '
    'Samo 1–5 % mape ima vodu dubine između 2 i 20 cm; ostalo je jezero ili tanje od 2 cm. Prikaz crta vodu '
    'tek od 0,2 (<i>Min visible depth</i>), a ni niži prag ne bi pokazao potok.',
    '<b>Jezero se ne prelije.</b> Kod Mei-ja je isparavanje proporcionalno dubini: jezero od 10 m gubi 15 cm/s uz '
    'Ke = 0,015, pa nikad ne napuni udolinu do ruba. Isprobano je ograničenje isparavanja (najviše E po sekundi, '
    'kao stvarno isparavanje po površini): jezera su postala veća i spajala se (najveća skupina vode 10 % → '
    '15–17 %), ali potoci nisu nastali, a uz zatvorene rubove se mapa polako puni. Zato nije zadržano.',
    '<b>Isparavanje 0 puni mapu.</b> Rubovi su zatvoreni, pa voda nema kuda: nivo jezera je rastao sa 27,3 na '
    '33,7 za 600 s, a mokri dio mape sa 15 % na 37 % (uz isparavanje 0,015 se ustali: 25,8 → 27,8, 11 % → 19 %). '
    'To izgleda kao da voda ide uzbrdo. Pravi tok uzbrdo (protiv nagiba površine) je samo 4 % toka.',
    'Jasan potok nastaje uz izvor vode (scenarij rijeke).',
])

# ── 6. Renderer, API, testovi ─────────────────────────────────────────────────
story.append(P('6. Renderer, C API i testovi', h1))
story.append(table([
    ['Kontrola (tab Terr)', 'Zadano', 'Značenje'],
    ['Simulation → Threads', '8', 'broj niti simulacije (OpenMP), 1 = sekvencijalno'],
    ['Water → Wave damping', '1,0 /s', 'prigušenje toka protiv nagiba (jezera mirna, rijeke brze)'],
    ['Erosion → Max Froude', '1,0', 'ograničenje brzine za eroziju: |v| ≤ Fr·√(g·d)'],
    ['Erosion → Thermal erosion', 'uključeno', 'odronjavanje strmog tla; Talus angle 33°, Thermal rate 1 /s'],
    ['Bedrock → Rock', 'Uniform soil layer', '1 m tla iznad stijene (Soil depth)'],
], [48 * mm, 30 * mm, PAGE_W - 78 * mm]))
story.append(Spacer(1, 4))
story += bullets([
    f'<b>C API verzija 3</b>: {C("PrsErosionParams")} ima nova polja {C("fluxDamping")}, {C("maxFroude")}, '
    f'{C("thermalEnabled")}, {C("talusAngleDeg")}, {C("thermalRate")}. Program koji koristi DLL mora se ponovo '
    'prevesti s novim headerom (provjera verzije to i traži). DLL je u forku ažuriran.',
    f'<b>CLI</b>: {C("--thermal --talus --thermal-rate --damping --froude")}.',
    f'<b>Biblioteka</b>: sve nove opcije su po defaultu 0 / isključene, pa je rezultat bit-identičan Mei-ju: '
    'golden test i sva mjerenja iz OpenMP laba ostaju važeća.',
    '<b>Testovi</b> (110): termalna erozija (ravan teren i blaga padina ostaju, stub se obruši do talusa uz očuvanje '
    'mase, stijena se ne pomjera), prigušenje (šahovski talas nestaje, a front vode niz nagib ide jednako brzo), '
    'Froude (brzina tankog sloja ≤ √(g·d), tok vode isti), i bit-identičnost omp/omp-fused za sve nove opcije. '
    'Za svaku novu barijeru provjereno je da test pada kad se ukloni.',
    f'<b>Commitovi</b>: PRS-Project {C("0b56d4c")} (termalna), {C("d2403e6")} (prigušenje), {C("bda46b9")} (Froude); '
    f'fork {C("810a4a3")} (Uniform soil), {C("54495b9")} (termalna u UI), {C("558e233")} (brazde), '
    f'{C("dc356ca")} (prigušenje), {C("81416f3")} (pjena), {C("fdfedb5")} (Froude), uz pripadne DLL commitove.',
])
story.append(P('Detalji i sve brojke: README u PRS-Projectu, sekcije "Termalna erozija", "Prigušenje talasa" i '
               '"Ograničenje brzine (Froude)"; kontrole u rendereru: docs/erosion.md u forku.', caption))

doc = SimpleDocTemplate(OUT, pagesize=A4, leftMargin=18 * mm, rightMargin=18 * mm,
                        topMargin=18 * mm, bottomMargin=16 * mm,
                        title='Popravke vode, erozije i prikaza – PRS P11', author='PRS P11 tim')
doc.build(story, onFirstPage=on_page, onLaterPages=on_page)
print('upisano:', OUT)
