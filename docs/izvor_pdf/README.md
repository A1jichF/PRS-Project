# Izvor za PRS_stijena_rijeka_DLL.pdf

- `make_figures.py <folder s PGM-ovima>` pravi slike 1 i 2 iz izlaza `erosion_cli`
  (rijeka sa i bez stijene, fBm s tankim tlom; komande su u poglavljima 4 i 5 PDF-a).
  Pravi PNG; ReportLab bez Pillow-a čita samo JPEG, pa su slike konvertovane u `fig_*.jpg`.
- `shot_*.jpg` su screenshotovi iz enginea i VTune-a.
- `make_pdf.py <izlaz.pdf>` pravi PDF (ReportLab, fontovi Arial i Consolas iz `C:\Windows\Fonts`):

```powershell
python docs\izvor_pdf\make_pdf.py docs\PRS_stijena_rijeka_DLL.pdf
```
