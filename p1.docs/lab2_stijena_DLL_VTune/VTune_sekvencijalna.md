# VTune profil sekvencijalne verzije (prije optimizacije)

Mjerenje urađeno 10. novembra 2026. na commitu `525fafa` (sekvencijalna verzija sa stijenom), prije bilo kakve optimizacije na osnovu profila. Ovo je stanje **„prije"**: sve kasnije izmjene (faza A, SIMD, OpenMP) porede se s ovim brojkama.

Izvještaji su u [p1.vtune/reports/](../../p1.vtune/reports/) (sažeci, vrijeme po funkcijama i linijama, uslovi mjerenja u `info.txt` svakog foldera). Sirovi VTune rezultati za GUI nisu u gitu (`p1.vtune/results/`, ~70 MB po analizi).

## 1. Postavka mjerenja

| | |
|---|---|
| Alat | Intel VTune Profiler 2026.6, skripta [p1.bench/vtune.ps1](../../p1.bench/vtune.ps1) |
| Računar | Intel Core i7-1355U (Raptor Lake: 2 P-jezgra s HT + 8 E-jezgara = 10 jezgara / 12 niti), max. DRAM propusnost 24 GB/s |
| Build | `build-vtune`: GCC 16.2 (MSYS2 UCRT64), `-O3` kao Release, plus `-g -fno-omit-frame-pointer` za simbole |
| Izvršavanje | `erosion_cli` vezan za CPU 0 (P-jezgro), na punjaču, Windows power mode *Best performance*; prosječna frekvencija tokom mjerenja 4,9 GHz |
| Scenarij `rain` | fBm teren, kiša 0,02, sve faze uključene (transport *flux*), bez stijene; 256² × 10 000, 512² × 3000, 2048² × 200 koraka (~10–12 s po runu) |
| Scenarij `bedrock` | isto, plus 0,5 tla iznad stijene (`--soil-depth 0.5`) |
| Hardversko uzorkovanje | `uarch` i `memory` traže Intel sampling drajver (`amplxe-sepreg.exe -i`) i PowerShell **kao Administrator**; radi i uz uključen Windows *Memory integrity* |

| Analiza | Šta pokazuje | Runovi |
|---|---|---|
| Hotspots (softversko uzorkovanje) | gdje se troši vrijeme: funkcije i linije koda | rain 256², 512², 2048²; bedrock 512² |
| Microarchitecture Exploration | zašto je kod spor: top-down podjela (Retiring, Front-End, Bad Speculation, Back-End) | rain 512², 2048² |
| Memory Access | propusnost i čekanje na memoriju | rain 2048² |

## 2. Iskorištenost jezgara: 9,1 %

![VTune: Effective Physical Core Utilization](img/vtune_iskoristenost_jezgara_seq.png)

**Effective Physical Core Utilization: 9,1 % (0,913 od 10)** na 512², 9,2 % na 2048². Ovo je očekivano i ispravno: verzija je sekvencijalna, jedna nit je vezana za jedno jezgro, pa je gornja granica 1 od 10 jezgara (10 %). To jedno jezgro radi skoro punim kapacitetom.

Cilj od oko 80 % odnosi se na paralelnu (OpenMP) verziju. Sekvencijalne optimizacije ovaj broj ne mijenjaju: one ubrzavaju rad na tom jednom jezgru.

## 3. Top-down: gdje procesor gubi vrijeme

Udio „pipeline slotova" (svaki ciklus procesor može započeti 6 mikro-operacija; top-down kaže šta se dešava s tim mjestima). P-jezgro, cijeli program.

| Kategorija | 512² | 2048² | Značenje |
|---|---|---|---|
| **Retiring** | 51,4 % | 53,8 % | koristan rad |
| Front-End Bound | 4,3 % | 2,2 % | učitavanje instrukcija; nije problem |
| **Bad Speculation** | **16,3 %** | 10,6 % | pogrešno predviđeno grananje (Branch Mispredict 18,2 % na 512²) |
| **Back-End Bound** | **28,1 %** | **33,4 %** | procesor čeka |
| &nbsp;&nbsp;Memory Bound | 3,2 % | 5,8 % | čekanje na memoriju |
| &nbsp;&nbsp;**Core Bound** | **24,8 %** | **27,6 %** | čekanje na računske jedinice |
| CPI (ciklusa po instrukciji) | 0,320 | 0,285 | |

Detalji koji objašnjavaju Core Bound i Retiring:

| Metrika | 512² | 2048² | Šta znači |
|---|---|---|---|
| **FP Divider** | **52,4 % ciklusa** | 39,6 % ciklusa | jedinica za dijeljenje je zauzeta u polovini ciklusa |
| FP Scalar | 51,3 % uOps | 52,1 % uOps | sav račun je skalaran (jedan broj po instrukciji) |
| **FP Vector** | **0,2 % uOps** | 0,3 % uOps | SIMD se praktično ne koristi |
| Ports: 3+ portova zauzeto | 75,2 % ciklusa | | kad ne čeka, jezgro je dobro iskorišteno |

## 4. Po funkcijama

Udio CPU vremena (Hotspots). `std::sqrt` i `std::min` su ugrađeni u kernele, ali ih VTune prikazuje odvojeno jer zna iz kojeg headera dolaze: `std::sqrt` se koristi samo u `erodeDeposit` (2 korijena po ćeliji), `std::min` u više kernela.

| Funkcija | 256² | 512² | 2048² | 512² sa stijenom |
|---|---|---|---|---|
| `erodeDeposit` | 40,7 % | 33,3 % | 21,5 % | 39,1 % |
| + `std::sqrt` (dio `erodeDeposit`) | 9,0 % | 8,3 % | 1,9 % | 8,5 % |
| `computeFlux` | 20,0 % | 18,4 % | 20,9 % | 19,3 % |
| `transportSedimentFlux` | 14,6 % | 20,0 % | 24,8 % | 15,4 % |
| `updateWaterAndVelocity` | 11,7 % | 14,4 % | 17,6 % | 13,3 % |
| `std::min` (više kernela) | 3,3 % | 3,4 % | 4,2 % | 2,9 % |
| `evaporate` + `addWater` | 0,7 % | 1,7 % | 5,5 % | 1,0 % |

Erozija s korijenima je najskuplja faza (oko 42 % na 512²). Na 2048² udio raste fazama koje prolaze kroz više nizova (transport, voda), jer tamo podaci ne stanu u keš.

Top-down po funkcijama (Microarchitecture Exploration, 512²; na 2048² su per-funkcijske vrijednosti nepouzdane, jer 200 koraka daje premalo uzoraka po događaju):

| Funkcija | Udio ciklusa | CPI | Retiring | Bad Speculation | Core Bound | od toga Divider |
|---|---|---|---|---|---|---|
| `erodeDeposit` | 34,7 % | **0,51** | 35,0 % | **29,1 %** | 29,0 % | **88,4 %** |
| `computeFlux` | 18,7 % | 0,23 | 72,7 % | 0,0 % | 26,7 % | 38,1 % |
| `transportSedimentFlux` | 17,9 % | 0,25 | 65,1 % | 4,3 % | 22,8 % | 23,2 % |
| `updateWaterAndVelocity` | 15,0 % | 0,23 | 72,3 % | 0,0 % | 28,0 % | 44,6 % |
| `std::sqrt` | 6,7 % | 0,96 | 14,3 % | **80,1 %** | 2,5 % | 31,6 % |

## 5. Najskuplje linije koda (Hotspots, 512²)

| Udio | Linija | Kod | Zašto je skupa |
|---|---|---|---|
| 8,3 % | `cmath:450` (2 mjesta) | `std::sqrt` | poziv + provjera greške (`errno`) s grananjem |
| 4,2 % + 2,3 % | `KernelsSeq.cpp:74`, `:73` | `r_ *= K;` `l_ *= K;` | čekaju rezultat dijeljenja iz linije 72 |
| 2,0 % | `KernelsSeq.cpp:72` | `K = std::min(1.0f, d[i] * cellArea / (sum * dt))` | dijeljenje u svakoj ćeliji |
| 3,3 % + 2,8 % | `KernelsSeq.cpp:199`, `:200` | depozicija (`amount = kd * (s[i] - C)`) | grananje erozija/depozicija se često pogrešno predvidi |
| 2,9 % + 2,7 % | `KernelsSeq.cpp:131`, `:132` | `u[i] = dWX * inv;` | čekaju dijeljenje iz linije 130 |
| 2,3 % | `KernelsSeq.cpp:168` | `gx = (b[...] - b[...]) * invX` | `invX` je dijeljenje u svakoj ćeliji (linija 165), iako je u unutrašnjosti mreže uvijek isto |
| 2,0 % | `KernelsSeq.cpp:275` | `r[i] = ... dt / std::max(...)` | dijeljenje u svakoj ćeliji |
| 1,8 % + 1,5 % | `KernelsSeq.cpp:178`, `:184` | `if (C > s[i])`, `if (wanted < soil)` | grananje zavisno od podataka |

Dijeljenja i korijeni po ćeliji, u jednom koraku simulacije:

| Kernel | Dijeljenja | Korijeni |
|---|---|---|
| `computeFlux` | 1 (faktor K) | |
| `updateWaterAndVelocity` | 1 (`inv` za brzinu) | |
| `erodeDeposit` | 2 (`invX` u svakoj ćeliji, `grad2 / (1 + grad2)`) + `invY` u svakom redu | 2 (`sin α`, brzina) |
| `transportSedimentFlux` | 1 (udio sedimenta) | |

## 6. Memorija na 2048² (Memory Access)

| Metrika | Vrijednost |
|---|---|
| DRAM propusnost, prosjek | **13,4 GB/s** |
| DRAM propusnost, najviše izmjereno | 19,1 GB/s |
| Maksimum platforme | 24 GB/s |
| Vrijeme s visokom iskorištenošću propusnosti | 13,7 % |
| Memory Bound | 11,5 % slotova (L3 4,8 %, DRAM 4,6 %) |
| Učitavanja / upisi | 59,0 · 10⁹ / 9,8 · 10⁹ |
| LLC promašaji | 51,2 · 10⁶ |

Simulacija drži 13 nizova po ćeliji (10 polja mreže i 3 pomoćna bafera). Na 512² je to oko 13 MB, otprilike koliko i L3 keš i7-1355U (12 MB), pa se većina pristupa pogađa u kešu i memorija nije problem (Memory Bound 3,2 %). Na 2048² je to oko 208 MB i svaki korak čita sve iz RAM-a: **jedno jezgro već koristi u prosjeku 56 % maksimalne propusnosti**. Posljedica za OpenMP: na 2048² će više niti brzo zasititi memoriju, pa ubrzanje tamo neće biti linearno. To nije greška implementacije nego ograničenje hardvera; jedino ga smanjuje manje prolazaka kroz memoriju (spajanje kernela).

## 7. T_seq poslije uvođenja stijene

Isti uslovi kao prvo mjerenje (CPU 0, punjač, *Best performance*, scenarij `layer` + kiša 0,02, medijan 5 ponavljanja). Sirovi podaci: [p1.bench/results/seq_v2.csv](../../p1.bench/results/seq_v2.csv) (prije: [seq.csv](../../p1.bench/results/seq.csv)).

| N | ms/korak prije | ms/korak sada | Promjena | Mćelija/s sada | erozija prije → sada | rasipanje sada |
|---|---|---|---|---|---|---|
| 256² | 0,939 | 0,953 | +1,5 % | 68,8 | 0,441 → 0,451 (+2,2 %) | 2,6 % |
| 512² | 3,538 | 3,435 | −2,9 % | 76,3 | 1,433 → 1,425 (−0,6 %) | 5,0 % |
| 1024² | 12,87 | 12,59 | −2,2 % | 83,3 | 3,36 → 3,52 (+4,9 %) | 13,3 % |
| 2048² | 54,28 | 53,54 | −1,4 % | 78,3 | 13,14 → 13,74 (+4,6 %) | 27,1 % |

- Stijena (jedno polje više u kernelu erozije) košta 0–5 % u eroziji; ukupno vrijeme je u granicama šuma mjerenja.
- Rasipanje na 1024² i 2048² je veće nego prvi put (≤ 3,7 %) zbog po jednog sporog ponavljanja (13,8 i 66,1 ms); medijan to ne pomjera, ali za konačne brojke u izvještaju mjerenje treba ponoviti.
- **Novi baseline za sve speedupove je `seq_v2.csv`** (odnosno mjerenje poslije faze A, ako se ona uradi).
- Vremena unutar VTune runova (npr. 4,13 ms/korak na 512² u `uarch`) nisu T_seq: hardversko uzorkovanje usporava program.

## 8. Zaključci

1. **Usko grlo br. 1: dijeljenje.** Na 512² je jedinica za dijeljenje zauzeta u 52 % ciklusa; u `erodeDeposit` je 88 % Core Bound vremena dijeljenje. Dijeljenje traje desetak puta duže od množenja, a imamo 5 dijeljenja i 2 korijena po ćeliji po koraku. Dio dijeljenja (`invX`) daje uvijek isti rezultat.
2. **Usko grlo br. 2: pogrešno predviđanje grananja** (16 % slotova, u `erodeDeposit` 29 %). Uzrok je odluka erozija/depozicija, koja zavisi od podataka. (`std::sqrt` je pokazivao 80 % Bad Speculation; poglavlje 10.1 pokazuje da je to većinom kazna te iste grane, pripisana linijama prije nje.)
3. **SIMD se ne koristi** (0,2 % vektorskih operacija), iako jezgro može 8 float operacija odjednom (AVX2). Grananja u petljama i `errno` kod `sqrt` sprečavaju automatsku vektorizaciju.
4. **Memorija nije problem na 512², ali na 2048² jedno jezgro troši 56 % propusnosti RAM-a**, što će ograničiti OpenMP skaliranje na velikim mrežama.
5. **Iskorištenost jezgara od 9 % je očekivana** za sekvencijalni kod i rješava se tek paralelizacijom.

## 9. Plan optimizacije

| Faza | Šta | Rješava | Procjena |
|---|---|---|---|
| **A** (urađeno, poglavlje 10) | `-fno-math-errno`; dijeljenja koja su uvijek ista izvan petlje; erozija/depozicija bez `if` | zaključci 1, 2, priprema za 3 | procjena 10–20 %; izmjereno 4–7 % ukupno (erozija 9–13 %); izbor bez `if` odbačen |
| B | SIMD (AVX2) | zaključak 3; dijeljenje i korijen 8 odjednom | najveći dobitak na jednom jezgru |
| C | OpenMP | zaključak 5 (9 % → cilj ~80 %); paziti na P/E jezgra i memoriju na 2048² | |
| D | spajanje kernela | zaključak 4 | samo ako OpenMP pokaže da 2048² koči memorija |

Poslije svake faze: `bench_seq.ps1` (novi T_seq) i `vtune.ps1 -Analysis uarch -Size 512` + `hotspots -Size 512`, pa poređenje s ovim dokumentom.

## 10. Faza A: urađeno (sekvencijalne optimizacije)

Svaka izmjena je provjerena testom kontrolnih zbirova ([p1.tests/test_golden.cpp](../../p1.tests/test_golden.cpp)): **rezultati simulacije su bit-identični** onima prije optimizacije, a svih 88 testova prolazi. Svaka je zatim izmjerena brzim A/B poređenjem (naizmjenično stari i novi build, CPU 0, punjač, *Best performance*, scenarij kao T_seq, medijan 5–7 ponavljanja). To je orijentacija; pravi T_seq i VTune poređenje slijede.

| Izmjena | Ideja iz profila | Ishod | Zadržano |
|---|---|---|---|
| `-fno-math-errno` ([CMakeLists.txt](../../CMakeLists.txt)) | `std::sqrt` s granom za `errno` (80 % Bad Speculation) | `sqrt` je sada jedna instrukcija (`sqrtss`), bez poziva i grananja; erozija oko 3 % brža | **da** |
| `invX`/`invY` izračunati jednom, ne u svakoj ćeliji (`erodeDeposit`) | dijeljenje u svakoj ćeliji, a rezultat uvijek isti | erozija još oko 7 % brža | **da** |
| Erozija/depozicija bez grananja (obje grane + izbor bitovnom maskom) | 29 % Bad Speculation u `erodeDeposit` | **erozija 1,9× sporija**: prebacivanje između float i integer registara i rad obje grane u svakoj ćeliji koštaju više od pogrešnih predviđanja. GCC je običan `?:` za float ionako vratio u skokove. | ne (ostaje za SIMD, gdje je izbor jedna instrukcija, `blendv`) |
| `computeFlux`: dijeljenje samo kad je K < 1 | dijeljenje u svakoj ćeliji | 2048²: fluks 15 % brži; **512²: 16 % sporiji** (novi uslov se često pogrešno predviđa) | ne (ne pomaže na svim veličinama) |

Ukupni efekat zadržanih izmjena (A/B, stari prema novom buildu):

| N | ukupno ms/korak | erozija ms/korak |
|---|---|---|
| 256² | 0,990 → 0,944 (**−4,6 %**) | 0,473 → 0,429 (−9,3 %) |
| 512² | 3,734 → 3,584 (**−4,0 %**) | 1,614 → 1,436 (−11,1 %) |
| 2048² | 55,25 → 54,07 (**−2,1 %**) | 14,14 → 12,35 (−12,7 %) |

Dobitak je manji od procjene (10–20 %): od tri predložene izmjene samo dvije pomažu u skalarnom kodu. Ostala uska grla (dijeljenja koja zavise od podataka, korijeni, grananje) su svojstvo algoritma; na jednom jezgru ih smanjuje tek SIMD (faza B), gdje se dijeljenje, korijen i izbor bez skoka rade za 8 ćelija odjednom.

**Pouka za izvještaj:** profil pokazuje gdje je problem, ali ne i koja popravka pomaže. Dvije od četiri izmjene koje profil opravdava su u mjerenju bile sporije ili nekonzistentne.

### 10.1 Mjerenje poslije faze A

Mjereno 10. 11. 2026. (punjač, *Best performance*, CPU 0), scenarij isti kao T_seq (sloj vode 1 m + kiša 0,02). „Prije" je kod sa commita `f384d23`, sačuvan u `build-vtune-before`; „poslije" je `53847c5`. (U `info.txt` „prije" runova piše commit `53847c5`, jer skripta bilježi trenutni commit repozitorija; relevantan je red `build`.)

**VTune runovi jedan za drugim (512², ista sesija).** Vremena su iz tajmera samog programa; pod VTune-om je program sporiji nego u T_seq.

| | Hotspots prije | Hotspots poslije | Microarchitecture prije | Microarchitecture poslije |
|---|---|---|---|---|
| ukupno ms/korak | 4,183 | 3,940 (**−5,8 %**) | 4,471 | 4,143 (**−7,3 %**) |
| erozija ms/korak | 2,032 | 1,855 (−8,7 %) | 2,132 | 1,910 (−10,4 %) |
| fluks / voda / transport | 0,770 / 0,600 / 0,724 | 0,753 / 0,598 / 0,686 | 0,837 / 0,650 / 0,788 | 0,815 / 0,629 / 0,726 |

| Microarchitecture Exploration, 512² | prije | poslije |
|---|---|---|
| ciklusa (clockticks) | 59,4 · 10⁹ | 55,7 · 10⁹ (**−6,3 %**) |
| instrukcija | 174,7 · 10⁹ | 170,4 · 10⁹ (−2,4 %) |
| CPI | 0,340 | 0,327 |
| trajanje runa (Elapsed Time) | 13,56 s | 12,56 s (−7,4 %) |
| iskorištenost jezgara | 9,3 % | 9,2 % (očekivano isto) |
| Retiring | 46,2 % | 48,9 % |
| Bad Speculation | 22,1 % | 22,5 % |
| Core Bound | 24,4 % | **20,6 %** |
| FP Divider | 54,5 % ciklusa | **49,6 %** ciklusa |
| `erodeDeposit`: ciklusa / Core Bound | 21,7 · 10⁹ / 30,3 % | 18,0 · 10⁹ (**−17 %**) / 18,1 % |

**Iskorištenost jezgara poslije faze A: 9,2 % (0,917 od 10)**, prije 9,3 % (0,926 od 10); prosječna frekvencija 4,75 GHz u oba runa, pa je poređenje pošteno. Broj se ne mijenja, kao što je i očekivano: sekvencijalna optimizacija ubrzava rad jednog jezgra (run traje 13,56 → 12,56 s, −7,4 %), ali ne uključuje više jezgara. To radi tek OpenMP.

![VTune poslije faze A: Effective Physical Core Utilization](img/vtune_iskoristenost_jezgara_fazaA.png)

**T_seq** ([p1.bench/results/seq_v3.csv](../../p1.bench/results/seq_v3.csv), medijan 5 ponavljanja) prema `seq_v2.csv`:

| N | ukupno ms/korak | erozija ms/korak | fluks + voda + transport (kod nepromijenjen) | rasipanje |
|---|---|---|---|---|
| 256² | 0,953 → 0,896 (**−6,0 %**) | 0,451 → 0,401 (−10,9 %) | 0,494 → 0,485 | 3,2 % |
| 512² | 3,435 → 3,395 (−1,2 %) | 1,425 → 1,299 (−8,8 %) | 1,963 → 2,061 | 5,7 % |
| 1024² | 12,59 → 12,65 (+0,5 %) | 3,52 → 3,05 (−13,4 %) | 8,65 → 9,16 | 12,9 % |
| 2048² | 53,54 → 53,62 (+0,1 %) | 13,74 → 12,01 (−12,6 %) | 32,34 → 33,83 | 4,1 % |

Erozija je dosljedno 9–13 % brža na svim veličinama, kao u A/B poređenju. Na 1024² i 2048² se ukupni dobitak ne vidi, jer su faze čiji se kod nije mijenjao (fluks, voda, transport) u ovoj sesiji bile 2–8 % sporije nego u sesiji `seq_v2`. Njihov strojni kod je identičan prije i poslije (provjereno disasemblerom), pa je to varijacija između dvije sesije mjerenja (stanje laptopa, temperatura), a ne posljedica izmjene. Poređenja u istoj sesiji (A/B i VTune runovi jedan za drugim) pokazuju **ukupno 4–7 % brže**.

**Zaključak faze A:** sekvencijalna verzija je 4–7 % brža (erozija 9–13 %), uz bit-identične rezultate. Dobitak dolazi skoro u cijelosti od manje dijeljenja u eroziji (Core Bound erozije 30 % → 18 %, FP Divider 54,5 % → 49,6 %). Bad Speculation je ostao 22 %: glavni izvor je grana erozija/depozicija, a njeno uklanjanje je u skalarnom kodu bilo sporije (tabela iznad), pa ostaje za SIMD.

**Ispravka ranijeg tumačenja.** U poglavljima 4–5 je `std::sqrt` imao 80 % Bad Speculation, što je pripisano grani za `errno`. Poslije `-fno-math-errno` te grane nema (`sqrtss` bez poziva), a VTune i dalje pokazuje 62 % Bad Speculation na linijama sa `sqrt`. Dakle većina toga je bila **pogrešno pripisana**: kazna za pogrešno predviđenu granu erozija/depozicija pada na instrukcije neposredno prije nje, a to su korijeni. Udio vremena po funkcijama između dva različita builda VTune takođe ne prikazuje pouzdano (npr. `transportSedimentFlux` +50 % u Hotspots, a tajmer programa pokazuje −5 %), pa su za poređenje prije/poslije mjerodavna vremena faza iz programa i ukupni brojači (ciklusi, instrukcije).

**Novi baseline za speedupove: [p1.bench/results/seq_v3.csv](../../p1.bench/results/seq_v3.csv).** Za konačne brojke u izvještaju T_seq treba izmjeriti još jednom, u istoj sesiji kao paralelne verzije.

## 11. Napomene



- **Scenarij u ovom dokumentu nije isti kao u `bench_seq.ps1`.** Runovi iz poglavlja 2–6 su mjereni sa suhim fBm terenom i kišom, a T_seq sa slojem vode od 1 m (`--scenario layer --depth 1`). Od faze A `vtune.ps1` koristi isti scenarij kao T_seq, a kod prije optimizacije je sačuvan u `build-vtune-before` (`-BuildDir build-vtune-before -SkipBuild`), da se prije/poslije mjeri na istom scenariju.
- **README je navodio `-O2` za T_seq; build je zapravo `-O3`** (CMake Release). Ispravljeno u README-ju; brojke se ne mijenjaju.
- VTune 2026.6 čita MinGW (DWARF) simbole, pa za profilisanje nije trebao Clang ni MSVC.
