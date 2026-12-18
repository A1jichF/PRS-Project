# Paralelna simulacija plitke vode i erozije terena (P11)

Projekat iz predmeta **Paralelni računarski sistemi**, tema **P11: Shallow-water and Terrain Erosion**.

Cilj je implementirati simulaciju hidrauličke erozije terena zasnovanu na jednačinama plitke vode (shallow-water equations), i to po **virtual pipe** modelu (Mei et al. 2007). Simulacija radi na 2D mreži visina (heightmap). Prvo pravimo sekvencijalnu verziju, a zatim je paralelizujemo na CPU-u pomoću OpenMP-a i SIMD-a (AVX2) (prvi dio, folderi `p1.*`). U drugom dijelu (folderi `p2.*`) ista simulacija radi na grafičkoj kartici, vidi [Drugi dio: GPU](#drugi-dio-gpu-opengl-compute-shaderi).

## Dokumentacija

Pregledi urađenog za tim (folder [p1.docs/](p1.docs/)):

- [PRS_pregled_uradjenog.pdf](p1.docs/lab1_sekvencijalna/PRS_pregled_uradjenog.pdf): sekvencijalna verzija, koraci 1–6, T_seq (8. 11. 2026).
- [PRS_stijena_rijeka_DLL.pdf](p1.docs/lab2_stijena_DLL_VTune/PRS_stijena_rijeka_DLL.pdf): stijena i riječna korita, DLL za engine, VTune profil (10. 11. 2026). Izvor: [p1.docs/izvor_pdf/](p1.docs/izvor_pdf/).
- [VTune_sekvencijalna.md](p1.docs/lab2_stijena_DLL_VTune/VTune_sekvencijalna.md): sva VTune mjerenja sekvencijalne verzije prije optimizacije, zaključci i plan.
- [PRS_OpenMP.pdf](p1.docs/lab4_OpenMP/PRS_OpenMP.pdf): OpenMP paralelizacija, mjerenja i zaključci (29. 11. 2026). Ukratko i ovdje, u sekciji [OpenMP paralelizacija](#openmp-paralelizacija).
- [PRS_popravke_voda_erozija.pdf](p1.docs/lab4_OpenMP/PRS_popravke_voda_erozija.pdf): popravke poslije OpenMP laba: termalna erozija, shaderi, prigušenje talasa, ograničenje brzine, zašto nema potoka između jezera (29. 11. 2026).
- [PRS_SIMD.pdf](p1.docs/lab4_OpenMP/PRS_SIMD.pdf): SIMD (AVX2) vektorizacija i spajanje s OpenMP nitima, mjerenja, analiza memorije (30. 11. 2026). Ukratko i ovdje, u sekciji [SIMD vektorizacija (AVX2)](#simd-vektorizacija-avx2).
- [PRS_generator_terena.pdf](p1.docs/lab5_generator_terena/PRS_generator_terena.pdf): generator terena po oblicima reljefa (slajderi za planine, ravnice, doline, uvale), SIMD + OpenMP, mjerenja, renderer (8. 12. 2026). Ukratko i ovdje, u sekciji [Generator terena (slajderi)](#generator-terena-slajderi).
- [PRS_teksture_4K.pdf](p1.docs/lab5_generator_terena/PRS_teksture_4K.pdf): 4K foto teksture terena u rendereru (trava, zemlja, stijena, pijesak, snijeg, šljunak) koje raspoređuje simulacija, kompresija, paralelno učitavanje s mjerenjem po broju niti, izgled prije i poslije (8. 12. 2026). Ukratko i ovdje, u sekciji [3D prikaz](#3d-prikaz-u-opengl-forward-renderer).
- [PRS_posmatrac.pdf](p1.docs/lab5_generator_terena/PRS_posmatrac.pdf): posmatrač („čikica“) na terenu i pogled iz njegovih očiju kao Google Street View, postavljanje klikom, praćenje erozije (8. 12. 2026). Ukratko i ovdje, u sekciji [3D prikaz](#3d-prikaz-u-opengl-forward-renderer).
- [PRS_kisa_cetkicom.pdf](p1.docs/lab5_generator_terena/PRS_kisa_cetkicom.pdf): kiša ispod miša (četkica), nova funkcija C API-ja (verzija 5), testovi, upotreba u sceni (9. 12. 2026). Ukratko i ovdje, u sekcijama [DLL za engine](#dll-za-engine-prs_erosiondll) i [3D prikaz](#3d-prikaz-u-opengl-forward-renderer).

Drugi dio (folder [p2.docs/](p2.docs/)):

- [PRS_GPU.pdf](p2.docs/lab6_GPU/PRS_GPU.pdf): GPU verzija simulacije (OpenGL compute shaderi), ispravnost prema CPU-u, mjerenja na Intel UHD, paket za test na RTX 4070 (18. 12. 2026). Ukratko i ovdje, u sekciji [Drugi dio: GPU](#drugi-dio-gpu-opengl-compute-shaderi).

Folder [p1.docs/Izvori/](p1.docs/Izvori/) sadrži naučne radove, linkove i ostale dokumente projekta.

- **[Pregled metoda erozije/](p1.docs/Izvori/Pregled%20metoda%20erozije/)**: pregled oblasti i drugih pristupa simulaciji erozije, da bismo opravdali zašto ih ne biramo.
  - *A Review of Digital Terrain Modeling* (Galin et al., Eurographics STAR 2019): opšti pregled modeliranja terena, uključujući eroziju.
  - *Hydraulic Erosion* (Beneš et al., CAVW 2006): 3D (voxel/Navier–Stokes) pristup eroziji.
  - *Hydraulic Erosion Using Smoothed Particle Hydrodynamics* (Krištof et al., Eurographics 2009): čestični (SPH) pristup.
- **[Zasto Shallow-Water/](p1.docs/Izvori/Zasto%20Shallow-Water/)**: radovi koji su osnova za izabrani model.
  - *Fast Hydraulic Erosion Simulation and Visualization on GPU* (Mei, Decaudin, Hu, PG 2007): **osnova algoritma** (virtual pipe model + erozija/depozicija).
  - *Interactive Terrain Modeling Using Hydraulic Erosion* (Šťava et al., SCA 2008): proširenje na više slojeva materijala, odronjavanje obala i podjelu na blokove (tiling).
  - *A Second-Order Well-Balanced Positivity Preserving Central-Upwind Scheme for the Saint-Venant System* (Kurganov, Petrova 2007): numerički tačnija shema za shallow-water jednačine, kao poređenje s pipe modelom.
- **[Paralelizacije/](p1.docs/Izvori/Paralelizacije/)**: paralelne (GPU/CPU) implementacije shallow-water i erozije.
  - *Simulation and Visualization of the Saint-Venant System using GPUs* (Brodtkorb et al., 2010)
  - *Fast Hydraulic and Thermal Erosion on the GPU* (Jákó, CESCG 2011)
  - *3D Real-Time Hydraulic Erosion Simulation using Multi-Layered Heightmaps* (Nilles et al., VMV 2024)
  - Šira referenca (PDF ručno): *Efficient Shallow Water Simulations on GPUs* (Brodtkorb, Sætra, Altinakar 2012) i *TRITON: A Multi-GPU Open Source 2D Hydrodynamic Flood Model* (Morales-Hernández et al. 2021).
- **[linkovi-implementacije.md](p1.docs/Izvori/linkovi-implementacije.md)**: GitHub repozitoriji sa implementacijama i ostali korisni linkovi.

## Početni plan implementacije

C++20 i CMake. Teren je mreža `N × N` ćelija, a svaka ćelija čuva: visinu terena `b`, visinu vode `d`, sediment `s`, fluks prema 4 susjeda `f_L, f_R, f_T, f_B` i brzinu `(u, v)`. Podaci su u **SoA** rasporedu (posebni nizovi po veličini) zbog SIMD-a.

1. **Sekvencijalna verzija.** Jedan korak simulacije (po Mei et al.):
   1. dodavanje vode (kiša / izvor),
   2. računanje fluksa kroz virtualne cijevi,
   3. ažuriranje visine vode i polja brzine,
   4. erozija i depozicija (kapacitet nošenja sedimenta),
   5. transport sedimenta (semi-Lagrangian advekcija; zadano konzervativni transport kroz cijevi, vidi ispod),
   6. isparavanje,
   7. (opcionalno) termalna erozija: urađeno, `--thermal` (vidi "Termalna erozija" ispod).

   Ulaz: generisani teren (Perlin/fBm šum) ili DEM. Izlaz: heightmap kao PGM/PNG.
   Metrike: vrijeme po koraku, broj ažuriranih ćelija u sekundi (cells/s), očuvanje mase vode i materijala.
2. **SIMD.** Kernele fluksa i erozije pišemo u tri verzije: skalarna, `#pragma omp simd` i ručni AVX2 intrinsics (bez FMA, da rezultat ostane bit-identičan). Urađeno, vidi [SIMD vektorizacija (AVX2)](#simd-vektorizacija-avx2).
3. **OpenMP.** Paralelizacija svakog koraka po redovima mreže (`parallel for`, poređenje `static` i `dynamic` rasporeda). Koristimo double-buffering da nema data race-a između čitanja susjeda i pisanja. Advekcija sedimenta je nepravilan pristup memoriji, pa nju posebno mjerimo. Probat ćemo i blokovsku (tiled) podjelu zbog keša.
4. **Mjerenja.** Veličine mreže ∈ {256², 512², 1024², 2048²}, niti ∈ {1, 2, 4, 8}, ubrzanje i efikasnost u odnosu na sekvencijalnu verziju, te strong i weak scaling.

## Build i pokretanje

Potrebni su CMake ≥ 3.20 i C++20 kompajler (MSVC, GCC ili Clang). Na Windowsu u Visual Studio Installeru uključite workload **Desktop development with C++** (sadrži i CMake i Ninja).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure

# generiše fBm teren 512 x 512 i upisuje 16-bitni PGM
build/erosion_cli --size 512 --seed 42 --out terrain.pgm
build/erosion_cli --help

# sloj vode 1 m preko fBm terena, 2000 koraka -> voda se skupi u dolinama
build/erosion_cli --size 256 --scenario layer --depth 1 --steps 2000 --water-out water.pgm

# dam-break sa snimkom vode svakih 150 koraka (db_000000.pgm, db_000150.pgm, ...)
build/erosion_cli --size 256 --cell-size 1 --scenario dambreak --steps 600 --snapshot-every 150 --snapshot-prefix db

# kiša i izvor vode (x, y, poluprečnik, količina u sekundi)
build/erosion_cli --size 256 --rain 0.01 --source 128 40 4 5 --steps 3000

# erozija pod kišom: mapa promjene terena (tamno = erozija, svijetlo = taloženje) i sediment
build/erosion_cli --size 256 --rain 0.02 --steps 5000 --diff-out diff.pgm --sediment-out sediment.pgm

# ista simulacija bez erozije, ili s drugim konstantama
build/erosion_cli --size 256 --rain 0.02 --steps 5000 --no-erosion
build/erosion_cli --size 256 --rain 0.02 --steps 5000 --kc 0.3 --ks 0.3 --kd 1 --kdmax 0.5

# stijena: 0.5 tla svuda iznad stijene; kiša spere tlo s padina u doline
# (soil.pgm: crno = gola stijena)
build/erosion_cli --size 256 --rain 0.02 --steps 3000 --soil-depth 0.5 --soil-out soil.pgm --diff-out diff.pgm

# rijeka u koritu od stijene, pa ista rijeka bez stijene (korito se usijeca)
build/erosion_cli --scenario river --steps 10000 --diff-out diff.pgm
build/erosion_cli --scenario river --steps 10000 --diff-out diff.pgm --no-bedrock

# OpenMP: spojeni korak, 8 niti, guided raspodjela (rezultat isti kao seq)
build/erosion_cli --size 512 --rain 0.02 --steps 300 --backend omp-fused --threads 8 --schedule guided

# generator terena po oblicima reljefa (slajderi u [0, 1]) umjesto fBm-a
./build/erosion_cli --size 512 --terrain landform --mountains 0.9 --valleys 0.5 --karst 0.6 --out landform.pgm

# vrijeme generisanja: skalarno, AVX2, AVX2 + 8 niti (najkraće od 5)
./build/erosion_cli --size 512 --terrain landform --gen-backend seq --gen-repeat 5
./build/erosion_cli --size 512 --terrain landform --gen-threads 8 --gen-repeat 5

# SIMD: AVX2 na jednoj niti; niti + AVX2; za velike mreže protočno kroz cache
build/erosion_cli --size 256 --rain 0.02 --steps 1000 --backend avx2
build/erosion_cli --size 512 --rain 0.02 --steps 300 --backend omp-fused-avx2 --threads 8 --schedule guided
build/erosion_cli --size 2048 --rain 0.02 --steps 20 --backend omp-pipe-avx2 --threads 4
```

Na Windowsu s MSYS2 (UCRT64) GCC-om programi se linkuju statički (`-static`), pa rade i kad MSYS2 nije na PATH-u.

### Mjerenje vremena na hibridnim procesorima

Intel procesori od 12. generacije imaju jaka (P) i slabija (E) jezgra. Na i7-1355U je isti sekvencijalni kod na E-jezgru **2,1× sporiji** (82 naspram 39 Mćelija/s na 512²), a Windows sam bira gdje će program raditi. Zato se sekvencijalna mjerenja rade **vezano za P-jezgro**. To radi skripta [p1.bench/bench_seq.ps1](p1.bench/bench_seq.ps1): pokreće sve 4 veličine mreže po 3 puta na CPU 0, dopisuje rezultate u `p1.bench/results/seq.csv` i ispisuje medijan po fazama:

```powershell
powershell -ExecutionPolicy Bypass -File p1.bench\bench_seq.ps1
```

Skripta odbija da radi kad je laptop na bateriji. Za ručno pokretanje: `start /affinity 1 /wait /b build\erosion_cli.exe ... --csv rezultati.csv`.

Mjerenja raditi s laptopom **na punjaču** i u režimu "Best performance".

### Rezultati: sekvencijalna verzija (`T_seq`)

i7-1355U, CPU 0 (P-jezgro), na punjaču, Windows režim **"Best performance"**, GCC 16.2 `-O3` (CMake Release), scenarij `layer` + kiša 0,02 (sve faze aktivne), medijan 5 ponavljanja. Sirovi podaci: [p1.bench/results/seq.csv](p1.bench/results/seq.csv).

| N | ms/korak | Mćelija/s | fluks | transport | voda + brzina | erozija | dodavanje + isparavanje | rasipanje |
|---|---|---|---|---|---|---|---|---|
| 256² | 0,94 | 69,8 | 0,19 | 0,16 | 0,15 | 0,44 | 0,01 | 2,8 % |
| 512² | 3,54 | 74,1 | 0,76 | 0,69 | 0,61 | 1,43 | 0,06 | 2,6 % |
| 1024² | 12,9 | 81,5 | 3,04 | 3,57 | 2,55 | 3,36 | 0,45 | 3,7 % |
| 2048² | 54,3 | 77,3 | 12,3 | 14,8 | 10,6 | 13,1 | 3,41 | 2,1 % |

Poslije uvođenja stijene (10. 11. 2026, [p1.bench/results/seq_v2.csv](p1.bench/results/seq_v2.csv)): 256² 0,953, 512² 3,435, 1024² 12,59, 2048² 53,54 ms/korak, tj. −3 % do +1,5 %, u granicama šuma; erozija sama 0–5 % sporija. Poslije faze A (sekvencijalne optimizacije prema VTune-u, [p1.bench/results/seq_v3.csv](p1.bench/results/seq_v3.csv)): erozija 9–13 % brža, ukupno 4–7 % u poređenjima iz iste sesije. **Novi baseline za speedupove je `seq_v3.csv`.** Detalji i VTune profil: [p1.docs/lab2_stijena_DLL_VTune/VTune_sekvencijalna.md](p1.docs/lab2_stijena_DLL_VTune/VTune_sekvencijalna.md).

U režimu "Balanced" je isto mjerenje bilo 8–11 % sporije i s rasipanjem do 7,3 % ([p1.bench/results/seq_balanced.csv](p1.bench/results/seq_balanced.csv)). Sva kasnija mjerenja (OpenMP, SIMD) rade se u režimu "Best performance".

### Zamka: 4K aliasing

Prvo mjerenje je imalo rasipanje do **68 %**, i to samo u fazi "voda + brzina". Ista faza je, uz bit-identičan ulaz i rezultat, trajala 0,16, 0,38, 0,60 ili 0,82 ms (256²), uvijek isto unutar jednog procesa. Postupnim eliminisanjem (jezgro, ASLR, fizička memorija, vrijeme od starta) pokazalo se da zavisi samo od **međusobnog položaja nizova u memoriji**: zamjena niza `u` svježom kopijom je sporu fazu činila brzom.

Uzrok: sva polja mreže su iste veličine i alocirana jedno za drugim, pa su počinjala na **istom pomaku unutar 4 KB stranice** (`u ≡ fR`, `v ≡ fT`, `fL ≡ fB` po modulu 4096). Petlja upiše `u[i]`, pa u sljedećoj iteraciji čita `fR[i]`. Procesor upoređuje samo nižih 12 bitova adrese, pogrešno zaključi da čitanje zavisi od upisa i čeka. Četiri nivoa brzine (`0,16 + k · 0,22` ms) odgovaraju broju pogođenih izlaznih nizova (`d`, `u`, `v`).

Popravka je u [AlignedAllocator.h](p1.include/erosion/AlignedAllocator.h): svako polje dobija vlastiti pomak unutar stranice (korak 256 B; polja mreže slotovi 0–9, pomoćni baferi simulacije 10–12). Ovo je važno i za OpenMP/SIMD mjerenja, jer bi inače nasumično usporavanje izgledalo kao loše skaliranje. Na bateriji je isti kod bio oko 2× sporiji, a vremena su skakala i do 60% između pokretanja.

### DLL za engine (`prs_erosion.dll`)

Engine ne sadrži naš izvorni kod, nego samo gotov DLL s C interfejsom, kako bi asistent kasnije mogao spojiti projekte više timova bez konflikata. U engineu nije izmijenjen nijedan fajl jezgra (`src/`): dodana je samo scena, a DLL je u folderu `external/prs-erosion`.

- **Interfejs:** [p1.include/prs_erosion.h](p1.include/prs_erosion.h) je čisti C (neprozirni `PrsErosion*` handle i `float` nizovi), pa DLL ne zavisi od kompajlera kojim se gradi engine. Wrapper je u [p1.src/ErosionApi.cpp](p1.src/ErosionApi.cpp).
- **Verzija API-ja 5** (od 9. 12. 2026). Verzija 2: uz simulaciju, DLL izlaže stijenu (`prs_erosion_set_bedrock`, `prs_erosion_set_soil_depth`, `prs_erosion_set_uniform_soil`, `prs_erosion_bedrock`), tvrdoću (`rockErodibility` u parametrima) i scenarij rijeke (`prs_erosion_setup_river`). Verzija 3: prigušenje talasa, ograničenje brzine i termalna erozija u parametrima. Verzija 4: generator terena (`prs_erosion_generate_terrain`). Verzija 5: kiša četkicom, `prs_erosion_set_rain_brush(sim, x, y, radius, rate)`: jedan privremeni izvor vode uz trajne (`prs_erosion_add_source`, izvor rijeke), koji program pomjera ili gasi u svakom frejmu (kiša ispod miša). Ide u iste kernele kao izvori, pa je rezultat i dalje bit-identičan za svaki broj niti (testovi `capi_kisa_cetkicom_*`). Program provjerava `prs_erosion_api_version()`, pa stari DLL i novi header ne mogu tiho raditi zajedno.
- **Niti (OpenMP + SIMD):** `prs_erosion_set_threads(sim, n)`: 1 = jedna nit s AVX2, n > 1 = OpenMP s n niti (svaka radi AVX2), n ≤ 0 = sve niti; bez poziva radi sekvencijalna referentna verzija. Uz to `prs_erosion_get_threads` i `prs_erosion_max_threads`. Koristi se najbrža izmjerena varijanta (`avx2`; s nitima `omp-fused-avx2` + `guided`, a od 1024² `omp-pipe-avx2`; vidi [SIMD vektorizacija](#simd-vektorizacija-avx2)); bez AVX2 procesora DLL sam pada na SSE2. Rezultat je uvijek bit-identičan. Funkcije su samo dodane, a značenje parametra se nije promijenilo, pa nova verzija API-ja nije potrebna. OpenMP runtime (libgomp) je statički u DLL-u, pa je i dalje dovoljan jedan DLL.
- **Sadržaj:** DLL je ista statička biblioteka `erosion` s tankim omotačem. Test `capi_dll_bit_identican_statickoj_biblioteci` provjerava da su rezultati kroz DLL bit-identični. C++ runtime je statički linkovan, pa DLL zavisi samo od sistemskih DLL-ova Windowsa.
- **Pravljenje paketa za engine** (`include/`, `bin/prs_erosion.dll`, `lib/`):

```powershell
cmake --build build
cmake --install build --prefix ..\opengl-forward-renderer\external\prs-erosion
```

  Nakon toga se u forku commitaju promijenjeni fajlovi (`build(erosion): update prs_erosion DLL`).

### Profilisanje (Intel VTune)

[p1.bench/vtune.ps1](p1.bench/vtune.ps1) gradi poseban build za profilisanje (`build-vtune`: iste optimizacije kao Release, `-O3`, plus simboli `-g`), pokreće `erosion_cli` pod VTune-om vezan za CPU 0 i izvozi izvještaje u `p1.vtune\reports\<tag>\` (sažetak, funkcije, linije koda, top-down, uslovi mjerenja). Sirovi rezultat za VTune GUI ostaje u `p1.vtune\results\<tag>\` (nije u gitu).

```powershell
powershell -ExecutionPolicy Bypass -File p1.bench\vtune.ps1 -Analysis hotspots -Size 512
powershell -ExecutionPolicy Bypass -File p1.bench\vtune.ps1 -Analysis hotspots -Size 2048
powershell -ExecutionPolicy Bypass -File p1.bench\vtune.ps1 -Analysis uarch -Size 512     # traži sampling drajver
```

- MinGW GCC pravi DWARF simbole, a VTune 2026 ih čita: imena funkcija i linije koda se vide bez prelaska na Clang/MSVC.
- `hotspots` radi bez drajvera (softversko uzorkovanje). `uarch` i `memory` traže VTune sampling drajver; na Windowsu 11 s uključenim *Memory integrity* (Core isolation) drajver se obično ne može učitati.
- Uslovi su isti kao za T_seq: punjač i power mode *Best performance* (skripta upozorava ako nije).
- `uarch` i `memory` se pokreću iz PowerShella **kao Administrator** (poslije `amplxe-sepreg.exe -i`); na ovom laptopu rade i uz uključen *Memory integrity*.

**Rezultati sekvencijalne verzije** (prije optimizacije, detalji u [p1.docs/lab2_stijena_DLL_VTune/VTune_sekvencijalna.md](p1.docs/lab2_stijena_DLL_VTune/VTune_sekvencijalna.md)): iskorištenost jezgara 9,1 % (očekivano: jedna nit na 10 jezgara); jedinica za dijeljenje zauzeta u 52 % ciklusa na 512²; 16 % slotova izgubljeno na pogrešno predviđena grananja (u eroziji 29 %); vektorskih (SIMD) operacija 0,2 %; na 2048² jedno jezgro troši u prosjeku 13,4 od 24 GB/s propusnosti RAM-a.

### 3D prikaz u opengl-forward-renderer

Simulacija se može gledati uživo u 3D, u forku engina [KerimSikalo/opengl-forward-renderer](https://github.com/KerimSikalo/opengl-forward-renderer/tree/feature/erosion-scene) (grana `feature/erosion-scene`, scena **"Erosion (PRS)"**). Fork treba biti kloniran **pored** ovog foldera:

```
Repozitorij\
  PRS-Project\                 ← ovaj repo
  opengl-forward-renderer\     ← fork engina
```

Pokretanje iz foldera `PRS-Project` (PowerShell):

```powershell
cmake --install build --prefix ..\opengl-forward-renderer\external\prs-erosion   # samo ako je simulacija mijenjana
cd ..\opengl-forward-renderer
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
cd build\test-app
.\TestApp.exe
```

- Engine koristi DLL iz `external/prs-erosion`, a build ga kopira pored `TestApp.exe`. Izmjena simulacije se zato vidi tek nakon `cmake --install` (prvi red) i ponovnog `cmake --build` u engineu.
- Prvi build traje 3–4 minute (preuzimaju se i kompajliraju assimp, glfw, imgui...), a kasniji su brzi.
- `C:\msys64\ucrt64\bin` mora biti na PATH-u, kao za build ovog projekta.
- U aplikaciji je scena **zadnja u listi** (tipka **6** bez Bistro asseta, inače **7**; tačan broj ispiše se u konzoli: `Press N for Erosion (PRS)`). Kamera se pomjera s WASD i mišem, a **TAB** oslobađa miš za UI. Kontrole simulacije su u lijevom panelu, tab **"Terr"**.

- Slider **Threads** u sekciji *Simulation* bira broj niti simulacije; svaka nit radi AVX2. Zadano 2 niti, najbrže izmjereno na 256² (8 je najbolje na 512²). U *Stats* se vidi vrijeme koraka (*Sim step*).
- Stijena se podešava u sekciji **Bedrock** istog taba: gdje je stijena (nigdje, ispod jednakog sloja tla, ili prema maski stijene iz generatora enginea), debljina tla i tvrdoća. Dugme **River scenario** prebacuje na dolinu s koritom od stijene.
- Boje u prikazu dolaze iz stanja simulacije: gola stijena se crta kao stijena (blokovi s pukotinama, lišaj, slojevi na strminama), tanko tlo iznad stijene kao kamenje, erodirano tlo crvenkasto-smeđe, nanosi kao svijetli mulj i pijesak, a mokro tlo tamnije.
- **4K teksture** (sekcija **Ground textures**, zadano uključene): šest CC0 foto tekstura s Poly Haven (trava, zemlja, stijena, pijesak, snijeg, šljunak) na mjestima koja bira simulacija (erodirano = zemlja, nanos = pijesak, tanko tlo = šljunak, gola stijena = stijena). Boja svake teksture se uklopi u paletu iznad, a fotografija daje detalj. Pri pokretanju se 18 JPEG-ova (~120 MB) dekodira i kompresuje u BC1/BC5 na 12 niti: 1,8 s umjesto 7,2 s na jednoj niti (4,0×, [mjerenje](p1.bench/results/texture_load.csv)), pa na GPU zauzimaju 320 MB umjesto ~1 GB. Na Intel UHD koštaju oko 6 ms po frejmu izbliza (37 → 29–30 FPS). Detalji: [PRS_teksture_4K.pdf](p1.docs/lab5_generator_terena/PRS_teksture_4K.pdf). Voda je osvijetljena (odsjaj sunca, refleksija neba, talasići u smjeru toka), boja zavisi od dubine, a mutna je i smeđa gdje nosi sediment.
- **Posmatrač** (sekcija **Observer**): na terenu stoji mala figura („čikica“). Tipka **P** oslobodi miš i plava figura pokazuje gdje će stati, a lijevi klik na teren je postavlja tu (sa zarobljenim mišem cilja se nišanom u centru ekrana). Tipka **V** stavlja kameru u njene oči, kao Google Street View: prevlačenje lijevim dugmetom, desno dugme ili strelice okreću pogled, točkić zumira, a WASD po želji hoda po tlu. Figura i oči svaki frejm prate tlo, pa posmatrač tone dok voda odnosi zemlju. Detalji: [PRS_posmatrac.pdf](p1.docs/lab5_generator_terena/PRS_posmatrac.pdf).
- **Kiša ispod miša** (sekcija **Rain brush**): tipka **R** uključi četkicu, i dok se drži lijevo dugme iznad terena, kiša pada samo u prstenu ispod kursora (poluprečnik i jačina su slajderi; sa zarobljenim mišem cilja se centrom ekrana). Voda teče niz padine i erodira ih, a kad se dugme pusti, kiša staje. Radi i iz očiju posmatrača. Koristi novu funkciju DLL-a (API verzija 5). Detalji: [PRS_kisa_cetkicom.pdf](p1.docs/lab5_generator_terena/PRS_kisa_cetkicom.pdf).

Detalji (DLL, kontrole, šta se dešava u svakom frameu): [docs/erosion.md u forku](https://github.com/KerimSikalo/opengl-forward-renderer/blob/feature/erosion-scene/docs/erosion.md).

### Struktura koda

| Putanja | Sadržaj |
|---|---|
| [p1.include/erosion/Grid.h](p1.include/erosion/Grid.h) | Stanje mreže (SoA): `b`, `d`, `s`, `fL/fR/fT/fB`, `u`, `v`, `r` (stijena), poravnato na 64 B. Indeks `y * width + x`. |
| [p1.include/erosion/Params.h](p1.include/erosion/Params.h) | Parametri simulacije (`dt`, `g`, `A`, `Kc`, `Ks`, `Kd`, `Ke`...). |
| [p1.include/erosion/Bedrock.h](p1.include/erosion/Bedrock.h) | Zadavanje stijene (isti sloj tla, sloj po ćeliji, do zadane visine, proizvoljna mapa) i statistika tla. |
| [p1.include/erosion/TerrainGen.h](p1.include/erosion/TerrainGen.h) | Deterministički fBm generator terena. |
| [p1.include/erosion/Landform.h](p1.include/erosion/Landform.h) | Generator terena po oblicima reljefa (slajderi: planine, ravnice, doline, uvale, hrapavost, veličina, krivudavost); skalarno, SIMD i OpenMP, bit-identično. Matematika ćelije: [p1.src/LandformCell.h](p1.src/LandformCell.h), SIMD red: [p1.src/LandformSimd.cpp](p1.src/LandformSimd.cpp). |
| [p1.include/erosion/ImageIO.h](p1.include/erosion/ImageIO.h) | Čitanje i pisanje PGM-a (8 i 16 bita). |
| [p1.include/erosion/Diagnostics.h](p1.include/erosion/Diagnostics.h) | Ukupna masa vode i materijala, min/max, poređenje polja, CFL. |
| [p1.include/erosion/Kernels.h](p1.include/erosion/Kernels.h) | Kerneli po fazama: `seq::` (referentni, [KernelsSeq.cpp](p1.src/KernelsSeq.cpp)), `omp::` (OpenMP, [KernelsOmp.cpp](p1.src/KernelsOmp.cpp)), `simd::` (`#pragma omp simd`, [KernelsSimd.cpp](p1.src/KernelsSimd.cpp)) i `avx2::` (intrinsics, [KernelsAvx2.cpp](p1.src/KernelsAvx2.cpp)), plus `omp::stepFused` / `omp::stepFusedSimd` (cijeli korak u 3 prolaza, s SIMD redovima, opciono protočno). |
| [p1.src/CellOps.h](p1.src/CellOps.h), [p1.src/RowKernels.h](p1.src/RowKernels.h) | Matematika jedne ćelije bez grananja (zajednička za SIMD rubove) i SIMD funkcije za jedan red mreže (za spajanje s nitima). |
| [p1.include/erosion/Parallel.h](p1.include/erosion/Parallel.h), [p1.include/erosion/Cpu.h](p1.include/erosion/Cpu.h) | Broj niti i raspodjela (`schedule`) za OpenMP; provjera AVX2 pri pokretanju. Radi i bez OpenMP-a/AVX2. |
| [p1.include/erosion/Simulation.h](p1.include/erosion/Simulation.h) | Poziva kernele redom i mjeri vrijeme po fazi; bira backend (`Seq`, `Omp`, `OmpFused`, `Simd`, `Avx2`, `OmpFusedSimd/Avx2`, `OmpPipeSimd/Avx2`), broj niti i raspodjelu; bez AVX2 sam pada na najbližu verziju. |
| [p1.include/erosion/Scenarios.h](p1.include/erosion/Scenarios.h) | Početna stanja: mirno jezero, punjenje do nivoa, dam-break, rijeka u koritu od stijene. |
| [p1.include/prs_erosion.h](p1.include/prs_erosion.h) | C interfejs za DLL (`prs_erosion.dll`), koji koristi engine. |
| [p1.apps/erosion_cli/](p1.apps/erosion_cli/) | Komandna linija: generisanje i učitavanje terena (kasnije i simulacija). |
| [p1.tests/](p1.tests/) | Testovi bez vanjskih zavisnosti. |
| [p1.bench/](p1.bench/) | Skripte za mjerenje (`bench_seq.ps1`, `bench_omp.ps1`, `bench_simd.ps1`, `bench_landform.ps1`), izvještaj auto-vektorizacije (`vec_report.ps1`), mikro-testovi (`micro_limits.cpp`: granice mašine; `landform_micro.cpp`: generator terena po dijelovima ćelije) i rezultati (`p1.bench/results/`). |

Biblioteka `erosion` ne zavisi ni od kakve grafike, pa se kasnije može uključiti u [opengl-forward-renderer](https://github.com/bakir004/opengl-forward-renderer) kao zasebna scena.

## OpenMP paralelizacija

### Zašto se korak može paralelizovati

Svaka faza piše samo polja **vlastite ćelije**, a od susjeda čita samo polja koja se u toj fazi ne mijenjaju (ili su u drugom baferu, double buffering). U koraku nema redukcija ni zavisnosti od redoslijeda obrade ćelija, pa je OpenMP rezultat **bit-identičan** sekvencijalnom za svaki broj niti i svaku raspodjelu. To provjerava [p1.tests/test_omp.cpp](p1.tests/test_omp.cpp): svih 10 polja, 1–12 niti, `static`/`dynamic`/`guided`, neparne dimenzije, mreže s manje redova nego niti. Test pada ako se ukloni ijedna potrebna barijera (provjereno).

| Faza | Čita od susjeda | Piše |
|---|---|---|
| fluks | `b`, `d` (ne mijenjaju se) | svoj fluks |
| transport, prolaz 1 / 2 | – / fluks, `r`, stari `s` | svoj `r` / `sNext` |
| voda + brzina | fluks (ne mijenja se) | svoje `d`, `u`, `v` |
| erozija | stari `b` | `bNext`, svoje `s`, `r` (stijena) |
| kiša, isparavanje | – | svoje `d` |

Posao se dijeli **po redovima mreže**; unutrašnja petlja po `x` ostaje netaknuta (za kasniji SIMD). Izvori vode se dodaju red po red, istim redoslijedom kao u `seq`, pa ni preklopljeni izvori ne prave data race.

### Dvije varijante (backenda)

- **`omp`** ([KernelsOmp.cpp](p1.src/KernelsOmp.cpp)): isti kerneli kao `seq`, svaki sa svojim `#pragma omp parallel for`. Oko 7 tačaka sinhronizacije i 7 prolaza kroz memoriju po koraku.
- **`omp-fused`** (`omp::stepFused`): cijeli korak u **jednoj paralelnoj regiji**, s 3 prolaza i 2 barijere:
  - **A:** kiša + izvori (fluks treba `d` susjeda poslije kiše),
  - **B:** fluks + udio sedimenta `r` (zavisi samo od vlastitog fluksa),
  - **C:** transport (prolaz 2) + voda + erozija + isparavanje, sve za istu ćeliju zaredom. U C niko ne piše ono što susjedi čitaju.

Sve petlje koriste `schedule(runtime)`, pa se raspodjela bira pri pokretanju (`--schedule`, `Simulation::setSchedule`).

```sh
build/erosion_cli ... --backend seq|omp|omp-fused --threads N --schedule static|dynamic[,N]|guided[,N]
# (SIMD backendi: simd, avx2, omp-fused-simd, omp-fused-avx2, omp-pipe-simd, omp-pipe-avx2; vidi SIMD sekciju)
powershell -ExecutionPolicy Bypass -File p1.bench\bench_omp.ps1 -Backends omp,omp-fused -Schedules "static;guided"
build/micro_limits     # granice mašine: računanje, RAM, cijena regije/barijere
```

[p1.bench/bench_omp.ps1](p1.bench/bench_omp.ps1) mjeri `seq` (vezan za CPU 0) i sve OpenMP varijante **u istoj sesiji**, isprepletenim redoslijedom, 5 ponavljanja, medijan. Uslovi su isti kao za `T_seq` (punjač, "Best performance", zatvorene aplikacije); skripta odbija drugačije.

### Rezultati

i7-1355U (2 P + 8 E jezgara, 12 niti), GCC 16.2 `-O3`, scenarij kao za `T_seq`. Ubrzanje `S = T_seq / T_p`, efikasnost `E = S / p`. Najbolje izmjereno po veličini (kolona `omp` je iz prvog mjerenja, [omp_summary](p1.bench/results/omp_summary.csv); `T_seq` i ostale kolone iz mjerenja raspodjela, [omp_schedule](p1.bench/results/omp_schedule_summary.csv)):

| N | T_seq | `omp` | `omp-fused`, static | `omp-fused`, najbolja raspodjela |
|---|---|---|---|---|
| 256² | 1,01 ms | 1,47× (6 niti) | 2,09× (10) | **2,23×** (`guided`, 8 niti, 0,45 ms) |
| 512² | 3,40 ms | 2,10× (10) | 2,68× (12) | **2,73×** (`dynamic,4`, 12 niti, 1,25 ms) |
| 1024² | 12,4 ms | 1,25× (4) | 1,71× (4) | **1,77×** (`dynamic,4`, 4 niti, 7,0 ms) |
| 2048² | 58,9 ms | 1,38× (2) | 2,05× (4) | **2,05×** (`dynamic,4`, 4 niti, 28,8 ms) |

`omp-fused` s `guided` raspodjelom, po broju niti (S / E):

| N | 2 | 4 | 6 | 8 | 10 | 12 |
|---|---|---|---|---|---|---|
| 256² | 1,54 / 0,77 | 1,92 / 0,48 | 2,12 / 0,35 | **2,23** / 0,28 | 2,08 / 0,21 | 1,99 / 0,17 |
| 512² | 1,52 / 0,76 | 2,07 / 0,52 | 2,28 / 0,38 | 2,65 / 0,33 | **2,67** / 0,27 | 2,57 / 0,21 |
| 1024² | 1,62 / 0,81 | **1,73** / 0,43 | 1,73 / 0,29 | 1,64 / 0,21 | 1,59 / 0,16 | 1,56 / 0,13 |
| 2048² | 1,90 / 0,95 | **2,04** / 0,51 | 2,03 / 0,34 | 1,76 / 0,22 | 1,88 / 0,19 | 1,85 / 0,15 |

Sirovi podaci i sažeci: [omp](p1.bench/results/omp_summary.csv) (prvo mjerenje), [omp_fused](p1.bench/results/omp_fused_summary.csv) (`omp` vs `omp-fused`), [omp_schedule](p1.bench/results/omp_schedule_summary.csv) (raspodjele). Svaka tabela/sažetak ima vlastiti `T_seq` iz iste sesije; između sesija se `T_seq` razlikuje do ~5 %. Rasipanje višenitnih mjerenja je veće nego kod `seq` (često 10–30 %), jer niti nisu vezane za jezgra (vidi ispod), pa se navode medijani.

### Granice mašine ([micro_limits.cpp](p1.bench/micro_limits.cpp), [rezultati](p1.bench/results/micro_limits.txt))

| Mjerenje | 1 nit | 12 niti |
|---|---|---|
| čisto računanje (sqrt/div, bez memorije), `static` / `dynamic` | 1× | 6,4× / 7,8× |
| propusnost RAM-a (triad, 3 × 64 MB) | 14,0 GB/s | 16,0 GB/s (najviše 17,8 na 4 niti) |
| prazna paralelna regija (fork + join) | 5 µs | 46 µs |
| barijera unutar regije | ~0 | 48 µs |

### Zaključci

1. **Velike mreže (1024², 2048²) ograničava RAM.** Stanje simulacije je 52 MB odnosno 208 MB, a jedna nit već uzme ~14 od ~16–18 GB/s. Više niti ne može donijeti više od ~2×; najbolje je 2–4 niti, a s više niti postaje sporije (niti se takmiče za memoriju). Jedini način da se ide dalje je **manje prolazaka kroz memoriju**: zato `omp-fused` (3 prolaza umjesto 7) daje 1,3–1,4× više od `omp` upravo na ovim veličinama (ista sesija, [omp_fused](p1.bench/results/omp_fused_summary.csv)).
2. **Male mreže (256²) ograničava sinhronizacija.** libgomp na Windowsu (MinGW) čeka na barijeri preko OS semafora: barijera košta skoro koliko i cijela regija (8–48 µs, linearno s brojem niti), a `OMP_WAIT_POLICY=active`, `GOMP_SPINCOUNT` i `OMP_PROC_BIND` ne mijenjaju ništa (affinity nije podržan). Na 256² je cijeli korak ~1 ms, pa je ~7 tačaka sinhronizacije u `omp` velik dio vremena. U `omp` verziji kiša i isparavanje traju po ~45 µs, prema 3,5 µs u `seq`: čist overhead. Zato je za `omp-fused` bitan **manji broj barijera**, a ne samo jedna regija (jedna regija s istim barijerama ne bi pomogla).
3. **Hibridni CPU: plafon je ~6–8×, ne 12×.** E-jezgra su ~2× sporija od P-jezgara, a čip od 15 W ne drži punu frekvenciju na svim jezgrima. Uz `static` raspodjelu brže niti čekaju sporije; `guided`/`dynamic,4` to ublažavaju na mrežama koje staju u keš (256², 4 niti: `static` 1,47×, `guided` 1,92×). Na 1024²/2048² raspodjela ne mijenja ništa, jer ograničava memorija. `dynamic,1` je uglavnom najgori (dodjela red po red).
4. **Cijena OpenMP-a s 1 niti:** `omp`/`omp-fused` s 1 niti su 0–22 % sporiji od `seq` na 256²–1024² (regije, `schedule(runtime)`, složenija spojena petlja). Spajanje se isplati tek s više niti.
5. **Najbolje ukupno (bez SIMD-a):** `omp-fused` + `guided` ili `dynamic,4`, s 8–12 niti za male mreže i 4 niti za velike. DLL je to koristio do SIMD laba; sada koristi istu podjelu, ali sa AVX2 po redu (vidi [SIMD vektorizacija](#simd-vektorizacija-avx2)).

Moguće dalje: vlastita barijera s aktivnim čekanjem (spin) umjesto libgomp-ove (najviše bi pomogla 256²/512²), SIMD unutrašnje petlje, te blokovska (tiled) obrada da se manje čita iz RAM-a na velikim mrežama. (SIMD i protočna obrada kroz cache su urađeni, vidi sljedeću sekciju.)

## SIMD vektorizacija (AVX2)

Detaljno: [p1.docs/lab4_OpenMP/PRS_SIMD.pdf](p1.docs/lab4_OpenMP/PRS_SIMD.pdf). Sve verzije daju **bit-identičan** rezultat kao `seq` (svih 10 polja, bit po bit, [p1.tests/test_simd.cpp](p1.tests/test_simd.cpp)).

### Šta kompajler sam radi

GCC `-O3 -mavx2` je u sekvencijalnom kodu vektorizovao samo **2 od 20 petlji** (kiša i isparavanje, [p1.bench/results/vec_seq.txt](p1.bench/results/vec_seq.txt)). Sve ostale odbija s `unsupported control flow`: rubovi mreže (`if (x > 0)`), grana erozija/depozicija i uslovno dijeljenje. Izvještaj pravi [p1.bench/vec_report.ps1](p1.bench/vec_report.ps1).

### Dvije SIMD varijante

1. **`#pragma omp simd`** ([KernelsSimd.cpp](p1.src/KernelsSimd.cpp)). Matematika ćelije je prepisana bez grananja ([CellOps.h](p1.src/CellOps.h)): dijeli se uvijek, a rezultat se bira (`?:`); erozija i depozicija (i grana sa stijenom) računaju obje strane. Rubni stupci i redovi su skalarni, unutrašnjost reda (`x = 1..W-2`) je `omp simd` petlja. Uz to je potreban `-fno-trapping-math` (samo za SIMD fajlove): uz zadani `-ftrapping-math` GCC i množenje u jednoj grani `?:` smatra mogućim FP izuzetkom i ne smije ga izračunati unaprijed. To ne mijenja nijednu vrijednost (nije `-ffast-math`). Rezultat: vektorizovano svih 8 ciljanih petlji, 8 float-ova po instrukciji ([vec_simd.txt](p1.bench/results/vec_simd.txt)).
2. **Ručni AVX2 intrinsics** ([KernelsAvx2.cpp](p1.src/KernelsAvx2.cpp)): isti raspored, `__m256`, izbor preko `blendv`. Bit-identičnost: bez FMA (`-mavx2` bez `-mfma`, `-ffp-contract=off`), isti redoslijed sabiranja, `std::max(a,b)` = `_mm256_max_ps(b,a)`, poređenja `_CMP_*_OQ`.

AVX2 kod je samo u fajlovima prevedenim s `-mavx2`; ostatak biblioteke je običan x86-64, a AVX2 se poziva tek kad provjera pri pokretanju ([Cpu.h](p1.include/erosion/Cpu.h)) potvrdi da ga procesor ima. Inače `avx2` → `simd` (SSE2) → `seq`. Provjereno je da AVX2 objekti izvoze samo svoje funkcije (nijedna dijeljena inline kopija ne može završiti u kodu za stari procesor).

### Spajanje s nitima

SIMD kerneli rade po redovima ([RowKernels.h](p1.src/RowKernels.h)), pa ih spojeni OpenMP korak (jedna regija, 2 barijere) poziva za svaki red: `omp-fused-simd` / `omp-fused-avx2`. Za velike mreže `omp-pipe-simd` / `omp-pipe-avx2` rade **protočno**: svaka nit u svom bloku redova računa fluks reda y pa odmah transport, vodu i eroziju reda y−1, pa se fluks, `b`, `d` i udio sedimenta čitaju iz L2 cachea umjesto iz RAM-a (granični redovi blokova se računaju prije barijere). Stijena `r` se upisuje samo gdje se mijenja (maskirani upis).

### Rezultati

Ubrzanje prema `seq` iz iste sesije, medijan 5 pokretanja, punjač, "Best performance" ([simd_summary.csv](p1.bench/results/simd_summary.csv), protočno: [simd_pipe_summary.csv](p1.bench/results/simd_pipe_summary.csv)):

| N | `simd` (1 nit) | `avx2` (1 nit) | samo OpenMP (najbolje) | SIMD + niti (najbolje) |
|---|---|---|---|---|
| 256² | 6,33× | 5,95× | 2,57× | **7,96×** (`omp-fused-avx2`, 2 niti, 0,187 ms) |
| 512² | 4,14× | 4,30× | 3,33× | **8,45×** (`omp-fused-avx2`, 8 niti, guided, 0,601 ms) |
| 1024² | 1,51× | 1,57× | 2,02× | **3,01×** (`omp-pipe-simd`, 2 niti, 4,97 ms) |
| 2048² | 1,29× | 1,32× | 2,11× | **2,86×** (`omp-pipe-simd`, 4 niti, 21,5 ms) |

1. **Na malim mrežama SIMD daje više od niti:** jedna AVX2 nit (6×) je brža od najboljeg OpenMP rezultata (2,6×, 10 niti); dijeljenje, koje je bilo usko grlo (VTune: FP divider 52 %), sada ide po 8.
2. **Ručni AVX2 ≈ `omp simd`:** razlika je u granicama šuma. Kad je kod pripremljen (bez grana i uslovnog dijeljenja), kompajler vektorizuje jednako dobro, a `omp simd` je kraći i prenosiv.
3. **Velike mreže ograničava RAM:** spojeni korak prenosi ~28 float-ova (112 B) po ćeliji; na 2048² to je 470 MB po koraku, uz ~16 GB/s ≈ 29 ms, a izmjereno je 27–29 ms. Pomaže samo manje čitanja iz RAM-a: spajanje faza (`ompfavx1` 2,0× prema `avx2` 1,3× na 2048²) i protočna obrada kroz cache (dodatnih −20 do −30 % na 1024²/2048²).
4. **Niti uz SIMD:** na 256² su najbolje 2 niti (oba P-jezgra); s više niti dodaju se E-jezgra (2× sporija) i barijere (8–48 µs) na korak od ~0,2 ms, pa je 8 niti sporije (0,29 ms) od 2 (0,19 ms).

DLL (`prs_erosion_set_threads`) bira najbržu varijantu sam: 1 nit = `avx2`, više niti = `omp-fused-avx2` + guided, a od 1024² naviše `omp-pipe-avx2`. Renderer koristi zadano 2 niti (256²).

Apsolutna vremena u ovoj sesiji su ~45 % veća nego u ranijim (seq 256²: 1,49 ms prema 0,97); provjereno je da je seq iz commita prije SIMD-a jednako brz kao sadašnji, pa je to stanje mašine, a ubrzanja (ista sesija) važe.

## Generator terena (slajderi)

Detaljno: [p1.docs/lab5_generator_terena/PRS_generator_terena.pdf](p1.docs/lab5_generator_terena/PRS_generator_terena.pdf). Početni teren se ne uzima iz enginea nego ga pravi naša biblioteka ([Landform.h](p1.include/erosion/Landform.h), [LandformCell.h](p1.src/LandformCell.h)), a izgled se bira slajderima: **planine, ravnice, doline, uvale (krš), hrapavost, veličina oblika, iskrivljenje**. Visina svake ćelije zavisi samo od `(x, y)`, sjemena i slajdera, pa je generator potpuno paralelan (nema susjeda ni barijera) i ne zavisi od rezolucije (isti teren na 256² i 1024², samo gušće uzorkovan).

Slojevi (svaki sloj ima svoj šum i svoje sjeme):

| Sloj | Šum | Slajder |
|---|---|---|
| osnova | fBm, 5 oktava | hrapavost (persistence 0,30–0,58) |
| iskrivljenje koordinata | fBm, 3 oktave | iskrivljenje |
| planine (grebeni) | ridged multifractal, 5 oktava, maska fBm | planine (udio i visina) |
| ravnice | maska fBm → visina se vuče prema ravnom nivou (ostaje 12 % reljefa) | ravnice |
| doline | `|fBm|` blizu nule = korito, dubina raste s visinom | doline (širina i dubina) |
| uvale | Worley 3×3, ravno dno | uvale |

Visine su apsolutne (bez normalizacije po mapi), pa slajder mijenja samo ono što mu pripada. Rezultat je isti bit po bit za skalarni kod, SIMD i 1–12 niti ([p1.tests/test_landform.cpp](p1.tests/test_landform.cpp)).

### Paralelizacija

- **OpenMP:** `parallel for schedule(dynamic, 2)` po redovima (redovi s planinama i uvalama su skuplji od ravnica).
- **SIMD:** red je `#pragma omp simd` petlja ([LandformSimd.cpp](p1.src/LandformSimd.cpp)), AVX2 = 8 ćelija po instrukciji, SSE2 = 4; AVX2 se uključuje tek kad ga procesor ima ([Cpu.h](p1.include/erosion/Cpu.h)).
- GCC petlju u početku nije vektorizovao. Smetali su: `?:` (prepisano u izbor maskom), `0 - ((h >> k) & 1)` (GCC to vraća u `bool`, prepisano u `(int)(h << (31-k)) >> 31`), poređenje u `floor` (zamijenjeno pomakom znaka), te izlazni `float*` koji može pokazivati na strukturu konstanti (lokalna kopija). Bit-identičnost: bez FMA (`-ffp-contract=off`), isti redoslijed operacija, ista `inline` funkcija ćelije u oba prevođenja.
- **Zamka:** GCC `-O3` je i "skalarnu" referencu sam vektorizovao (SSE2, 4 ćelije), pa je SIMD izgledao samo 2,5× brži. Referenca sada ima `#pragma GCC novector`, i tek tada se vidi pravo ubrzanje (6,3×).

### Rezultati

i7-1355U (2 P + 8 E jezgra, 12 niti), punjač, "Best performance", ostale aplikacije zatvorene. Varijante se izvode naizmjenično, 1 nit je vezana za CPU 0 (P-jezgro); svako pokretanje je najbolje od 5 generisanja, u tabeli je medijan 5 pokretanja ([bench_landform.ps1](p1.bench/bench_landform.ps1), [landform.csv](p1.bench/results/landform.csv), [landform_summary.csv](p1.bench/results/landform_summary.csv)):

| N | `seq` (1 nit) | SIMD (1 nit) | samo OpenMP, 12 niti | SIMD + 12 niti |
|---|---|---|---|---|
| 256² | 30,3 ms | 4,69 ms (**6,45×**) | 4,80 ms (6,30×) | **1,11 ms (27,2×)** |
| 512² | 116,4 ms | 18,7 ms (**6,24×**) | 22,0 ms (5,29×) | **4,71 ms (24,7×)** |
| 1024² | 463,0 ms | 73,6 ms (**6,29×**) | 86,0 ms (5,38×) | **18,0 ms (25,7×)** |
| 2048² | 1892,5 ms | 303,5 ms (**6,24×**) | 358,8 ms (5,27×) | **68,8 ms (27,5×)** |

Dijelovi ćelije, ns po ćeliji, 1 nit na CPU 0 ([landform_micro.cpp](p1.bench/landform_micro.cpp), [landform_micro.txt](p1.bench/results/landform_micro.txt)):

| dio | skalarno | AVX2 | ubrzanje | SSE2 | ubrzanje |
|---|---|---|---|---|---|
| hash | 2,01 | 0,279 | 7,20× | 0,880 | 2,28× |
| šum (1 oktava) | 13,7 | 2,26 | 6,09× | 5,26 | 2,72× |
| uvale (Worley 3×3) | 44,4 | 6,77 | 6,56× | 19,4 | 2,54× |
| cijela ćelija | 425,8 | 67,2 | 6,34× | 166,8 | 2,64× |

1. **SIMD radi jednako na svim veličinama (6,2–6,5×)**, za razliku od erozije (1,3× na 2048²): generator po ćeliji radi ~400 ns računa i upisuje 4 B, pa RAM nikad nije usko grlo.
2. **Niti skaliraju umjereno (5,3–6,3× na 12 niti):** 2 P-jezgra su ~2× brža od 8 E-jezgara; efikasnost pada s 0,98 (2 niti) na 0,44–0,53 (12 niti).
3. **SIMD i niti se množe:** SIMD na 12 niti daje još 4,0–4,4× preko samih niti, ukupno ~25–27×. Generisanje 1024² traje 18 ms, pa renderer može ponovo generisati teren uživo dok se pomjera slajder.

CLI: `erosion_cli --terrain landform --mountains 0.8 --valleys 0.6 --karst 0.3 --gen-threads 0` (vidi [Build i pokretanje](#build-i-pokretanje)), C API: `prs_erosion_generate_terrain` (verzija 4, [prs_erosion.h](p1.include/prs_erosion.h)).

## Drugi dio: GPU (OpenGL compute shaderi)

Ista simulacija na grafičkoj kartici, da se mogu simulirati mnogo veći tereni (do 12288² = 151 milion ćelija na kartici s 12 GB). Folderi s prefiksom `p2.` (prvi dio je u `p1.`).

**Zašto OpenGL compute, a ne CUDA:** radi i na Intel UHD (laptop na kojem se razvija i testira) i na NVIDIA/AMD karticama, gradi se postojećim alatima (MSYS2 GCC, bez CUDA Toolkit-a i MSVC-a), a renderer već koristi OpenGL, pa simulacija i crtanje mogu dijeliti iste bafere na kartici (bez kopiranja preko procesora).

| Fajl | Šta |
|---|---|
| [p2.include/erosion_gpu/GpuSimulation.h](p2.include/erosion_gpu/GpuSimulation.h), [p2.src/GpuSimulation.cpp](p2.src/GpuSimulation.cpp) | `erosion::gpu::GpuSimulation`: isti interfejs kao `Simulation` (izvori, kiša četkicom, stijena, preuzimanje stanja), radi u trenutnom OpenGL kontekstu |
| [p2.src/GpuShaders.h](p2.src/GpuShaders.h) | Compute shaderi (GLSL 4.30), ugrađeni u program kao tekst |
| [p2.src/GlFunctions.h](p2.src/GlFunctions.h), [p2.src/GlContext.cpp](p2.src/GlContext.cpp) | OpenGL funkcije i skriveni kontekst preko WGL-a, bez vanjskih biblioteka |
| [p2.tests/test_gpu.cpp](p2.tests/test_gpu.cpp) | GPU prema CPU (seq), čuvanje vode i materijala, rubni slučajevi |
| [p2.apps/gpu_bench/main.cpp](p2.apps/gpu_bench/main.cpp) | Mjerenje na velikim mrežama, poređenje s CPU-om, provjera, test opterećenja, slike erodiranog terena |
| [p2.bench/](p2.bench/) | Paket za test na drugom računaru ([napravi_paket.ps1](p2.bench/napravi_paket.ps1), [paket_kolega/](p2.bench/paket_kolega/)) |

**Jedan korak = 2 dispatch-a** (+2 uz termalnu eroziju), svaka nit je jedna ćelija, grupa 32 × 8 niti:

1. kiša/izvori + fluks + udio sedimenta po jedinici fluksa (kiša se računa u letu i za susjede, pa ne treba poseban prolaz ni bafer),
2. transport sedimenta + voda + brzina + erozija/depozicija + isparavanje (sve što od susjeda čita samo fluks, udio i teren, koji se u ovom prolazu ne mijenjaju; kao prolaz C u `omp::stepFused`),
3. i 4. termalna erozija (dva prolaza, kao na CPU).

Između prolaza je `glMemoryBarrier`. Nema atomika ni redukcija: svaka nit piše samo svoju ćeliju. Teren i sediment imaju po dva bafera (ping-pong), a voda se piše na mjestu, jer drugi prolaz čita samo vodu svoje ćelije. Ukupno je 13 float polja, **52 B po ćeliji** na kartici (8192² = 3,3 GB, 12288² = 7,5 GB). Minimalni promet s memorijom kartice je ~128 B po ćeliji i koraku (svako polje pročitano/upisano jednom), pa je i na GPU-u usko grlo memorija, kao na CPU za velike mreže.

**Ispravnost.** GPU rezultat nije bit-identičan CPU-u (shader kompajler smije koristiti FMA, drugačiji `sqrt`/dijeljenje), pa testovi porede s tolerancijom: na 512², 300 koraka, sve uključeno, 99,9 % ćelija se razlikuje relativno manje od 3·10⁻⁵, a ukupan materijal za 6·10⁻¹¹. Provjereno je da testovi i `gpu_bench --validate` padaju na namjerno ubačenim greškama u shaderu (pogrešan susjed, znak, transport, 1 % drugačiji ugao talusa u samo jednom prolazu termalne erozije). 7 GPU testova (`erosion_gpu_tests`) bez GPU-a se preskaču.

**Mjerenje na laptopu** (Intel UHD, i7-1355U, režim Balanced, 100 koraka; [CSV](p2.bench/results/gpu_intel_uhd.csv), [ispis](p2.bench/results/gpu_intel_uhd_log.txt)):

| Mreža | GPU ms/korak | CPU ms/korak (`omp-pipe-avx2`, 12 niti) | Ubrzanje |
|---|---|---|---|
| 256² | 0,095 | 1,30 | 13,8× |
| 512² | 0,48 | 4,91 | 10,2× |
| 1024² | 6,6 | 10,0 | 1,5× |
| 2048² | 31,7 | 39,0 | 1,2× |
| 4096² | 142 | 209 | 1,5× |
| 8192² | 626 | 590 | 0,9× |

Intel UHD nema svoju memoriju: dijeli RAM s procesorom (~14–20 GB/s izmjereno), pa je od 1024² ograničen istim RAM-om kao i CPU verzija (na 8192² je čak malo sporiji, jer protočna CPU verzija čita manje). Mreže 256² i 512² (3 i 13 MB) stanu u keš i tu je 10–14× brži. Prava mjerenja su na **RTX 4070** (504 GB/s vlastite memorije, 12 GB): paket se pravi s `powershell -ExecutionPolicy Bypass -File p2.bench/napravi_paket.ps1` (`p2.bench/dist/PRS_GPU_test.zip`, ~0,5 MB). Na drugom računaru se pokrene dvoklikom na `pokreni.bat`, pa vrati zip s rezultatima. Paket radi 4 stvari: provjeru prema CPU-u, mjerenje 1024²–12288² (CPU do 8192²), 2 minute punog opterećenja na 8192² uz praćenje temperature i takta (`nvidia-smi`), i eroziju terena 8192² s BMP slikama. Uputstvo je u [p2.bench/paket_kolega/UPUTSTVO.txt](p2.bench/paket_kolega/UPUTSTVO.txt).

```sh
gpu_bench --validate --no-bench                         # GPU prema CPU, izlaz 1 ako se razlikuju
gpu_bench --sizes 1024,2048,4096,8192 --cpu --csv r.csv # mjerenje i ubrzanje
gpu_bench --no-bench --erode 3000 --erode-size 2048     # teren_2048.bmp, erozija_2048.bmp
```

## Odstupanja od Mei et al. 2007

| Šta | Mei et al. | Kod nas | Zašto |
|---|---|---|---|
| `Ks`, `Kd` | udio po koraku | brzina [1/s] × `dt` | rezultat ne zavisi od izbora `dt` |
| Kapacitet `C` | `Kc · sin α · \|v\|` | `× lmax(d)` (Šťava et al. 2008), `Kdmax = 0,5` | na ćelijama koje se isprazne u jednom koraku brzina je umjetno `l/dt` (vidi "Podešavanje parametara") |
| Transport sedimenta | semi-Lagrangian `s(x − v·Δt)` | **konzervativno kroz virtualne cijevi** (`--transport flux`, zadano); Mei-jeva metoda ostaje kao `--transport sl` | vidi ispod |

**Transport sedimenta.** Semi-Lagrangian advekcija rješava `∂s/∂t + v·∇s = 0`, dakle tretira vodu kao nestišljivu. U plitkoj vodi to ne vrijedi: tamo gdje se tok usporava i skuplja (dno padine, ulaz u jezero, `∇·v < 0`) sediment nestaje, a to su upravo mjesta gdje bi se trebao taložiti. Na fBm terenu 256² s kišom, nakon 5000 koraka:

| Metoda | Promjena ukupnog materijala | Promjena terena (min / max) |
|---|---|---|
| semi-Lagrangian (Mei) | **−19,8 %** | −70,3 / +31,6 |
| konzervativni kroz cijevi | **+1,2·10⁻⁷** | −29,4 / +21,2 |

### Podešavanje parametara: `Kdmax`

Formula za brzinu `u = ΔW / (l · d̄)` daje na ćelijama koje se isprazne u jednom koraku `|v| ≈ l / dt`. Mjerenje pokazuje da je to **artefakt, a ne fizika**: kad se `dt` prepolovi, udio mokrih ćelija s CFL > 0,5 skoro ne pada (za fizikalnu brzinu bi pao na pola), dakle brzina raste kao `1/dt`. Manji `dt` zato ne pomaže, a faktor dubine `lmax` (Šťava et al.) pomaže. fBm 256², kiša 0,02, 100 s simuliranog vremena; "jama" je ćelija niža za više od 1 od sva 4 susjeda:

| `Kdmax` | jame (dt = 0,02 / 0,01 / 0,005) | mokre ćelije s CFL > 0,5 | najdublja erozija |
|---|---|---|---|
| 0,1 | 191 / 258 / 259 | 26 % / 22 % / 16 % | −29 |
| **0,5** (zadano) | **31 / 39 / 28** | 50 % / 46 % / 39 % | −25 |
| 1,0 | 29 (dt = 0,02) | 60 % | −23 |

Uz `Kdmax = 0,5` erozija se skuplja u jasne kanale umjesto da se razlije po padini, a rezultat praktično ne zavisi od `dt`, što potvrđuje i skaliranje `Ks`/`Kd` s `dt`.

### Transport sedimenta

Konzervativni transport šalje susjedu isti udio sedimenta kao i vode (isti fluks iz faze 2), pa se masa čuva do greške zaokruživanja, a sediment se taloži nizvodno. Kao i update vode, to je stencil s 4 susjeda (gather, bez konflikta pisanja), pa se jednako dobro paralelizuje. Semi-Lagrangian ostaje u kodu za poređenje, a njegov nepravilan pristup memoriji je zanimljiv za SIMD/OpenMP analizu.

### Stijena (bedrock)

Proširenje u odnosu na Mei et al., po uzoru na slojeviti teren (Beneš i Forsbach 2001; Šťava et al. 2008). Uz visinu terena `b` mreža ima i polje `r`, visinu vrha stijene. Između njih je sloj tla debljine `b − r`:

```
erozija želi:  Δ = Ks·dt·(C − s)
ima tla (Δ < b − r):   b −= Δ,  s += Δ
nema dovoljno tla:     iz stijene se uzima (Δ − (b − r)) · rockErodibility
                       b i r se spuštaju na novu visinu stijene, s raste za odneseno
```

- `rockErodibility = 0` (zadano): stijena se ne može erodirati. Gdje je `r = b` (gola stijena), voda teče, a dno se ne mijenja, pa tako nastaje stalno riječno korito.
- `rockErodibility` između 0 i 1: stijena se erodira toliko puta sporije od tla (npr. 0,05 = 20× sporije), pa rijeka polako usijeca kanjon.
- Depozicija ne mijenja `r`: nataloženi materijal je novo tlo iznad stijene i može se ponovo odnijeti.
- Uvijek vrijedi `b ≥ r`, a ukupni materijal se i dalje čuva.
- Dok stijena nije zadana (`r = kNoBedrock`), rezultati su bit-identični verziji bez stijene; to provjerava [p1.tests/test_golden.cpp](p1.tests/test_golden.cpp).

Stijena se zadaje funkcijama iz [Bedrock.h](p1.include/erosion/Bedrock.h), poslije terena: `setBedrockUniformSoil` (isti sloj tla svuda), `setBedrockFromSoilDepth` (debljina tla po ćeliji), `setBedrockLevel` (stijena do zadane visine) i `setBedrockHeights` (proizvoljna mapa). Sve garantuju `r ≤ b`.

**Scenarij „rijeka"** (`setupRiverValley`, u CLI-ju `--scenario river`): dolina koja pada prema dnu mreže, s vijugavim koritom čije su dno i obale gola stijena, izvorom na vrhu i bazenom na dnu. Rubovi mreže su zatvoreni, pa se voda skuplja u bazenu u jezero; nivo se ustali kad isparavanje izjednači dotok (zapremina ≈ dotok / `Ke`). Na 256², nakon 10 000 koraka:

| | Najdublja erozija | Odneseno (zapremina) |
|---|---|---|
| korito od stijene | 0 u koritu; izvan njega do −1,5 (cijeli sloj tla) | 1,1·10³ |
| bez stijene (`--no-bedrock`) | **−11,8** | 1,1·10⁴ |

Sa stijenom se korito ne mijenja. Tlo je odneseno do stijene samo na dva mjesta izvan korita: uz vanjsku obalu jedne krivine, gdje se voda prelijeva, i na ušću, odakle se taloži u jezeru. Bez stijene se ista rijeka usijeca duž cijelog toka.

Ćelija čita i piše samo vlastito `r`, pa kernel erozije nema novih zavisnosti između ćelija (važno za OpenMP/SIMD).

### Termalna erozija (odronjavanje)

Hidraulička erozija sama pravi **uske, duboke kanale** širine 1–3 ćelije: gdje voda malo više teče, više erodira, pa tu teče još više, a ništa ne obrušava strme stranice kanala. Model vode uz to šalje vodu samo prema 4 susjeda, pa se kanali lako "zaključaju" u kolone mreže. Zato je dodana termalna erozija (Musgrave et al. 1989; Olsen 2004): gdje je nagib prema nekom od **8 susjeda** veći od ugla talusa, dio tla sklizne niže.

```
višak prema susjedu k:   e_k = max(0, (b − b_k) − dist_k · tan(talus))      dist_k = l ili l·√2
odneseno iz ćelije:      min(tlo, Kt·dt · max_k e_k / 2)                    tlo = b − stijena
raspodjela susjedima:    proporcionalno e_k
```

- Dva prolaza (udio po jedinici viška, pa gather), kao konzervativni transport: nema konflikta pisanja, materijal se čuva, a OpenMP verzije su bit-identične (`omp-fused` dobija prolaze D1 i D2 u istoj regiji). Formula je samo na jednom mjestu: [p1.src/ThermalCell.h](p1.src/ThermalCell.h).
- Klizi samo tlo iznad stijene; gola stijena ostaje (stalna korita i litice).
- Parametri: `Params::thermalEnabled` (zadano **isključeno**, da golden test i `T_seq` ostanu isti), `talusAngleDeg = 33°`, `thermalRate = 1/s`. CLI: `--thermal`, `--talus DEG`, `--thermal-rate K`; C API (verzija 3): polja `thermalEnabled`, `talusAngleDeg`, `thermalRate`. Renderer je uključuje.

fBm 256², kiša 0,005 i isparavanje 0,015 (kao u rendereru), 20 000 koraka; "izbrazdanost" je prosječan |Laplacian| terena (zakrivljenost na razmaku jedne ćelije), poređen s početnim terenom:

| | izbrazdanost | najdublji usjek | ms/korak (`omp-fused`, 8 niti) |
|---|---|---|---|
| bez stijene | **+389 %** | −34,4 | 0,49 |
| bez stijene + termalna | −59 % | −20,2 | 0,88 |
| tlo 1,0 iznad stijene | +50 % | −1,0 | 0,56 |
| tlo 1,0 + termalna | **+4,5 %** | −1,0 | 1,16 |

Termalna erozija uklanja mrežu uskih kanala (a obruši i najstrmije padine početnog terena), uz cijenu oko 2× sporijeg koraka: ima 8 susjeda i dva dodatna prolaza.

### Prigušenje talasa

Mei-jev virtual pipe model **nema nikakvo prigušenje**: fluks se samo ubrzava razlikom visina, pa talasi u jezerima nikad ne zamru, a voda zbog inercije "preskače" i penje se uz padine. Uz kišu bez isparavanja teren se puni i nastaju duboka jezera, i tada se pojavi povratna sprega: talasi daju lažnu brzinu u mirnoj vodi → ta brzina erodira i taloži dno → svaka promjena dna odmah pomjeri površinu (`h = b + d`) → novi talasi. Površina postaje nazubljena ("piramide" koje skakuću), i to sve više s vremenom. Manji `dt` ne pomaže (nije nestabilnost koraka); bez erozije je voda mirna.

**Prvi pokušaj, obično trenje** (stari fluks se svaki korak smanji) smirio je jezera, ali je usporio i svu tekuću vodu: trenje ograničava brzinu toka, pa se kod jakog izvora voda gomilala u brdo (14,7 m kod izvora rijeke, umjesto 0,64) i sporo se slivala. Zato je zamijenjeno.

**Rješenje: prigušenje samo protiv nagiba** ([p1.src/PipeFlux.h](p1.src/PipeFlux.h)). Stari fluks se pomnoži s `max(0, 1 − fluxDamping·dt)` samo kad razlika visina djeluje **protiv** toka (`a < 0`): to je upravo ljuljanje talasa i penjanje uzbrdo. Voda koja teče niz nagib se ne usporava. `Params::fluxDamping` je po defaultu **0** (bit-identično Mei-ju, golden test isti); CLI `--damping F`, C API `PrsErosionParams.fluxDamping`; renderer koristi **1,0**.

fBm 256², erozija + termalna. Rijeka: scenarij `river`, izvor 2,0, bez kiše, 100 s (dubina vode kod izvora i najdalji red do kojeg je voda stigla). Jezero: kiša 0,01, **isparavanje 0**, 400 s, nazubljenost površine (prosjek `|h − prosjek 4 susjeda|`) u vodi dubljoj od 2:

| | dubina kod izvora | doseg rijeke | jezero: nazubljenost |
|---|---|---|---|
| bez prigušenja (Mei) | 0,64 | 249 | **1,80** i raste |
| obično trenje 0,5 (odbačeno) | **14,7** | 205 | 0,001 |
| **prigušenje protiv nagiba 1,0** | 1,81 | **249** | **0,004** |
| prigušenje protiv nagiba 3,0 | 2,59 | 249 | 0,005 |

Uz 1,0 rijeka stiže jednako daleko i jednako brzo kao bez prigušenja, a jezero je mirno. Kod izvora je voda malo dublja nego u Mei-ju jer se više ne penje uz obale korita. Testovi: šahovski talas na ravnom bazenu nestaje, a front vode koja se sliva iz stuba ide jednako brzo kao bez prigušenja ([p1.tests/test_step2_water.cpp](p1.tests/test_step2_water.cpp)).

### Ograničenje brzine (Froude)

Ćelija s tankim slojem vode se u pipe modelu isprazni u jednom koraku, pa formula `u = ΔW / (l · d̄)` daje brzinu ≈ `l/dt` (**100** uz `l = 2`, `dt = 0,02`) za sloj od nekoliko centimetara. Kapacitet nošenja raste s brzinom, pa takav sloj kiše na padini odnese cijelo tlo za sekundu, a voda nosi sedimenta koliko pola svoje zapremine. Sav taj materijal završi u udolinama: na fBm 256² s kišom 0,01 i isparavanjem 0,2 je za 250 s na 12 % mape više od 2 m naslaga (najviše +16 m), pa se doline zatrpaju do ravne "plaže" koja izgleda kao da voda raste. `Kdmax` (faktor dubine) to samo ublažava.

Zato je dodano ograničenje `|v| ≤ maxFroude · √(g · d̄)` ([p1.src/PipeFlux.h](p1.src/PipeFlux.h)): `√(g·d)` je brzina talasa u vodi dubine `d`, a prirodni tokovi rijetko idu brže od toga (Froudeov broj ~1). Ograničenje mijenja samo brzinu koju koriste erozija, SL transport i prikaz; **tok vode (fluks) ostaje isti**. `Params::maxFroude` je po defaultu 0 (bez ograničenja, bit-identično Mei-ju); CLI `--froude F`, C API `PrsErosionParams.maxFroude`; renderer koristi 1,0.

Isti teren (tlo 1,0, termalna, prigušenje 1), 250 s:

| | kiša 0,005, isp. 0,015: naslage > 2 m / najviše | kiša 0,01, isp. 0,2: naslage > 2 m / najviše | najveća brzina |
|---|---|---|---|
| bez ograničenja | 12,4 % / +15,2 | 12,2 % / +16,2 | 100 |
| **Froude 1** | 6,0 % / +9,6 | 5,7 % / +10,4 | 4–5 |
| Froude 2 | 6,5 % / +10,0 | 6,1 % / +10,8 | 7–9 |

**Zašto se ne vidi potok između dva jezera.** Uz kišu 0,005 voda se sliva niz padine kao sloj tanji od 2 cm raširen po cijeloj padini (samo 1–5 % mape ima vodu dubine između 2 i 20 cm; ostalo je ili jezero ili tanje od 2 cm), pa ga prag prikaza (`Min visible depth`, 0,2) ne crta, a ni niži prag ne bi pokazao potok. Uz to Mei-jevo isparavanje je proporcionalno dubini (jezero od 10 m gubi 15 cm/s uz `Ke = 0,015`), pa jezero nikad ne napuni udolinu do preliva i ostaje zatvoreno. Isprobano je i ograničenje isparavanja (najviše `E` po sekundi, kao stvarno isparavanje po površini): jezera postaju veća i spajaju se (najveća skupina vode 10 % → 15–17 %), ali jasni potoci i dalje ne nastaju, a uz zatvorene rubove se mapa polako puni; zato nije zadržano. Pravi potok nastaje uz izvor vode (scenarij rijeke).

## Način rada

Svaki korak se provjerava prije sljedećeg:
- **Mirno jezero** (ravan teren s vodom) mora ostati mirno, tj. brzina ≈ 0.
- **Ukupna masa vode** (bez kiše i isparavanja) mora ostati konstantna, do greške zaokruživanja.
- **Ukupna masa materijala** (teren + sediment) mora ostati konstantna.
- Visina vode nikad ne smije postati negativna.
- **Dam-break test** (pucanje brane): kvalitativno se poredi sa očekivanim talasom.
- OpenMP verzija mora dati **bit-identičan** rezultat kao sekvencijalna, za svaki broj niti i svaku raspodjelu ([p1.tests/test_omp.cpp](p1.tests/test_omp.cpp)). SIMD verzija će se porediti do tolerancije `1e-5`, jer FMA i drugačiji redoslijed operacija mijenjaju zadnji bit.

Sve razvijamo na maloj mreži (256²), a konačna mjerenja radimo na velikim.

## Rječnik pojmova

- **Shallow-water jednačine (Saint-Venant)**: pojednostavljene jednačine fluida za slučaj kad je dubina vode mnogo manja od horizontalnih dimenzija.
- **Virtual pipe model**: svaka ćelija je povezana "cijevima" sa 4 susjeda, a fluks kroz cijev ubrzava razlika visina (voda + teren).
- **Heightmap**: 2D mreža visina terena.
- **Fluks**: količina vode koja u jednom koraku pređe iz ćelije u susjednu.
- **Kapacitet nošenja sedimenta (C)**: koliko sedimenta voda može nositi. Ovisi o brzini i nagibu: ako je sediment manji od C, dolazi do erozije, a ako je veći, do depozicije.
- **Semi-Lagrangian advekcija**: sediment u ćeliji se uzima iz tačke `x − v·Δt`, uz bilinearnu interpolaciju.
- **Termalna erozija**: odronjavanje materijala kad je nagib veći od ugla talusa.
- **CFL uslov**: ograničenje veličine vremenskog koraka da bi simulacija bila stabilna.
- **Double-buffering**: dva bafera (staro/novo stanje), tako da paralelne niti čitaju samo staro stanje.
- **Stencil**: obrazac računanja gdje nova vrijednost ćelije ovisi o njoj i njenim susjedima.
- **SoA / AoS**: Structure of Arrays / Array of Structures, raspored podataka u memoriji.
- **OpenMP, SIMD, AVX2, FMA**: paralelizacija po nitima, vektorske instrukcije, 256-bitni skup instrukcija, fused multiply-add.
- **Speedup / efikasnost**: `T_seq / T_par` i `speedup / broj_niti`.
