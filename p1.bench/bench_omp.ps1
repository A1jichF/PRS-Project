<#
.SYNOPSIS
  Mjerenje OpenMP verzije: ubrzanje i efikasnost za više brojeva niti.

.DESCRIPTION
  Za svaku veličinu mreže (256², 512², 1024², 2048²) pokreće erosion_cli
  (isti scenarij kao bench_seq.ps1: sloj vode 1 + kiša 0.02, puni korak):
    seq    sekvencijalna verzija, vezana za CPU 0 (P-jezgro)  -> T_seq
    omp1   OpenMP s 1 niti, vezana za CPU 0  -> cijena OpenMP-a bez paralelizma
    ompN   OpenMP s N niti, bez vezivanja (sva jezgra)
  za svaki izabrani backend (-Backends: omp = kernel po kernel, omp-fused =
  spojene faze, omp-fused-simd / omp-fused-avx2 = spojene faze + SIMD po
  redu; oznake ompN / ompfN / ompfsimdN / ompfavxN) i raspodjelu (-Schedules,
  oznaka npr. ompf8-dyn4; static nema sufiks).
    -Single simd,avx2: backendi s jednom niti (SIMD bez OpenMP-a), vezani za
  CPU 0 kao seq; oznake simd / avx2 (p1.bench/bench_simd.ps1).
  T_seq se mjeri U ISTOJ SESIJI kao paralelne verzije: između sesija je šum
  ±5–8 % i u nepromijenjenom kodu (p1.docs/lab2_stijena_DLL_VTune/VTune_sekvencijalna.md).

  Redoslijed je isprepleten (ponavljanje -> veličina -> varijanta), da sporo
  mijenjanje stanja mašine (temperatura, pozadinski procesi) jednako pogodi
  sve varijante, umjesto da npr. sva mjerenja s 12 niti padnu u lošiji period.

  Sirovi redovi idu u -OutCsv (dopisuju se), a sažetak OVOG pokretanja
  (medijani, ubrzanje S = T_seq / T_p, efikasnost E = S / p, po fazama)
  u -SummaryCsv (prepisuje se).

  Uslovi (kao za T_seq): punjač, Windows način napajanja "Best performance",
  zatvorene ostale aplikacije. Skripta odbija bateriju i "Balanced"
  (osim uz -AllowBattery / -AllowBalanced, samo za probu).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File p1.bench\bench_omp.ps1
  powershell -ExecutionPolicy Bypass -File p1.bench\bench_omp.ps1 -Repeats 3 -Threads 1,2,4,8 -Sizes 512,1024
  powershell -ExecutionPolicy Bypass -File p1.bench\bench_omp.ps1 -Backends omp,omp-fused -Schedules "static;dynamic,4"
#>
param(
    [string]$Exe        = "build\erosion_cli.exe",
    [string]$OutCsv     = "p1.bench\results\omp.csv",
    [string]$SummaryCsv = "p1.bench\results\omp_summary.csv",
    [int]   $Repeats    = 5,
    # string, ne int[]: uz "powershell -File" se "1,2,4" ne parsira kao niz.
    [string]$Threads    = "1,2,4,6,8,10,12",
    [string]$Sizes      = "256,512,1024,2048",
    [string]$Backends   = "omp",          # npr. "omp,omp-fused,omp-fused-avx2"
    [string]$Single     = "",             # npr. "simd,avx2" (1 nit, vezano za CPU 0)
    [string]$Schedules  = "static",       # npr. "static;dynamic,4;guided" (odvojeno sa ;)
    [long]  $SeqAffinity = 0x1,   # seq i omp1: CPU 0 (P-jezgro na i7-1355U)
    [switch]$AllowBattery,
    [switch]$AllowBalanced
)

$ErrorActionPreference = "Stop"

$threadList = [int[]]@($Threads -split "[,\s]+" | Where-Object { $_ })
$sizeList   = [int[]]@($Sizes -split "[,\s]+" | Where-Object { $_ })
$backendList  = @($Backends -split "[,\s]+" | Where-Object { $_ })
$scheduleList = @($Schedules -split "[;\s]+" | Where-Object { $_ })  # zarez je dio "dynamic,4"
$singleList   = @($Single -split "[,\s]+" | Where-Object { $_ })

if (-not (Test-Path $Exe)) {
    throw "Ne postoji $Exe. Prvo: cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release; cmake --build build"
}

# ── Uslovi mjerenja ─────────────────────────────────────────────────────────
$battery = Get-CimInstance -Namespace root/wmi -ClassName BatteryStatus -ErrorAction SilentlyContinue |
           Select-Object -First 1
if ($battery -and -not $battery.PowerOnline -and -not $AllowBattery) {
    throw "Laptop je na bateriji: rezultati ne bi bili pouzdani. Ukljucite punjac (ili -AllowBattery za probu)."
}

# Windows 11 "Power mode" (Settings -> System -> Power): overlay shema na punjaču.
$bestPerformance = "ded574b5-45a0-4f42-8737-46345c09c238"
$overlay = (Get-ItemProperty "HKLM:\SYSTEM\CurrentControlSet\Control\Power\User\PowerSchemes" `
            -ErrorAction SilentlyContinue).ActiveOverlayAcPowerScheme
if ($overlay -and $overlay -ne $bestPerformance -and -not $AllowBalanced) {
    throw "Nacin napajanja nije 'Best performance' (overlay $overlay). Postavite ga u Settings -> System -> Power (ili -AllowBalanced za probu)."
}
$powerMode = if ($overlay -eq $bestPerformance) { "best-performance" } else { "OTHER($overlay)" }

$numProcs   = [Environment]::ProcessorCount
$allCpuMask = ([long]1 -shl $numProcs) - 1
if ($env:OMP_NUM_THREADS) { Write-Warning "OMP_NUM_THREADS=$($env:OMP_NUM_THREADS) je postavljen; --threads ga nadjacava." }

$steps = @{ 256 = 1000; 512 = 300; 1024 = 80; 2048 = 20 }  # isto kao bench_seq.ps1

# Varijante: tag, argumenti, affinity maska, broj niti p. Oznake su iste kao
# one koje erosion_cli sam upisuje u CSV (omp8, ompf8, ompf8-dyn4, ...).
$prefixOf = @{ "omp" = "omp"; "omp-fused" = "ompf"; "omp-fused-simd" = "ompfsimd"; "omp-fused-avx2" = "ompfavx"
               "omp-pipe-simd" = "omppsimd"; "omp-pipe-avx2" = "omppavx" }
$variants = @(@{ Tag = "seq"; Args = "--backend seq"; Mask = $SeqAffinity; P = 1 })
foreach ($b in $singleList) {
    if ($b -notin @("simd", "avx2")) { throw "Nepoznat -Single backend $b (simd ili avx2)" }
    $variants += @{ Tag = $b; Args = "--backend $b"; Mask = $SeqAffinity; P = 1 }
}
foreach ($backend in $backendList) {
    if (-not $prefixOf.ContainsKey($backend)) { throw "Nepoznat backend $backend ($($prefixOf.Keys -join ', '))" }
    foreach ($sched in $scheduleList) {
        $suffix = if ($sched -eq "static") { "" } else { "-" + ($sched -replace "dynamic", "dyn" -replace ",", "") }
        foreach ($n in $threadList) {
            # 1 nit: samo cijena OpenMP-a, raspodjela nema smisla -> samo static
            if ($n -eq 1 -and $sched -ne "static") { continue }
            $mask = if ($n -eq 1) { $SeqAffinity } else { $allCpuMask }
            $variants += @{ Tag = "$($prefixOf[$backend])$n$suffix"; P = $n; Mask = $mask
                            Args = "--backend $backend --threads $n --schedule $sched" }
        }
    }
}

New-Item -ItemType Directory -Force (Split-Path $OutCsv) | Out-Null
$tmpDir = Join-Path ([IO.Path]::GetTempPath()) "prs_bench_omp"
New-Item -ItemType Directory -Force $tmpDir | Out-Null
$exePath = (Resolve-Path $Exe).Path
function Resolve-Out([string]$p) {
    $full = if ([IO.Path]::IsPathRooted($p)) { $p } else { Join-Path (Get-Location) $p }
    [IO.Path]::GetFullPath($full)
}
$csvPath     = Resolve-Out $OutCsv
$summaryPath = Resolve-Out $SummaryCsv

# Redovi koji su već u CSV-u ne ulaze u sažetak ovog pokretanja.
$rowsBefore = if (Test-Path $csvPath) { @(Import-Csv $csvPath).Count } else { 0 }

$total = $Repeats * $sizeList.Count * $variants.Count
$done  = 0
$t0    = Get-Date
Write-Host ("{0} pokretanja: {1} velicina x {2} varijanti x {3} ponavljanja; nacin napajanja: {4}" -f `
    $total, $sizeList.Count, $variants.Count, $Repeats, $powerMode)

foreach ($rep in 1..$Repeats) {
    foreach ($size in $sizeList) {
        if (-not $steps.ContainsKey($size)) { throw "Nepoznata velicina $size (podrzano: 256, 512, 1024, 2048)" }
        foreach ($v in $variants) {
            $cliArgs = "--size $size --scenario layer --depth 1 --rain 0.02 --steps $($steps[$size]) " +
                       "$($v.Args) --out terrain.pgm --water-out water.pgm --csv `"$csvPath`" --tag $($v.Tag)"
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
# Brojevi u sažetku uvijek s decimalnom tačkom (lokalne postavke daju zarez,
# a zarez je i separator kolona u CSV-u).
$inv = [Globalization.CultureInfo]::InvariantCulture
function Num([double]$x, [int]$digits) { [math]::Round($x, $digits).ToString($inv) }
$phases = @("flux", "transport", "water", "erosion")

$summary = foreach ($size in $sizeList) {
    $bySize = @($rows | Where-Object { [int]$_.width -eq $size })
    $seqRows = @($bySize | Where-Object { $_.tag -eq "seq" })
    $tSeq = Median ($seqRows | ForEach-Object { [double]$_.ms_per_step })
    $seqPhase = @{}
    foreach ($ph in $phases) { $seqPhase[$ph] = Median ($seqRows | ForEach-Object { [double]$_.$ph }) }

    foreach ($v in $variants) {
        $r = @($bySize | Where-Object { $_.tag -eq $v.Tag })
        if ($r.Count -eq 0) { continue }
        $times = $r | ForEach-Object { [double]$_.ms_per_step }
        $t = Median $times
        $spread = (($times | Measure-Object -Maximum).Maximum - ($times | Measure-Object -Minimum).Minimum) / $t
        $o = [ordered]@{
            size        = $size
            tag         = $v.Tag
            threads     = $v.P
            runs        = $r.Count
            ms_per_step = Num ($t) 4
            spread_pct  = Num (100 * $spread) 1
            speedup     = Num ($tSeq / $t) 3
            efficiency  = Num ($tSeq / $t / $v.P) 3
        }
        foreach ($ph in $phases) {
            $tp = Median ($r | ForEach-Object { [double]$_.$ph })
            # omp-fused spaja faze (fluks+r, transport+voda+erozija+isparavanje),
            # pa se po fazama ne može porediti sa seq: samo ukupno ubrzanje.
            $fused = $v.Tag -like "ompf*" -or $v.Tag -like "ompp*"
            $o["S_$ph"] = if ($tp -gt 0 -and -not $fused) { Num ($seqPhase[$ph] / $tp) 2 } else { "" }
        }
        $o["power_mode"] = $powerMode
        [pscustomobject]$o
    }
}

New-Item -ItemType Directory -Force (Split-Path $summaryPath) | Out-Null
$summary | Export-Csv -NoTypeInformation -Encoding ASCII $summaryPath

Write-Host ""
Write-Host "Medijan po velicini i broju niti (S = T_seq / T_p, E = S / p; S_* po fazama):"
$summary | Format-Table size, tag, threads, ms_per_step, spread_pct, speedup, efficiency,
                        S_flux, S_transport, S_water, S_erosion -AutoSize | Out-String | Write-Host
Write-Host "Sirovi rezultati: $OutCsv"
Write-Host "Sazetak:          $SummaryCsv"
