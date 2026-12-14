<#
.SYNOPSIS
  Mjerenje generatora oblika reljefa (erosion::generateLandform): skalarno,
  SIMD i OpenMP niti, ubrzanje i efikasnost.

.DESCRIPTION
  Za svaku veličinu mreže (256², 512², 1024², 2048²) pokreće erosion_cli
  s --terrain landform --steps 0 (samo generisanje, zadani slajderi):
    genseq     skalarno, 1 nit, vezano za CPU 0 (P-jezgro)   -> T_seq
    gensimd    SIMD (AVX2), 1 nit, vezano za CPU 0
    genseqN    skalarno, OpenMP s N niti (sva jezgra)
    gensimdN   SIMD + OpenMP s N niti (ono što koristi DLL / renderer)
  Svaki proces generiše teren -GenRepeat puta i upisuje NAJKRAĆE vrijeme
  (prvo generisanje plaća i pokretanje niti i prve pristupe memoriji); sažetak
  je medijan tih vremena preko -Repeats procesa.

  Za razliku od erozije (koja je ograničena memorijom: ~112 B po ćeliji po
  koraku), generator samo računa (~25 šumova po ćeliji, jedan upis), pa je
  ovo mjera čistog računskog ubrzanja SIMD-a i niti.

  Redoslijed je isprepleten (ponavljanje -> veličina -> varijanta), kao u
  bench_omp.ps1. Sirovi redovi idu u -OutCsv (dopisuju se), sažetak OVOG
  pokretanja u -SummaryCsv (prepisuje se):
    speedup    = T(genseq) / T          ukupno ubrzanje
    efficiency = speedup / p            (p = broj niti)
    S_simd     = T(gensimd) / T         ubrzanje od niti, uz SIMD u oba

  Uslovi: punjač, Windows način napajanja "Best performance", zatvorene
  ostale aplikacije (odbija bateriju i "Balanced", osim uz -AllowBattery /
  -AllowBalanced, samo za probu).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File p1.bench\bench_landform.ps1
  powershell -ExecutionPolicy Bypass -File p1.bench\bench_landform.ps1 -Repeats 1 -Sizes 256 -Threads 2,4
#>
param(
    [string]$Exe        = "build\erosion_cli.exe",
    [string]$OutCsv     = "p1.bench\results\landform.csv",
    [string]$SummaryCsv = "p1.bench\results\landform_summary.csv",
    [int]   $Repeats    = 5,
    [int]   $GenRepeat  = 5,
    [string]$Threads    = "2,4,6,8,10,12",
    [string]$Sizes      = "256,512,1024,2048",
    [long]  $SeqAffinity = 0x1,   # 1 nit: CPU 0 (P-jezgro na i7-1355U)
    [switch]$AllowBattery,
    [switch]$AllowBalanced
)

$ErrorActionPreference = "Stop"

$threadList = [int[]]@($Threads -split "[,\s]+" | Where-Object { $_ })
$sizeList   = [int[]]@($Sizes -split "[,\s]+" | Where-Object { $_ })

if (-not (Test-Path $Exe)) {
    throw "Ne postoji $Exe. Prvo: cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release; cmake --build build"
}

# ── Uslovi mjerenja (isto kao bench_omp.ps1) ────────────────────────────────
$battery = Get-CimInstance -Namespace root/wmi -ClassName BatteryStatus -ErrorAction SilentlyContinue |
           Select-Object -First 1
if ($battery -and -not $battery.PowerOnline -and -not $AllowBattery) {
    throw "Laptop je na bateriji: rezultati ne bi bili pouzdani. Ukljucite punjac (ili -AllowBattery za probu)."
}
$bestPerformance = "ded574b5-45a0-4f42-8737-46345c09c238"
$overlay = (Get-ItemProperty "HKLM:\SYSTEM\CurrentControlSet\Control\Power\User\PowerSchemes" `
            -ErrorAction SilentlyContinue).ActiveOverlayAcPowerScheme
if ($overlay -and $overlay -ne $bestPerformance -and -not $AllowBalanced) {
    throw "Nacin napajanja nije 'Best performance' (overlay $overlay). Postavite ga u Settings -> System -> Power (ili -AllowBalanced za probu)."
}
$powerMode = if ($overlay -eq $bestPerformance) { "best-performance" } else { "OTHER($overlay)" }

$numProcs   = [Environment]::ProcessorCount
$allCpuMask = ([long]1 -shl $numProcs) - 1
if ($env:OMP_NUM_THREADS) { Write-Warning "OMP_NUM_THREADS=$($env:OMP_NUM_THREADS) je postavljen; --gen-threads ga nadjacava." }

# Varijante: oznaka (ista kao ona koju erosion_cli sam upisuje), argumenti, affinity, p.
$variants = @(
    @{ Tag = "genseq";  Args = "--gen-backend seq --gen-threads 1";  Mask = $SeqAffinity; P = 1 },
    @{ Tag = "gensimd"; Args = "--gen-backend simd --gen-threads 1"; Mask = $SeqAffinity; P = 1 }
)
foreach ($n in $threadList) {
    if ($n -lt 2) { continue }  # 1 nit je genseq / gensimd
    $variants += @{ Tag = "genseq$n";  Args = "--gen-backend seq --gen-threads $n";  Mask = $allCpuMask; P = $n }
    $variants += @{ Tag = "gensimd$n"; Args = "--gen-backend simd --gen-threads $n"; Mask = $allCpuMask; P = $n }
}

New-Item -ItemType Directory -Force (Split-Path $OutCsv) | Out-Null
$tmpDir = Join-Path ([IO.Path]::GetTempPath()) "prs_bench_landform"
New-Item -ItemType Directory -Force $tmpDir | Out-Null
$exePath = (Resolve-Path $Exe).Path
function Resolve-Out([string]$p) {
    $full = if ([IO.Path]::IsPathRooted($p)) { $p } else { Join-Path (Get-Location) $p }
    [IO.Path]::GetFullPath($full)
}
$csvPath     = Resolve-Out $OutCsv
$summaryPath = Resolve-Out $SummaryCsv
$rowsBefore  = if (Test-Path $csvPath) { @(Import-Csv $csvPath).Count } else { 0 }

$total = $Repeats * $sizeList.Count * $variants.Count
$done  = 0
$t0    = Get-Date
Write-Host ("{0} pokretanja: {1} velicina x {2} varijanti x {3} ponavljanja ({4} generisanja po procesu); nacin napajanja: {5}" -f `
    $total, $sizeList.Count, $variants.Count, $Repeats, $GenRepeat, $powerMode)

foreach ($rep in 1..$Repeats) {
    foreach ($size in $sizeList) {
        foreach ($v in $variants) {
            # 8-bitni PGM: izlaz se upisuje poslije mjerenja, ali neka bude mali.
            $cliArgs = "--size $size --terrain landform --steps 0 $($v.Args) --gen-repeat $GenRepeat " +
                       "--8bit --out terrain.pgm --water-out water.pgm --gen-csv `"$csvPath`" --tag $($v.Tag)"
            $p = Start-Process -FilePath $exePath -ArgumentList $cliArgs -WorkingDirectory $tmpDir `
                               -NoNewWindow -PassThru -RedirectStandardOutput (Join-Path $tmpDir "out.txt")
            $null = $p.Handle  # bez ovoga je $p.ExitCode prazan nakon WaitForExit
            try { $p.ProcessorAffinity = [IntPtr]$v.Mask } catch { Write-Warning "Ne mogu postaviti affinity: $_" }
            $p.WaitForExit()
            if ($p.ExitCode -ne 0) { throw "erosion_cli nije uspio (kod $($p.ExitCode)) za $size^2, $($v.Tag)" }
            $done++
        }
        Write-Host ("  ponavljanje {0}/{1}, {2,4}^2 gotovo ({3}/{4}, {5:N0} s)" -f `
            $rep, $Repeats, $size, $done, $total, ((Get-Date) - $t0).TotalSeconds)
    }
}

# ── Sažetak ovog pokretanja ─────────────────────────────────────────────────
$rows = @(Import-Csv $csvPath | Select-Object -Skip $rowsBefore)
function Median([double[]]$v) {
    $s = $v | Sort-Object; $n = $s.Count
    if ($n % 2) { $s[[int][math]::Floor($n / 2)] } else { ($s[$n / 2 - 1] + $s[$n / 2]) / 2 }
}
$inv = [Globalization.CultureInfo]::InvariantCulture
function Num([double]$x, [int]$digits) { [math]::Round($x, $digits).ToString($inv) }

$summary = foreach ($size in $sizeList) {
    $bySize = @($rows | Where-Object { [int]$_.width -eq $size })
    $tSeq  = Median ($bySize | Where-Object { $_.tag -eq "genseq" }  | ForEach-Object { [double]$_.ms_min })
    $tSimd = Median ($bySize | Where-Object { $_.tag -eq "gensimd" } | ForEach-Object { [double]$_.ms_min })
    foreach ($v in $variants) {
        $r = @($bySize | Where-Object { $_.tag -eq $v.Tag })
        if ($r.Count -eq 0) { continue }
        $times  = $r | ForEach-Object { [double]$_.ms_min }
        $t      = Median $times
        $spread = (($times | Measure-Object -Maximum).Maximum - ($times | Measure-Object -Minimum).Minimum) / $t
        [pscustomobject][ordered]@{
            size         = $size
            tag          = $v.Tag
            threads      = $v.P
            simd         = $r[0].simd
            runs         = $r.Count
            ms           = Num $t 3
            spread_pct   = Num (100 * $spread) 1
            mcells_per_s = Num ($size * $size / ($t * 1e3)) 1
            speedup      = Num ($tSeq / $t) 2
            efficiency   = Num ($tSeq / $t / $v.P) 2
            S_simd       = if ($r[0].simd -ne "none") { Num ($tSimd / $t) 2 } else { "" }
            power_mode   = $powerMode
        }
    }
}

New-Item -ItemType Directory -Force (Split-Path $summaryPath) | Out-Null
$summary | Export-Csv -NoTypeInformation -Encoding ASCII $summaryPath

Write-Host ""
Write-Host "Medijan najkraceg vremena po procesu (speedup = T(genseq) / T, efficiency = speedup / p, S_simd = T(gensimd) / T):"
$summary | Format-Table size, tag, threads, simd, ms, spread_pct, mcells_per_s, speedup, efficiency, S_simd -AutoSize |
    Out-String | Write-Host
Write-Host "Sirovi rezultati: $OutCsv"
Write-Host "Sazetak:          $SummaryCsv"
