# Izvor za PRS_stijena_rijeka_DLL.pdf

- `make_figures.py <folder s PGM-ovima>` pravi slike 1 i 2 iz izlaza `erosion_cli`
  (rijeka sa i bez stijene, fBm s tankim tlom; komande su u poglavljima 4 i 5 PDF-a).
  Pravi PNG; ReportLab bez Pillow-a čita samo JPEG, pa su slike konvertovane u `fig_*.jpg`.
- `shot_*.jpg` su screenshotovi iz enginea i VTune-a.
- `make_pdf.py <izlaz.pdf>` pravi PDF (ReportLab, fontovi Arial i Consolas iz `C:\Windows\Fonts`):

```powershell
python p1.docs\izvor_pdf\make_pdf.py p1.docs\lab2_stijena_DLL_VTune\PRS_stijena_rijeka_DLL.pdf
```

# Izvor za PRS_VTune_optimizacija.pdf

Samostalan PDF o fazi A: po dva VTune Hotspots runa prije i poslije optimizacije
(`p1.vtune/reports/ponovljeno_{prije,poslije}_{1,2}`). Brojke su upisane u skriptu.
`shot_opt_*.jpg` su isječci iz VTune GUI-ja (Summary tab) i uključuju se ako postoje.

```powershell
python p1.docs\izvor_pdf\make_pdf_optimizacija.py p1.docs\lab3_VTune_optimizacija\PRS_VTune_optimizacija.pdf
```

# Izvor za PRS_OpenMP.pdf

OpenMP paralelizacija: šta je urađeno, mjerenja, granice mašine i zaključci. Brojke se
čitaju direktno iz `p1.bench/results/omp_summary.csv`, `omp_fused_summary.csv`,
`omp_schedule_summary.csv` i `micro_limits.txt`, pa PDF uvijek odgovara commitovanim
mjerenjima. `shot_omp_threads.jpg` je screenshot scene u rendereru (slider *Threads*).

```powershell
python p1.docs\izvor_pdf\make_pdf_omp.py p1.docs\lab4_OpenMP\PRS_OpenMP.pdf
```

# Izvor za PRS_popravke_voda_erozija.pdf

Popravke poslije OpenMP laba (termalna erozija, shaderi, prigušenje talasa, ograničenje
brzine, objašnjenje za potoke). `fix_*.jpg` su screenshotovi iz renderera (problemi koje
je tim prijavio i stanje poslije popravke, lijevi UI panel odsječen) i mape iz mjerenja.
Brojke su iz mjerenja opisanih u README-u.

```powershell
python p1.docs\izvor_pdf\make_pdf_popravke.py p1.docs\lab4_OpenMP\PRS_popravke_voda_erozija.pdf
```

# Izvor za PRS_SIMD.pdf

SIMD (AVX2) vektorizacija, isti lab kao OpenMP (zato je PDF u `p1.docs/lab4_OpenMP/`).
Brojke se čitaju iz `p1.bench/results/simd_summary.csv`, `simd_pipe_summary.csv`,
`vec_seq.txt` i `vec_simd.txt`. Paleta grafikona je ista kao u `make_pdf_omp.py`
(provjerena validatorom; svaki grafikon ima tabelu s brojkama).

```powershell
python p1.docs\izvor_pdf\make_pdf_simd.py p1.docs\lab4_OpenMP\PRS_SIMD.pdf
```

# Izvor za PRS_generator_terena.pdf

Generator terena po oblicima reljefa (slajderi), SIMD + OpenMP. Brojke se čitaju iz
`p1.bench/results/landform_summary.csv` (`p1.bench/bench_landform.ps1`) i `landform_micro.txt`
(`build/landform_micro.exe`, AVX2 i SSE2 build). `lf_*.jpg` su predlošci odozgo iz
`make_landform_figures.py` (PNG konvertovan u JPEG), `shot_lf_*.jpg` screenshotovi renderera.

```powershell
python p1.docs\izvor_pdf\make_landform_figures.py build\erosion_cli.exe <folder>   # lf_*.png -> JPEG
python p1.docs\izvor_pdf\make_pdf_landform.py p1.docs\lab5_generator_terena\PRS_generator_terena.pdf
```

# Izvor za PRS_teksture_4K.pdf

4K foto teksture terena u Erosion sceni renderera (isti lab kao generator, zato je PDF u
`p1.docs/lab5_generator_terena/`). Brojke učitavanja se čitaju iz `p1.bench/results/texture_load.csv`,
kopije `opengl-forward-renderer/tools/erosion_textures/results/load_bench.csv`
(`ErosionTextureBench`, vidi PDF, sekcija 7). `tex_<sloj>.jpg` su isječci albedo tekstura iz
`opengl-forward-renderer/assets/textures/erosion` (gornji lijevi 1024², smanjen na 300 px),
`tex_*_procedural/textured.jpg` screenshotovi renderera (isti kao `docs/img/erosion_*.jpg` u forku).

```powershell
python p1.docs\izvor_pdf\make_pdf_textures.py p1.docs\lab5_generator_terena\PRS_teksture_4K.pdf
```

# Izvor za PRS_posmatrac.pdf

Posmatrač („čikica“) u Erosion sceni renderera (isti lab kao generator i teksture). Nema mjerenja,
samo opis. `obs_figure.jpg` i `obs_view.jpg` su iste slike kao `docs/img/erosion_observer_*.jpg`
u forku, `obs_preview.jpg` isječak screenshota s nišanom i plavim pregledom, `obs_ui.jpg` sekcija
*Observer* iz UI-ja.

```powershell
python p1.docs\izvor_pdf\make_pdf_observer.py p1.docs\lab5_generator_terena\PRS_posmatrac.pdf
```

# Izvor za PRS_kisa_cetkicom.pdf

Kiša ispod miša (četkica): C API verzija 5 i upotreba u Erosion sceni (isti lab). Nema
mjerenja; testovi su u `p1.tests/test_capi.cpp` (`capi_kisa_cetkicom_*`). `rain_brush.jpg` je ista
slika kao `docs/img/erosion_rain_brush.jpg` u forku, `rain_ui.jpg` sekcija *Rain brush* iz UI-ja.

```powershell
python p1.docs\izvor_pdf\make_pdf_rain.py p1.docs\lab5_generator_terena\PRS_kisa_cetkicom.pdf
```
