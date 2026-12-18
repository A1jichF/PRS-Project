# Izvor za PRS_GPU.pdf

GPU verzija simulacije (lab 6). Brojke se čitaju iz `p2.bench/results/gpu_intel_uhd.csv` i
`gpu_intel_uhd_log.txt`, pa PDF uvijek odgovara commitovanim mjerenjima. Oba fajla su izlaz jedne
komande (laptop, Intel UHD, i7-1355U, režim Balanced, punjač priključen):

```powershell
build\gpu_bench.exe --validate --sizes 256,512,1024,2048,4096,8192 --steps 100 --warmup 10 --cpu --cpu-max 8192 --cpu-steps 10 --csv p2.bench\results\gpu_intel_uhd.csv --log p2.bench\results\gpu_intel_uhd_log.txt
```

`gpu_teren_2048.jpg` i `gpu_erozija_2048.jpg` su slike iz
`build\gpu_bench.exe --no-bench --erode 4000 --erode-size 2048 --images <folder>`, BMP smanjen na
1000 px i spremljen kao JPEG (ReportLab bez Pillow-a čita samo JPEG). Brojke iz tabele namjerno
ubačenih grešaka (poglavlje 3) su iz ručnih pokretanja testova i `--validate` s izmijenjenim
`p2.src/GpuShaders.h` (izmjene su vraćene).

```powershell
python p2.docs\izvor_pdf\make_pdf_gpu.py p2.docs\lab6_GPU\PRS_GPU.pdf
```
