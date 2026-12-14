<#
.SYNOPSIS
  Mjerenje SIMD verzija (lab SIMD): seq, simd, avx2 (1 nit) i spojeni
  OpenMP korak bez SIMD-a / s omp simd / s AVX2, za više brojeva niti.

.DESCRIPTION
  Omotač oko p1.bench\bench_omp.ps1 (isti scenarij, uslovi i format), s
  postavkama za ovaj lab:
    seq, simd, avx2         1 nit, vezano za CPU 0 (P-jezgro)
    ompfN, ompfsimdN, ompfavxN   N niti, static i guided raspodjela
  Sve u ISTOJ sesiji, isprepleteno, 5 ponavljanja, medijan.
  Sirovo: p1.bench\results\simd.csv, sažetak: p1.bench\results\simd_summary.csv.

  Ostali parametri se prosljeđuju (npr. -Repeats 3 -Sizes 256,512).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File p1.bench\bench_simd.ps1
  powershell -ExecutionPolicy Bypass -File p1.bench\bench_simd.ps1 -Repeats 1 -Sizes 256 -Threads 1,4
#>
param(
    [int]   $Repeats   = 5,
    [string]$Threads   = "1,2,4,6,8,10,12",
    [string]$Sizes     = "256,512,1024,2048",
    [string]$Schedules = "static;guided",
    [string]$OutCsv     = "p1.bench\results\simd.csv",
    [string]$SummaryCsv = "p1.bench\results\simd_summary.csv",
    [switch]$AllowBattery,
    [switch]$AllowBalanced
)

$ErrorActionPreference = "Stop"
$args2 = @{
    Repeats    = $Repeats
    Threads    = $Threads
    Sizes      = $Sizes
    Schedules  = $Schedules
    Backends   = "omp-fused,omp-fused-simd,omp-fused-avx2"
    Single     = "simd,avx2"
    OutCsv     = $OutCsv
    SummaryCsv = $SummaryCsv
}
if ($AllowBattery)  { $args2.AllowBattery  = $true }
if ($AllowBalanced) { $args2.AllowBalanced = $true }

& (Join-Path $PSScriptRoot "bench_omp.ps1") @args2
