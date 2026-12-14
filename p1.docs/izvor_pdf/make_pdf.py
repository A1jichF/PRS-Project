"""PDF za tim: stijena (bedrock), rijeka, DLL. Pokretanje: python make_pdf.py <izlaz.pdf>"""
import os
import sys

from reportlab.lib import colors
from reportlab.lib.enums import TA_CENTER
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
                    spaceBefore=8, spaceAfter=3, keepWithNext=1)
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
    data = [[P(c, cellb if (header and r == 0) else cell) if isinstance(c, str) else c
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


def panel_labels(labels, width):
    t = Table([[P(l, ParagraphStyle('pl', parent=small, alignment=TA_CENTER, spaceAfter=0)) for l in labels]],
              colWidths=[width / len(labels)] * len(labels))
    t.setStyle(TableStyle([('LEFTPADDING', (0, 0), (-1, -1), 1), ('RIGHTPADDING', (0, 0), (-1, -1), 1),
                           ('TOPPADDING', (0, 0), (-1, -1), 2), ('BOTTOMPADDING', (0, 0), (-1, -1), 0)]))
    return t


def on_page(canvas, doc):
    canvas.saveState()
    canvas.setFont('Arial', 7.8)
    canvas.setFillColor(MUTED)
    canvas.drawString(18 * mm, A4[1] - 11 * mm, 'PRS P11 – Shallow-water i erozija terena · stijena, rijeka, DLL i VTune')
    canvas.drawRightString(A4[0] - 18 * mm, 10 * mm, f'strana {doc.page}')
    canvas.setStrokeColor(RULE)
    canvas.setLineWidth(0.5)
    canvas.line(18 * mm, A4[1] - 12.5 * mm, A4[0] - 18 * mm, A4[1] - 12.5 * mm)
    canvas.restoreState()


s = []

# ── Naslov i sažetak ─────────────────────────────────────────────────────────
s += [
    P('PRS P11: Stijena, riječna korita, DLL i VTune profil', title),
    P('Pregled urađenog za tim · 10. novembar 2026. · repozitoriji A1jichF/PRS-Project i '
      'KerimSikalo/opengl-forward-renderer (grana feature/erosion-scene)', subtitle),
    P('Ukratko', h2),
]
s += bullets([
    '<b>Asistent je na labu tražio tri stvari:</b> (1) da teren ima kamenje koje voda ne može pomjeriti, '
    'tako da mogu postojati stalna riječna korita; (2) da simulaciju u engine isporučujemo kao DLL, a ne kroz '
    'izmjene njihovog koda, jer će kasnije spajati projekte više timova; (3) optimizaciju na osnovu mjerenja '
    'u Intel VTune Profileru.',
    '<b>Prve dvije su gotove.</b> Simulacija je sada <font name="Consolas">prs_erosion.dll</font> s C '
    'interfejsom, a u jezgru enginea nije izmijenjen nijedan fajl. Teren ima sloj stijene ispod tla: voda '
    'odnosi samo tlo, a korito od gole stijene se ne mijenja dok rijeka teče kroz njega.',
    '<b>Treća (VTune): profil i prve optimizacije su urađeni.</b> VTune je pokazao da su glavna uska grla '
    'dijeljenje (52 % ciklusa), pogrešno predviđena grananja (16–22 %) i potpuno odsustvo SIMD-a. Sekvencijalne '
    'optimizacije (faza A) su ubrzale eroziju 9–13 %, a cijelu simulaciju 4–7 %, uz bit-identične rezultate. '
    'Iskorištenost jezgara od 9 % je očekivana za kod s jednom niti (poglavlje 7).',
    '<b>88 automatskih testova prolazi</b> (prije ove faze ih je bilo 57). Kad stijena nije zadana, rezultati '
    'su bit-identični verziji od prije, što provjerava poseban test.',
])

# ── 1. Zadaci ────────────────────────────────────────────────────────────────
s += [P('1. Šta je traženo i šta je urađeno', h1)]
s += [table([
    ['Zahtjev asistenta', 'Stanje', 'Gdje'],
    ['Kamenje koje se ne može pomjeriti, korita gdje voda stalno teče', '<b>Gotovo.</b> Sloj stijene, tvrdoća '
     'stijene, scenarij „rijeka", kontrole i prikaz u engineu.', 'Poglavlja 3–5'],
    ['Projekat kao DLL umjesto izmjena enginea', '<b>Gotovo.</b> C API (verzija 2), paket u '
     + C('external/prs-erosion') + ', jezgro enginea netaknuto.', 'Poglavlje 2'],
    ['Optimizacija prema Intel VTune mjerenjima', '<b>Prvi dio gotov.</b> Profil, faza A (sekvencijalne '
     'optimizacije, 4–7 % brže) i mjerenje prije/poslije. Sljedeće: SIMD i OpenMP.', 'Poglavlje 7'],
], [55 * mm, 88 * mm, PAGE_W - 143 * mm])]
s += [Spacer(1, 4), P(
    'Jedan dio prvobitnog plana je namjerno izbačen: <b>otvoreni rub mreže</b>, kroz koji bi voda i sediment '
    'izlazili iz scene. Dogovorili smo da rubovi ostanu zatvoreni zidovi i da se voda vremenom skuplja u sceni. '
    'Rijeka zato završava u bazenu, gdje formira jezero. Nivo jezera se sam ustali kad isparavanje izjednači '
    'dotok, pa scena ne poplavi do kraja.')]

# ── 2. DLL ───────────────────────────────────────────────────────────────────
s += [P('2. Simulacija kao DLL', h1), P(
    'Ranije je engine kompajlirao naš izvorni kod (submodule), a mi smo dodali i par metoda u njihove klase '
    + C('MeshBuffer') + ' i ' + C('TerrainMeshBuilder') + '. Kad više timova mijenja iste fajlove, pri spajanju '
    'nastaju konflikti. Sada engine dobija samo gotov paket, a sve naše je u jednom DLL-u.')]
s += [P('Šta je u forku enginea', h2), table([
    ['Putanja', 'Sadržaj'],
    [C('external/prs-erosion/include/prs_erosion.h'), 'C interfejs; jedini header koji scena koristi.'],
    [C('external/prs-erosion/bin/prs_erosion.dll'), 'Simulacija. C++ runtime je statički linkovan, pa DLL zavisi '
     'samo od sistemskih DLL-ova Windowsa.'],
    [C('external/prs-erosion/lib/'), 'Import biblioteka za MinGW i ' + C('.def') + ' fajl (iz njega se može '
     'napraviti ' + C('.lib') + ' ako engine nekad bude gradio MSVC).'],
    [C('test-app/src/ErosionScene.*'), 'Naša scena, nov fajl.'],
    [C('assets/shaders/erosion_terrain.frag'), 'Siva boja za golu stijenu; njihov ' + C('terrain.frag')
     + ' uključuje neizmijenjen.'],
    [C('test-app/CMakeLists.txt') + ', ' + C('main.cpp'), 'Uvoz DLL-a i registracija scene (nekoliko linija).'],
], [80 * mm, PAGE_W - 80 * mm])]
s += [P('Zašto čisti C interfejs', h2)]
s += bullets([
    'Stanje simulacije je neprozirni handle (' + C('PrsErosion*') + '), a podaci su obični ' + C('float')
    + ' nizovi. Nema C++ klasa ni izuzetaka preko granice DLL-a, pa DLL radi bez obzira kojim kompajlerom se '
    'gradi engine.',
    'Unutrašnjost (raspored polja, kasnije OpenMP i SIMD verzije) može se mijenjati bez promjene interfejsa.',
    'Engine na startu poredi ' + C('prs_erosion_api_version()') + ' s verzijom u headeru (sada 2). Stari DLL i '
    'novi header zato ne mogu tiho raditi zajedno.',
    'DLL je tanak omotač oko iste statičke biblioteke koju koriste testovi i CLI. Testovi potvrđuju da su '
    'rezultati kroz DLL bit-identični, uključujući stijenu i scenarij rijeke.',
])
s += [P('Glavne funkcije', h2), Preformatted(
    'prs_erosion_create / destroy / reset      kreiranje, uništavanje, novi početni teren\n'
    'prs_erosion_set_params / get_params       parametri (kiša, Kc, Ks, Kd, tvrdoća stijene ...)\n'
    'prs_erosion_add_source / clear_sources    izvori vode\n'
    'prs_erosion_step                          N koraka simulacije\n'
    'prs_erosion_terrain / water / sediment    pokazivači na polja za crtanje\n'
    'prs_erosion_set_bedrock                   mapa visina stijene             (nova u verziji 2)\n'
    'prs_erosion_set_soil_depth                debljina tla po ćeliji          (nova u verziji 2)\n'
    'prs_erosion_set_uniform_soil              isti sloj tla svuda             (nova u verziji 2)\n'
    'prs_erosion_bedrock                       čitanje visine stijene          (nova u verziji 2)\n'
    'prs_erosion_setup_river                   scenarij "rijeka"               (nova u verziji 2)\n'
    'prs_erosion_get_stats                     voda, materijal, gola stijena, zapremina tla', code)]
s += [note(
    '<b>Kad promijenite kod simulacije</b>, DLL u forku se ne mijenja sam. Iz foldera PRS-Project: '
    + C('cmake --build build') + ', pa ' + C('cmake --install build --prefix ..\\opengl-forward-renderer\\external\\prs-erosion')
    + '. Zatim u forku ponovo build i commit novih fajlova, npr. ' + C('build(erosion): update prs_erosion DLL') + '.')]

# ── 3. Model stijene ─────────────────────────────────────────────────────────
s += [P('3. Kako smo riješili stijenu i sediment', h1), P(
    'Uz visinu terena ' + C('b') + ' svaka ćelija sada ima i visinu vrha stijene ' + C('r') + '. Između njih je '
    'sloj tla debljine ' + C('b − r') + '. Tlo je materijal koji voda može rastvoriti i odnijeti (sediment), a '
    'stijena je podloga koju ne može, ili može vrlo sporo. Ovo je model slojevitog terena iz literature '
    '(Beneš i Forsbach 2001; Šťava et al. 2008, gdje svaki sloj ima svoju tvrdoću), dodan na naš virtual pipe '
    'model (Mei et al. 2007).')]
s += [Preformatted(
    '        b  ── površina terena\n'
    '  ░░░░░░░░░░░  tlo, debljina b − r      → voda ga može odnijeti\n'
    '        r  ── vrh stijene\n'
    '  ▓▓▓▓▓▓▓▓▓▓▓  stijena                  → voda je ne može pomjeriti (ili sporo)', code)]
s += [P('Izmjena kernela erozije', h2), P(
    'Kapacitet nošenja ' + C('C') + ' se računa kao i prije. Kad je ' + C('C > s') + ' (voda može nositi više '
    'nego što nosi), erozija „želi" odnijeti ' + C('Δ = Ks·dt·(C − s)') + '. Novo je samo to što se ta količina '
    'prvo uzima iz tla, a ostatak iz stijene, pomnožen tvrdoćom:')]
s += [Preformatted(
    'tlo = b − r\n'
    'ako je Δ < tlo:   b −= Δ;  s += Δ                          (ima dovoljno tla, kao prije)\n'
    'inače:            izStijene = (Δ − tlo) · rockErodibility\n'
    '                  r −= izStijene;  b = r;  s += tlo + izStijene', code)]
s += bullets([
    '<b>Tvrdoća ' + C('rockErodibility') + '</b> je između 0 i 1. Zadano je 0: stijena se uopšte ne erodira. '
    'Vrijednost 0,05 znači 20 puta sporije od tla, pa rijeka polako usijeca kanjon. 1 znači isto kao tlo.',
    '<b>Depozicija ne dira stijenu.</b> Nataloženi sediment je novo tlo iznad stijene i voda ga kasnije opet '
    'može odnijeti, ali samo do stijene.',
    '<b>Uvijek vrijedi ' + C('b ≥ r') + '.</b> Kad tlo nestane, teren se postavlja tačno na stijenu, a ne '
    'ispod nje. Ako je stijena greškom zadana iznad površine, računa se od površine, pa se teren nikad ne diže '
    'sam od sebe.',
    '<b>Ukupni materijal (teren + sediment) se i dalje čuva</b> do greške zaokruživanja (oko 10<super>−7</super>).',
    '<b>Paralelizacija nije otežana.</b> Ćelija čita i piše samo vlastito ' + C('r') + ', pa nema novih '
    'zavisnosti između ćelija.',
])
s += [P('Tri detalja implementacije', h2)]
s += bullets([
    '<b>„Nema stijene" je najmanji konačni float</b> (' + C('kNoBedrock') + '), a ne −∞. Debljina tla je tada '
    'praktično neograničena, a polje ostaje konačno, pa provjere NaN/∞ i kasnije SIMD s '
    + C('-ffinite-math-only') + ' rade bez izuzetaka.',
    '<b>Bez stijene rezultat je bit-identičan.</b> Prije bilo kakve izmjene snimljeni su kontrolni zbirovi '
    '(FNV-1a) polja ' + C('b') + ', ' + C('d') + ' i ' + C('s') + ' poslije 300 koraka, za oba transporta '
    'sedimenta. Test ' + C('test_golden.cpp') + ' pada ako se ijedan bit promijeni; zbirovi su isti u Release '
    'i Debug buildu.',
    '<b>4K aliasing.</b> Novo polje bi zauzelo isti pomak unutar memorijske stranice kao pomoćni bafer terena, a '
    'baš ta dva niza se koriste zajedno u kernelu erozije. To je ista greška koja je ranije činila mjerenja '
    'nepouzdanim. Pomoćni baferi su zato pomjereni (slotovi 10–12). Novi test to provjerava; s privremeno '
    'vraćenim starim rasporedom pada.',
])

# ── 4. Zadavanje stijene ─────────────────────────────────────────────────────
s += [P('4. Kako se zadaje gdje je stijena', h1), P(
    'Stijena se zadaje poslije terena (' + C('p1.include/erosion/Bedrock.h') + '). Sve funkcije garantuju '
    + C('r ≤ b') + ', a NaN ili beskonačna vrijednost znači „ovdje nema stijene".')]
s += [table([
    ['Način', 'Funkcija / CLI', 'Primjena'],
    ['Isti sloj tla svuda', C('setBedrockUniformSoil') + '<br/>' + C('--soil-depth D'), 'Stijena prati teren. '
     'Kiša spere tlo s padina u doline, padine ostaju gole.'],
    ['Debljina tla po ćeliji', C('setBedrockFromSoilDepth'), 'U engineu: prema maski stijene iz njihovog '
     'generatora terena (gdje oni crtaju stijenu, tla nema).'],
    ['Stijena do zadane visine', C('setBedrockLevel') + '<br/>' + C('--rock-level L'), 'Sve ispod visine L je '
     'gola stijena, iznad je tlo.'],
    ['Proizvoljna mapa', C('setBedrockHeights') + '<br/>' + C('--bedrock file.pgm'), 'Bilo koja heightmapa, '
     'npr. nacrtana ili iz drugog alata.'],
], [38 * mm, 50 * mm, PAGE_W - 88 * mm])]
s += [Spacer(1, 6), KeepTogether([
    img('fig_fbm.jpg', PAGE_W * 0.78),
    panel_labels(['početni fBm teren', 'poslije kiše: gola stijena (sivo),<br/>tlo (smeđe), voda (plavo)',
                  'promjena terena'], PAGE_W * 0.78),
    P('<b>Slika 1.</b> fBm teren 256², 0,5 tla svuda iznad stijene, kiša 0,02, 3000 koraka. Tlo je sprano s '
      'padina (64 % ćelija postaje gola stijena) i nataloženo u dolinama i jezerima (plavo na desnoj slici, do '
      '+10,7). Nijedna ćelija nije spuštena više od 0,5, tj. ispod stijene. Skala promjene je ista kao na slici '
      '2: crveno = erozija, plavo = taloženje, bijelo = bez promjene, puna boja = ±4.', caption),
])]

# ── 5. Rijeka ────────────────────────────────────────────────────────────────
s += [P('5. Scenarij „rijeka"', h1), P(
    'Za demonstraciju korita napravljen je poseban scenarij (' + C('setupRiverValley') + ', u CLI-ju '
    + C('--scenario river') + ', u engineu dugme <b>River scenario</b>). Dolina pada prema dnu mreže, a kroz nju '
    'vijuga korito čije su dno i obale gola stijena. Na vrhu korita je izvor vode, na dnu bazen. Izvan korita je '
    'sloj tla (zadano 1,5). Širina korita je ista i u krivinama (udaljenost se mjeri okomito na korito).')]
s += [KeepTogether([
    img('fig_river.jpg', PAGE_W),
    panel_labels(['početni teren', 'korito od stijene (sivo), tlo (smeđe),<br/>voda poslije 10 000 koraka',
                  'promjena terena: <b>sa stijenom</b>', 'promjena terena: <b>bez stijene</b>'], PAGE_W),
    img('fig_legend.jpg', PAGE_W * 0.32),
    P('<b>Slika 2.</b> Rijeka na 256², 10 000 koraka (200 s simuliranog vremena), ista skala promjene za obje '
      'varijante: crveno = erozija, plavo = taloženje, puna boja = ±4. Sa stijenom se korito ne mijenja; tlo je '
      'odneseno samo uz vanjsku obalu jedne krivine, gdje se voda prelijeva, i na ušću u bazen. Bez stijene se '
      'ista rijeka usijeca duž cijelog toka.', caption),
])]
s += [table([
    ['256², 10 000 koraka', 'Promjena u koritu', 'Najdublja erozija', 'Odneseni materijal', 'Najdublja voda'],
    ['sa stijenom', '<b>tačno 0</b>', '−1,5 (cijeli sloj tla, izvan korita)', '1,1·10<super>3</super>', '2,8'],
    ['bez stijene (' + C('--no-bedrock') + ')', 'usijecanje', '<b>−11,8</b>', '1,1·10<super>4</super>', '9,8'],
], [38 * mm, 28 * mm, 50 * mm, 30 * mm, PAGE_W - 146 * mm])]
s += [Spacer(1, 5), P(
    'Ukupni materijal je u oba slučaja očuvan (relativna promjena ispod 3·10<super>−7</super>). Bez stijene je '
    'voda duboka i do 9,8, jer teče kroz usječeni kanal; sa stijenom ostaje plitka (2,8), jer korito ostaje '
    'kakvo je nacrtano.')]

# ── 6. Engine ────────────────────────────────────────────────────────────────
s += [P('6. U 3D prikazu', h1), P(
    'Scena „Erosion (PRS)" je zadnja u listi scena: tipka <b>6</b> (ili <b>7</b> ako imate Bistro assete; tačan '
    'broj se ispiše u konzoli). Kontrole su u lijevom panelu, tab <b>Terr</b>. Kamera: WASD i miš, '
    '<b>TAB</b> oslobađa miš za panel.')]
s += [table([
    ['Kontrola (sekcija Bedrock)', 'Šta radi'],
    ['Rock', '<i>None</i> (nema stijene), <i>Uniform soil layer</i> (isti sloj tla svuda) ili <i>Generator rock '
     'mask</i> (gola stijena gdje njihov generator crta stijenu). Restartuje simulaciju.'],
    ['Soil depth', 'Debljina tla iznad stijene. Restartuje simulaciju.'],
    ['Rock erodibility', 'Tvrdoća stijene: 0 = ne erodira se, 0,05 = 20× sporije od tla, 1 = kao tlo. Mijenja se '
     'uživo.'],
    ['Highlight bare rock', 'Gola stijena se crta sivo.'],
    ['River scenario / Back to terrain', 'Prelaz na dolinu s koritom i nazad. Ulaskom u scenarij kiša se gasi, '
     'da korito ostane pregledno; izlaskom se vraća.'],
    ['River source', 'Jačina izvora rijeke (samo u scenariju rijeke).'],
    ['Stats', 'Dodani su udio gole stijene i zapremina tla.'],
], [50 * mm, PAGE_W - 50 * mm])]
s += [Spacer(1, 6), KeepTogether([
    img('shot_ui.jpg', PAGE_W * 0.84),
    P('<b>Slika 3.</b> Scenarij rijeke u engineu: lijevo panel Terr s novom sekcijom Bedrock i statistikom, desno '
      'rijeka koja teče sivim koritom prema bazenu. Na ovoj slici je bila uključena i slaba kiša (0,005), pa je '
      'tlo sprano i sa strana doline (sive pruge, 18 % gole stijene u Stats); vidi ograničenje u poglavlju 10.', caption),
])]
s += [KeepTogether([
    Table([[img('shot_river.jpg', PAGE_W * 0.42 - 3), img('shot_soil.jpg', PAGE_W * 0.42 - 3)]],
          colWidths=[PAGE_W * 0.42, PAGE_W * 0.42],
          style=[('LEFTPADDING', (0, 0), (-1, -1), 0), ('RIGHTPADDING', (0, 0), (-1, -1), 0)]),
    P('<b>Slika 4.</b> Lijevo: rijeka bez kiše, korito od gole stijene. Desno: generisani teren s 0,3 tla i kišom; '
      'padine su postale gola stijena (sivo), a voda se skuplja u dolinama.', caption),
])]
s += [P('Kako je riješena boja stijene', h2), P(
    'Njihov terrain shader boju računa samo iz visine i nagiba, pa zona materijala ne utiče na boju. Zato je '
    'dodan ' + C('erosion_terrain.frag') + ': on uključuje njihov ' + C('terrain.frag') + ' neizmijenjen '
    '(preimenuje mu ' + C('main') + '), a poslije posivi golu stijenu, zadržavajući njihovo osvjetljenje i sjene. '
    'Maska gole stijene ide kroz postojeći vertex atribut ' + C('rockSuitability') + ', koji njihov shader '
    'koristi samo u debug prikazu. Ako se njihov shader promijeni, naša scena to automatski preuzima. Ako se '
    'wrapper ne kompajlira, scena koristi njihov shader bez sive boje.')]

# ── 7. VTune ─────────────────────────────────────────────────────────────────
s += [P('7. VTune profil sekvencijalne verzije', h1), P(
    'Mjereno 10. novembra 2026. na commitu ' + C('525fafa') + ', prije bilo kakve optimizacije: ovo je stanje '
    '„prije" s kojim se porede sve kasnije izmjene. Detalji, sve tabele i napomene su u '
    + C('p1.docs/lab2_stijena_DLL_VTune/VTune_sekvencijalna.md') + ', a izvještaji u ' + C('p1.vtune/reports/') + '.')]
s += [table([
    ['Postavka', ''],
    ['Alat', 'Intel VTune Profiler 2026.6, skripta ' + C('p1.bench/vtune.ps1')],
    ['Računar', 'i7-1355U: 2 P-jezgra (HT) + 8 E-jezgara = 10 jezgara / 12 niti; max. propusnost RAM-a 24 GB/s'],
    ['Build', 'GCC 16.2, ' + C('-O3') + ' kao Release, plus simboli (' + C('-g') + '); VTune čita MinGW simbole, '
     'Clang nije trebao'],
    ['Izvršavanje', 'vezano za CPU 0 (P-jezgro), punjač, power mode Best performance, ~4,9 GHz'],
    ['Analize', 'Hotspots (256², 512², 2048², 512² sa stijenom), Microarchitecture Exploration (512², 2048²), '
     'Memory Access (2048²). Hardverske analize traže sampling drajver i PowerShell kao Administrator.'],
], [28 * mm, PAGE_W - 28 * mm], header=False)]

s += [P('Iskorištenost jezgara: 9,1 % je očekivano', h2), KeepTogether([
    img('shot_vtune_util.jpg', PAGE_W * 0.86),
    P('<b>Slika 5.</b> VTune, Microarchitecture Exploration na 512²: Effective Physical Core Utilization 9,1 % '
      '(0,913 od 10 jezgara).', caption),
])]
s += [P(
    'Program je sekvencijalan: jedna nit, namjerno vezana za jedno jezgro. Gornja granica je zato 1 od 10 jezgara, '
    'tj. 10 %, a izmjereno je 0,913, pa to jedno jezgro radi skoro punim kapacitetom. Cilj od oko 80 % odnosi se na '
    'paralelnu (OpenMP) verziju. Sekvencijalne optimizacije ovaj broj ne mijenjaju, jer ubrzavaju rad tog jednog '
    'jezgra, a ne broj jezgara koja rade.')]

s += [P('Top-down: gdje procesor gubi vrijeme', h2), table([
    ['Kategorija (udio pipeline slotova)', '512²', '2048²', 'Značenje'],
    ['Retiring', '51,4 %', '53,8 %', 'koristan rad'],
    ['Front-End Bound', '4,3 %', '2,2 %', 'učitavanje instrukcija; nije problem'],
    ['<b>Bad Speculation</b>', '<b>16,3 %</b>', '10,6 %', 'pogrešno predviđena grananja'],
    ['<b>Back-End Bound</b>', '<b>28,1 %</b>', '<b>33,4 %</b>', 'procesor čeka:'],
    ['&nbsp;&nbsp;&nbsp;Memory Bound', '3,2 %', '5,8 %', 'čekanje na memoriju'],
    ['&nbsp;&nbsp;&nbsp;<b>Core Bound</b>', '<b>24,8 %</b>', '<b>27,6 %</b>', 'čekanje na računske jedinice'],
    ['<b>FP Divider</b> (udio ciklusa)', '<b>52,4 %</b>', '39,6 %', 'jedinica za dijeljenje zauzeta'],
    ['<b>FP Vector</b> (udio operacija)', '<b>0,2 %</b>', '0,3 %', 'SIMD se praktično ne koristi'],
], [52 * mm, 20 * mm, 20 * mm, PAGE_W - 92 * mm])]

s += [P('Po funkcijama (512²)', h2), table([
    ['Funkcija', 'Udio vremena', 'Bad Speculation', 'Core Bound', 'od toga dijeljenje'],
    [C('erodeDeposit') + ' (+ 2× ' + C('sqrt') + ')', '33,3 % + 8,3 %', '<b>29,1 %</b>', '29,0 %', '<b>88,4 %</b>'],
    [C('transportSedimentFlux'), '20,0 %', '4,3 %', '22,8 %', '23,2 %'],
    [C('computeFlux'), '18,4 %', '0,0 %', '26,7 %', '38,1 %'],
    [C('updateWaterAndVelocity'), '14,4 %', '0,0 %', '28,0 %', '44,6 %'],
    [C('std::sqrt') + ' (dio erozije)', '(8,3 %)', '<b>80,1 %</b>', '2,5 %', '31,6 %'],
], [58 * mm, 30 * mm, 28 * mm, 24 * mm, PAGE_W - 140 * mm])]
s += [Spacer(1, 4), P(
    'Erozija s korijenima je najskuplja faza (oko 42 % vremena na 512², 39 % + 8,5 % sa stijenom). Po ćeliji i koraku '
    'simulacija radi 5 dijeljenja i 2 korijena: po jedno dijeljenje u ' + C('computeFlux') + ' (faktor K), '
    + C('updateWaterAndVelocity') + ' (brzina) i ' + C('transportSedimentFlux') + ' (udio sedimenta), a u '
    + C('erodeDeposit') + ' dva dijeljenja i oba korijena. Jedno od ta dva dijeljenja (' + C('invX') + ') daje u '
    'unutrašnjosti mreže uvijek isti rezultat. Najskuplje linije koda su upravo one koje čekaju rezultat dijeljenja '
    '(npr. ' + C('r_ *= K;') + ' 4,2 %) i grana erozija/depozicija.')]

s += [P('Memorija na 2048²', h2), P(
    'Simulacija drži 13 nizova po ćeliji. Na 512² je to oko 13 MB, otprilike koliko L3 keš (12 MB), pa memorija nije '
    'problem. Na 2048² je to oko 208 MB i svaki korak čita sve iz RAM-a: <b>jedno jezgro već troši u prosjeku '
    '13,4 GB/s od maksimalnih 24 GB/s</b> (najviše izmjereno 19,1 GB/s). Za OpenMP to znači da će na 2048² više '
    'niti brzo zasititi memoriju, pa ubrzanje tamo neće biti linearno. To je ograničenje hardvera, ne greška; '
    'smanjuje ga samo manje prolazaka kroz memoriju (spajanje kernela).')]

s += [P('T<sub>seq</sub> poslije uvođenja stijene', h2), table([
    ['N', 'ms/korak prije', 'ms/korak sada', 'Promjena', 'Erozija prije → sada', 'Rasipanje'],
    ['256²', '0,939', '0,953', '+1,5 %', '0,441 → 0,451', '2,6 %'],
    ['512²', '3,538', '3,435', '−2,9 %', '1,433 → 1,425', '5,0 %'],
    ['1024²', '12,87', '12,59', '−2,2 %', '3,36 → 3,52', '13,3 %'],
    ['2048²', '54,28', '53,54', '−1,4 %', '13,14 → 13,74', '27,1 %'],
], [18 * mm, 28 * mm, 28 * mm, 22 * mm, 38 * mm, PAGE_W - 134 * mm])]
s += [Spacer(1, 4), P(
    'Isti uslovi kao prvo mjerenje (CPU 0, punjač, Best performance, medijan 5 ponavljanja). Stijena košta 0–5 % u '
    'eroziji, a ukupno vrijeme je u granicama šuma. Ovo je baseline prije faze A ('
    + C('p1.bench/results/seq_v2.csv') + '); poslije faze A baseline je ' + C('seq_v3.csv') + ' (ispod). Rasipanje na 1024² i 2048² je veće zbog po jednog sporog ponavljanja; '
    'medijan to ne pomjera, ali za konačne brojke u izvještaju mjerenje treba ponoviti. Vremena iz VTune runova '
    'nisu T<sub>seq</sub>, jer hardversko uzorkovanje usporava program.')]

s += [P('Zaključci i plan optimizacije', h2), table([
    ['Faza', 'Šta', 'Rješava', 'Procjena'],
    ['<b>A</b> (urađeno)', C('-fno-math-errno') + '; dijeljenja koja su uvijek ista izvan petlje; erozija/'
     'depozicija bez ' + C('if'), 'dijeljenje, grananje, priprema za SIMD', 'procjena 10–20 %, izmjereno 4–7 %; '
     'izbor bez ' + C('if') + ' odbačen'],
    ['B', 'SIMD (AVX2), 8 brojeva odjednom', 'FP Vector 0,2 %; dijeljenje i korijen 8 odjednom',
     'najveći dobitak na jednom jezgru'],
    ['C', 'OpenMP', 'iskorištenost 9 % → cilj ~80 %; paziti na P/E jezgra i memoriju na 2048²', ''],
    ['D', 'spajanje kernela', 'propusnost RAM-a na 2048²', 'samo ako OpenMP pokaže potrebu'],
], [24 * mm, 56 * mm, 52 * mm, PAGE_W - 132 * mm])]
s += [Spacer(1, 4), P(
    'Poslije svake faze: novi T<sub>seq</sub> (' + C('bench_seq.ps1') + ') i ponovo ' + C('vtune.ps1 -Analysis uarch')
    + ' i ' + C('hotspots') + ' na 512², pa poređenje s prethodnim stanjem. Runovi iznad su mjereni sa suhim fBm '
    'terenom i kišom; od faze A VTune koristi isti scenarij kao T<sub>seq</sub> (sloj vode 1 m + kiša).', small)]

s += [P('Faza A: šta je urađeno i šta je izmjereno', h2), P(
    'Svaka izmjena je provjerena testom kontrolnih zbirova (rezultati bit-identični, svih 88 testova prolazi) i '
    'izmjerena naizmjeničnim poređenjem starog i novog builda (A/B, CPU 0, punjač, Best performance). Zadržane su '
    'samo izmjene koje pomažu na svim veličinama mreže.')]
s += [table([
    ['Izmjena', 'Ideja iz profila', 'Ishod (A/B)', 'Zadržano'],
    [C('-fno-math-errno'), C('sqrt') + ' s granom za ' + C('errno'), C('sqrt') + ' je jedna instrukcija; erozija '
     '~3 % brža', '<b>da</b>'],
    [C('invX') + '/' + C('invY') + ' jednom, ne u svakoj ćeliji', 'dijeljenje čiji je rezultat uvijek isti',
     'erozija još ~7 % brža', '<b>da</b>'],
    ['erozija/depozicija bez grananja', '29 % Bad Speculation u eroziji', '<b>erozija 1,9× sporija</b>: rad obje '
     'grane i prebacivanje float/integer registara koštaju više od promašaja', 'ne (ostaje za SIMD)'],
    [C('computeFlux') + ': dijeli samo kad je K < 1', 'dijeljenje u svakoj ćeliji', '2048²: −15 %, ali '
     '<b>512²: +16 %</b> (novi uslov se često promaši)', 'ne'],
], [44 * mm, 38 * mm, 70 * mm, PAGE_W - 152 * mm])]

s += [Spacer(1, 6), table([
    ['512², isti scenarij, ista sesija', 'prije', 'poslije', 'promjena'],
    ['ukupno ms/korak (Hotspots run)', '4,183', '3,940', '<b>−5,8 %</b>'],
    ['ukupno ms/korak (Microarchitecture run)', '4,471', '4,143', '<b>−7,3 %</b>'],
    ['erozija ms/korak (Microarchitecture run)', '2,132', '1,910', '−10,4 %'],
    ['ciklusa (clockticks)', '59,4·10<super>9</super>', '55,7·10<super>9</super>', '−6,3 %'],
    ['instrukcija', '174,7·10<super>9</super>', '170,4·10<super>9</super>', '−2,4 %'],
    ['trajanje runa (Elapsed Time)', '13,56 s', '12,56 s', '−7,4 %'],
    ['iskorištenost jezgara', '9,3 %', '9,2 %', 'očekivano isto'],
    ['Core Bound', '24,4 %', '20,6 %', ''],
    ['FP Divider (udio ciklusa)', '54,5 %', '49,6 %', ''],
    ['Bad Speculation', '22,1 %', '22,5 %', 'grana erozija/depozicija ostaje'],
    [C('erodeDeposit') + ': ciklusa / Core Bound', '21,7·10<super>9</super> / 30,3 %',
     '18,0·10<super>9</super> / 18,1 %', '−17 % ciklusa'],
], [66 * mm, 34 * mm, 34 * mm, PAGE_W - 134 * mm])]
s += [Spacer(1, 4), P(
    'Vremena su iz tajmera samog programa; pod VTune-om je program sporiji nego u T<sub>seq</sub>. VTune udjeli po '
    'funkcijama se između dva različita builda ne mogu direktno porediti (npr. transport +50 % u Hotspots, a '
    'tajmer programa pokazuje −5 %), pa su mjerodavni tajmeri faza i ukupni brojači.', small)]

s += [KeepTogether([
    img('shot_vtune_util_fazaA.jpg', PAGE_W * 0.80),
    P('<b>Slika 6.</b> VTune poslije faze A (Microarchitecture Exploration, 512²): Effective Physical Core '
      'Utilization 9,2 % (0,917 od 10); prije 9,3 %, frekvencija 4,75 GHz u oba runa. Broj se ne mijenja, kao što je '
      'očekivano: sekvencijalna optimizacija ubrzava jedno jezgro (run 7,4 % kraći), a više jezgara uključuje tek '
      'OpenMP.', caption),
])]

s += [P('T<sub>seq</sub> poslije faze A', h2), table([
    ['N', 'ukupno ms/korak', 'erozija ms/korak', 'fluks + voda + transport (kod nepromijenjen)'],
    ['256²', '0,953 → 0,896 (<b>−6,0 %</b>)', '0,451 → 0,401 (−10,9 %)', '0,494 → 0,485'],
    ['512²', '3,435 → 3,395 (−1,2 %)', '1,425 → 1,299 (−8,8 %)', '1,963 → 2,061'],
    ['1024²', '12,59 → 12,65 (+0,5 %)', '3,52 → 3,05 (−13,4 %)', '8,65 → 9,16'],
    ['2048²', '53,54 → 53,62 (+0,1 %)', '13,74 → 12,01 (−12,6 %)', '32,34 → 33,83'],
], [18 * mm, 44 * mm, 44 * mm, PAGE_W - 106 * mm])]
s += [Spacer(1, 4), P(
    'Erozija je dosljedno 9–13 % brža. Na 1024² i 2048² se ukupni dobitak ne vidi, jer su faze čiji se kod nije '
    'mijenjao bile 2–8 % sporije nego u sesiji ' + C('seq_v2') + '. Njihov strojni kod je identičan prije i poslije '
    '(provjereno disasemblerom), pa je to varijacija između dvije sesije mjerenja, a ne posljedica izmjene. '
    'Poređenja u istoj sesiji pokazuju <b>ukupno 4–7 % brže</b>. Novi baseline za speedupove je '
    + C('p1.bench/results/seq_v3.csv') + '; za konačne brojke u izvještaju T<sub>seq</sub> treba izmjeriti u istoj '
    'sesiji kao paralelne verzije.')]
s += [note(
    '<b>Ispravka ranijeg tumačenja.</b> ' + C('std::sqrt') + ' je u profilu imao 80 % Bad Speculation, što smo '
    'pripisali grani za ' + C('errno') + '. Poslije ' + C('-fno-math-errno') + ' te grane nema, a VTune i dalje '
    'pokazuje 62 %. Dakle većina je bila pogrešno pripisana: kazna za promašenu granu erozija/depozicija pada na '
    'instrukcije neposredno prije nje, a to su korijeni. <b>Pouka:</b> profil pokazuje gdje je problem, ali tek '
    'mjerenje kaže koja popravka pomaže. Dvije od četiri izmjene koje je profil opravdavao su bile sporije ili '
    'nekonzistentne.')]

# ── Testovi, commitovi, otvoreno ─────────────────────────────────────────────
s += [P('8. Testovi', h1), table([
    ['Grupa', 'Broj', 'Šta provjerava'],
    ['Regresija (' + C('test_golden.cpp') + ')', '2', 'Bez stijene rezultat bit-identičan verziji od prije '
     '(kontrolni zbirovi b, d, s).'],
    ['Stijena (' + C('test_bedrock.cpp') + ')', '22', 'Zadana vrijednost, pomaci u memoriji (4K aliasing), gola '
     'stijena, tanko i duboko tlo, tvrdoća, talog na stijeni pa ponovno odnošenje, ' + C('b ≥ r')
     + ' kroz cijelu simulaciju, očuvanje materijala, sve funkcije za zadavanje stijene.'],
    ['Rijeka (' + C('test_river.cpp') + ')', '4', 'Korito je gola stijena, dno pada nizvodno, korito se ne '
     'produbljuje dok rijeka teče, a bez stijene se usijeca (dokaz da test nije prazan).'],
    ['DLL (' + C('test_capi.cpp') + ')', '9', 'Sve kroz pravi DLL: bit-identično statičkoj biblioteci (i sa '
     'stijenom i rijekom), promjena parametara, reset, neispravan ulaz.'],
    ['Ranije faze', '51', 'Voda, erozija, transport, isparavanje, Grid, PGM, dijagnostika.'],
    ['<b>Ukupno</b>', '<b>88</b>', 'Svi prolaze u Release i Debug buildu.'],
], [44 * mm, 14 * mm, PAGE_W - 58 * mm])]

s += [P('9. Commitovi', h1), table([
    ['Repozitorij', 'Commit', 'Sadržaj'],
    ['PRS-Project', C('0c710d6'), 'DLL s C interfejsom (verzija 1)'],
    ['', C('6f09b76'), 'Test regresije: kontrolni zbirovi'],
    ['', C('2f64458'), 'Stijena 1: polje ' + C('Grid::r') + ', pomjereni pomoćni baferi'],
    ['', C('ea86777'), 'Stijena 2: kernel erozije, tvrdoća stijene'],
    ['', C('a9e39bd'), 'Stijena 3: zadavanje stijene, statistika tla'],
    ['', C('9999cb6'), 'Stijena 5–6: scenarij rijeke, opcije u CLI-ju'],
    ['', C('de6fb39'), 'Stijena 7: C API verzija 2'],
    ['', C('dc38bd7'), 'README: kontrole za stijenu u 3D prikazu'],
    ['', C('525fafa'), 'Skripta za profilisanje u VTune-u (' + C('p1.bench/vtune.ps1') + ')'],
    ['', C('f384d23'), 'VTune profil sekvencijalne verzije, ovaj PDF'],
    ['', C('53847c5'), 'Faza A: sekvencijalne optimizacije'],
    ['Fork enginea', C('e6c5dd2') + ', ' + C('83fb66d'), 'Prelazak na DLL, vraćene izmjene jezgra enginea, dokumentacija'],
    ['', C('73e560f'), 'Kontrole za stijenu, scenarij rijeke, siva gola stijena, paket DLL-a'],
    ['', C('2643fa6'), 'Dokumentacija (' + C('docs/erosion.md') + ')'],
], [30 * mm, 36 * mm, PAGE_W - 66 * mm])]
s += [Spacer(1, 4), P(
    'Napomena: u commitu ' + C('e6c5dd2') + ' su fajlovi DLL-a greškom ostali nepraćeni (u gitu je ostao stari '
    'link na submodule), pa bi svjež klon imao prazan ' + C('external/prs-erosion') + '. Ispravljeno je u '
    + C('73e560f') + '.', small)]

s += [P('10. Kako pokrenuti', h1), P('Simulacija iz komandne linije (folder PRS-Project):')]
s += [Preformatted(
    'build\\erosion_cli --scenario river --steps 10000 --diff-out diff.pgm\n'
    'build\\erosion_cli --scenario river --steps 10000 --diff-out diff.pgm --no-bedrock\n'
    'build\\erosion_cli --size 256 --rain 0.02 --steps 3000 --soil-depth 0.5 --soil-out soil.pgm\n'
    'build\\erosion_cli --help', code)]
s += [P('3D prikaz (folder opengl-forward-renderer; ' + C('C:\\msys64\\ucrt64\\bin') + ' mora biti na PATH-u):')]
s += [Preformatted(
    'cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release     (samo prvi put)\n'
    'cmake --build build --parallel\n'
    'cd build\\test-app\n'
    '.\\TestApp.exe                       → tipka 6 (ili 7), tab Terr, sekcija Bedrock', code)]

s += [P('11. Šta je otvoreno', h1)]
s += bullets([
    '<b>SIMD (faza B), pa OpenMP (faza C).</b> SIMD je sada najveći preostali dobitak na jednom jezgru: dijeljenje, '
    'korijen i izbor bez skoka za 8 ćelija odjednom. OpenMP diže iskorištenost jezgara s 9 % prema cilju od ~80 %.',
    '<b>Pitanja za asistenta:</b> da li „određena visina bude kamenje" znači stijenu ispod neke visine ili gole '
    'vrhove (podržano je oboje), i da li mu odgovara oblik integracije: DLL sa simulacijom, a mala scena u '
    'engineu.',
    '<b>Poznato ograničenje:</b> s kišom u scenariju rijeke voda sa strana doline poplavi korito, a tlo se skida u '
    'prugastom uzorku. To je artefakt tankog sloja vode na strmini (opisan u README-ju kod ' + C('Kdmax') + '), '
    'zato dugme River scenario gasi kišu.',
    '<b>Opciono:</b> njihovi modeli kamenja i vegetacije u našoj sceni, s visinom koja prati teren. Fizičko '
    'pomjeranje modela (voda kotrlja kamenje) ne planiramo: to je druga vrsta simulacije i ne doprinosi '
    'paralelizaciji.',
])

doc = SimpleDocTemplate(OUT, pagesize=A4, leftMargin=18 * mm, rightMargin=18 * mm,
                        topMargin=17 * mm, bottomMargin=16 * mm,
                        title='PRS P11: Stijena, riječna korita, DLL i VTune profil',
                        author='PRS P11 tim', subject='Pregled urađenog: stijena, rijeka, DLL, VTune profil')
doc.build(s, onFirstPage=on_page, onLaterPages=on_page)
print('ok', OUT)
