# Izvor za PRS_stijena_rijeka_DLL.pdf

- `make_figures.py <folder s PGM-ovima>` pravi slike 1 i 2 iz izlaza `erosion_cli`
  (rijeka sa i bez stijene, fBm s tankim tlom; komande su u poglavljima 4 i 5 PDF-a).
  Pravi PNG; ReportLab bez Pillow-a čita samo JPEG, pa su slike konvertovane u `fig_*.jpg`.
- `shot_*.jpg` su screenshotovi iz enginea i VTune-a.
- `make_pdf.py <izlaz.pdf>` pravi PDF (ReportLab, fontovi Arial i Consolas iz `C:\Windows\Fonts`):

```powershell
python docs\izvor_pdf\make_pdf.py docs\lab2_stijena_DLL_VTune\PRS_stijena_rijeka_DLL.pdf
```

# Izvor za PRS_VTune_optimizacija.pdf

Samostalan PDF o fazi A: po dva VTune Hotspots runa prije i poslije optimizacije
(`vtune/reports/ponovljeno_{prije,poslije}_{1,2}`). Brojke su upisane u skriptu.
`shot_opt_*.jpg` su isječci iz VTune GUI-ja (Summary tab) i uključuju se ako postoje.

```powershell
python docs\izvor_pdf\make_pdf_optimizacija.py docs\lab3_VTune_optimizacija\PRS_VTune_optimizacija.pdf
```

# Izvor za PRS_OpenMP.pdf

OpenMP paralelizacija: šta je urađeno, mjerenja, granice mašine i zaključci. Brojke se
čitaju direktno iz `bench/results/omp_summary.csv`, `omp_fused_summary.csv`,
`omp_schedule_summary.csv` i `micro_limits.txt`, pa PDF uvijek odgovara commitovanim
mjerenjima. `shot_omp_threads.jpg` je screenshot scene u rendereru (slider *Threads*).

```powershell
python docs\izvor_pdf\make_pdf_omp.py docs\lab4_OpenMP\PRS_OpenMP.pdf
```

# Izvor za PRS_popravke_voda_erozija.pdf

Popravke poslije OpenMP laba (termalna erozija, shaderi, prigušenje talasa, ograničenje
brzine, objašnjenje za potoke). `fix_*.jpg` su screenshotovi iz renderera (problemi koje
je tim prijavio i stanje poslije popravke, lijevi UI panel odsječen) i mape iz mjerenja.
Brojke su iz mjerenja opisanih u README-u.

```powershell
python docs\izvor_pdf\make_pdf_popravke.py docs\lab4_OpenMP\PRS_popravke_voda_erozija.pdf
```
