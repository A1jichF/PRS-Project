<#
.SYNOPSIS
  Profilisanje sekvencijalne verzije u Intel VTune Profileru.

.DESCRIPTION
  1. Gradi poseban build za profilisanje (build-vtune): ISTE optimizacije kao
     Release (-O3), plus debug simboli (-g), da VTune prikaže imena funkcija i
     linije koda. Obični build folder se ne dira.
  2. Pokreće erosion_cli pod VTune-om, vezan za CPU 0 (P-jezgro), kao i
     bench_seq.ps1, da rezultat ne zavisi od toga gdje Windows pomjeri proces.
  3. Izvozi izvještaje (sažetak, funkcije, linije koda) u p1.vtune\reports\<tag>\.
     Taj folder je mali i njega šaljete na analizu. Sirovi VTune rezultat ostaje
     u p1.vtune\results\<tag>\ i otvara se u VTune GUI-ju.

  Analize:
    hotspots  koje funkcije i linije troše vrijeme (radi bez drajvera)
    uarch     Microarchitecture Exploration: zašto je kod spor (memorija,
              grananje, port-ovi...). Traži VTune sampling drajver.
    memory    Memory Access: propusnost memorije, keš promašaji. Traži drajver.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File p1.bench\vtune.ps1 -Analysis hotspots -Size 512
  powershell -ExecutionPolicy Bypass -File p1.bench\vtune.ps1 -Analysis hotspots -Size 2048
  powershell -ExecutionPolicy Bypass -File p1.bench\vtune.ps1 -Analysis hotspots -Size 512 -Scenario bedrock
  powershell -ExecutionPolicy Bypass -File p1.bench\vtune.ps1 -Analysis uarch -Size 512
#>
param(
    [ValidateSet("hotspots", "uarch", "memory")]
    [string]$Analysis = "hotspots",
    [ValidateSet(256, 512, 1024, 2048)]
    [int]   $Size     = 512,
    [ValidateSet("rain", "bedrock", "river")]
    [string]$Scenario = "rain",
    [int]   $Steps    = 0,       # 0 = automatski, da mjerenje traje ~10 s
    [string]$Tag      = "",      # ime foldera s rezultatima; zadano <analiza>_<scenarij>_<velicina>
    [switch]$HwSampling,         # hotspots s hardverskim uzorkovanjem (precizniji, traži drajver)
    [switch]$NoPin,              # bez vezivanja za CPU 0
    [switch]$AllowBattery,
    [switch]$SkipBuild,
    # Folder s buildom (u odnosu na korijen projekta). Za poređenje prije/poslije
    # optimizacije: -BuildDir build-vtune-before -SkipBuild (stari kod, vidi docs).
    [string]$BuildDir = "build-vtune"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

function Info($msg) { Write-Host "[vtune] $msg" -ForegroundColor Cyan }

# ── Uslovi mjerenja ──────────────────────────────────────────────────────────
$battery = Get-CimInstance -Namespace root/wmi -ClassName BatteryStatus -ErrorAction SilentlyContinue |
           Select-Object -First 1
$onBattery = $battery -and -not $battery.PowerOnline
if ($onBattery -and -not $AllowBattery) {
    throw "Laptop je na bateriji: rezultati ne bi bili pouzdani. Ukljucite punjac (ili -AllowBattery za probu)."
}
# Windows 11 "Power mode" je overlay preko plana napajanja; Best performance ima ovaj GUID.
$bestPerf = "ded574b5-45a0-4f42-8737-46345c09c238"
$overlay  = (Get-ItemProperty "HKLM:\SYSTEM\CurrentControlSet\Control\Power\User\PowerSchemes" `
                -Name ActiveOverlayAcPowerScheme -ErrorAction SilentlyContinue).ActiveOverlayAcPowerScheme
$powerMode = if ($overlay -eq $bestPerf) { "Best performance" }
             elseif ($overlay -eq "00000000-0000-0000-0000-000000000000") { "Balanced" }
             elseif ($overlay) { "drugi ($overlay)" } else { "nepoznat" }
if ($overlay -ne $bestPerf) {
    Write-Warning "Power mode nije 'Best performance' (Settings > System > Power & battery). T_seq je mjeren u tom rezimu."
}

# ── VTune ────────────────────────────────────────────────────────────────────
$vtune = (Get-Command vtune.exe -ErrorAction SilentlyContinue).Source
if (-not $vtune) {
    $candidates = @(
        "${env:ProgramFiles(x86)}\Intel\oneAPI\vtune\latest\bin64\vtune.exe",
        "$env:ProgramFiles\Intel\oneAPI\vtune\latest\bin64\vtune.exe"
    )
    $vtune = $candidates | Where-Object { Test-Path $_ } | Select-Object -First 1
}
if (-not $vtune) { throw "Ne nalazim vtune.exe. Instalirajte Intel VTune Profiler (oneAPI)." }
Info "VTune: $vtune"

# ── Build za profilisanje ────────────────────────────────────────────────────
$msys = "C:\msys64\ucrt64\bin"
if ((Test-Path $msys) -and ($env:PATH -notlike "*$msys*")) { $env:PATH = "$msys;$env:PATH" }
$buildDir = Join-Path $root $BuildDir
$exe      = Join-Path $buildDir "erosion_cli.exe"
if (-not $SkipBuild) {
    Info "Build (Release -O3 + simboli) u $BuildDir ..."
    & cmake -S . -B $buildDir -G Ninja -DCMAKE_BUILD_TYPE=Release `
        "-DCMAKE_CXX_FLAGS=-g -fno-omit-frame-pointer" `
        -DPRS_BUILD_TESTS=OFF -DPRS_BUILD_DLL=OFF | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "cmake konfiguracija nije uspjela" }
    & cmake --build $buildDir --target erosion_cli
    if ($LASTEXITCODE -ne 0) { throw "build nije uspio" }
}
if (-not (Test-Path $exe)) { throw "Ne postoji $exe" }

# ── Scenarij ─────────────────────────────────────────────────────────────────
if ($Steps -le 0) {
    # Približno 10 s na P-jezgru (T_seq: 0.94 / 3.5 / 12.9 / 54 ms po koraku).
    $Steps = @{ 256 = 10000; 512 = 3000; 1024 = 800; 2048 = 200 }[$Size]
}
$appArgs = @("--size", "$Size", "--steps", "$Steps", "--out", "NUL", "--water-out", "NUL")
switch ($Scenario) {
    # Isti scenarij kao bench_seq.ps1 (T_seq): sloj vode 1 m + kiša 0,02.
    "rain"    { $appArgs += @("--scenario", "layer", "--depth", "1", "--rain", "0.02") }
    "bedrock" { $appArgs += @("--scenario", "layer", "--depth", "1", "--rain", "0.02", "--soil-depth", "0.5") }
    "river"   { $appArgs += @("--scenario", "river") }
}
if (-not $Tag) { $Tag = "${Analysis}_${Scenario}_${Size}" }

$resultDir = Join-Path $root "p1.vtune\results\$Tag"
$reportDir = Join-Path $root "p1.vtune\reports\$Tag"
if (Test-Path $resultDir) { Remove-Item -Recurse -Force $resultDir }
New-Item -ItemType Directory -Force $reportDir | Out-Null

# ── Kolekcija ────────────────────────────────────────────────────────────────
$collect = switch ($Analysis) {
    "hotspots" { @("-collect", "hotspots", "-knob", "sampling-mode=$(if ($HwSampling) { 'hw' } else { 'sw' })") }
    "uarch"    { @("-collect", "uarch-exploration") }
    "memory"   { @("-collect", "memory-access") }
}
if ($NoPin) {
    $target = @($exe) + $appArgs
} else {
    # VTune prati i procese koje pokrene cilj (follow-child je zadano), pa
    # se mjeri erosion_cli, vezan za CPU 0 kroz "start /affinity 1".
    $target = @("cmd.exe", "/c", "start", '""', "/b", "/wait", "/affinity", "1", $exe) + $appArgs
}

Info "Analiza: $Analysis, scenarij: $Scenario, ${Size}x${Size}, $Steps koraka, CPU 0: $(-not $NoPin)"
$log = Join-Path $reportDir "collect_log.txt"
# VTune piše upozorenja na stderr; u PowerShellu 5.1 bi uz "Stop" to prekinulo skriptu.
$ErrorActionPreference = "Continue"
& $vtune @collect -result-dir $resultDir -- @target *> $log
$collectExit = $LASTEXITCODE
$ErrorActionPreference = "Stop"
Get-Content $log | Select-String -Pattern "Error|Ukupno vrijeme|ms/korak" | ForEach-Object { Write-Host "  $_" }
if ($collectExit -ne 0 -or -not (Test-Path $resultDir)) {
    if (Select-String -Path $log -Pattern "Sampling Driver|Hardware Event-Based Sampling" -Quiet) {
        throw "VTune ne moze koristiti hardversko uzorkovanje (drajver). Vidi korak 2 u uputstvu. Log: $log"
    }
    throw "VTune kolekcija nije uspjela, log: $log"
}

# ── Izvještaji ───────────────────────────────────────────────────────────────
Info "Izvoz izvjestaja u $reportDir"
$ErrorActionPreference = "Continue"
function Report($file, [string[]]$reportArgs) {
    & $vtune -report @reportArgs -result-dir $resultDir -format csv -csv-delimiter comma `
        -report-output (Join-Path $reportDir $file) *> $null
}
& $vtune -report summary -result-dir $resultDir -report-output (Join-Path $reportDir "summary.txt") *> $null
Report "functions.csv" @("hotspots", "-group-by", "function")
Report "source_lines.csv" @("hotspots", "-group-by", "source-line")
Report "top_down.csv" @("top-down")
if ($Analysis -ne "hotspots" -or $HwSampling) {
    Report "hw_events.csv" @("hw-events", "-group-by", "function")
}

$ErrorActionPreference = "Stop"

# Kontekst: šta je mjereno i pod kojim uslovima.
$commit = (& git rev-parse --short HEAD)
$dirty  = if (& git status --porcelain --untracked-files=no) { " (+ necommitane izmjene)" } else { "" }
$cpu    = (Get-CimInstance Win32_Processor | Select-Object -First 1).Name.Trim()
@"
tag:          $Tag
analiza:      $Analysis$(if ($HwSampling) { ' (hw sampling)' })
build:        $BuildDir
scenarij:     $Scenario, ${Size}x${Size}, $Steps koraka
komanda:      erosion_cli $($appArgs -join ' ')
CPU 0:        $(-not $NoPin)
commit:       $commit$dirty
CPU:          $cpu
napajanje:    $(if ($onBattery) { 'baterija' } else { 'punjac' }), power mode: $powerMode
datum:        $(Get-Date -Format 'yyyy-MM-dd HH:mm')
"@ | Set-Content -Encoding utf8 (Join-Path $reportDir "info.txt")

Info "Gotovo. Posaljite folder: p1.vtune\reports\$Tag"
Info "GUI: & '$((Split-Path $vtune) + '\vtune-gui.exe')' '$resultDir'"
