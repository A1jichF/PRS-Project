# PRS, drugi dio: test GPU verzije simulacije erozije na velikim terenima.
# Pokreće se iz pokreni.bat (dvoklik). Svi rezultati idu u novi folder
# rezultati_<računar>_<datum>, koji se na kraju spakuje u .zip za slanje.
#
# -Quick: male mreže (oko minut), samo da se provjeri da sve radi.

param([switch]$Quick)

$ErrorActionPreference = 'Continue'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$here  = Split-Path -Parent $MyInvocation.MyCommand.Path
$exe   = Join-Path $here 'gpu_bench.exe'
$stamp = Get-Date -Format 'yyyy-MM-dd_HH-mm'
$out   = Join-Path $here ("rezultati_" + $env:COMPUTERNAME + "_" + $stamp)
$log   = Join-Path $out 'log.txt'
$csv   = Join-Path $out 'mjerenja.csv'

if (-not (Test-Path $exe)) {
    Write-Host "Nema gpu_bench.exe pored skripte ($exe). Raspakuj cijeli zip u jedan folder." -ForegroundColor Red
    exit 1
}
New-Item -ItemType Directory -Force -Path $out | Out-Null

Write-Host ''
Write-Host '=== PRS erozija na GPU: test na velikim terenima ===' -ForegroundColor Cyan
Write-Host 'Traje oko 5-10 minuta. Grafička će raditi punom snagom (ventilatori će se čuti).'
Write-Host 'Molim zatvori igre i druge zahtjevne programe dok test traje.'
Write-Host ''

# ── Podaci o računaru ───────────────────────────────────────────────────────
$sys = @()
$sys += "Datum:     " + (Get-Date -Format 'yyyy-MM-dd HH:mm')
$sys += "Računar:   " + $env:COMPUTERNAME
try { $sys += "Windows:   " + (Get-CimInstance Win32_OperatingSystem).Caption + " " + (Get-CimInstance Win32_OperatingSystem).Version } catch {}
try { $sys += "CPU:       " + ((Get-CimInstance Win32_Processor | Select-Object -First 1).Name).Trim() } catch {}
try { $sys += "RAM:       " + [math]::Round((Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory / 1GB, 1) + " GB" } catch {}
try {
    foreach ($v in Get-CimInstance Win32_VideoController) {
        $sys += "Grafička:  " + $v.Name + ", drajver " + $v.DriverVersion
    }
} catch {}
try { $sys += "Napajanje: " + ((powercfg /getactivescheme) -join ' ') } catch {}
try {
    $bat = Get-CimInstance -Namespace root/wmi -ClassName BatteryStatus -ErrorAction Stop | Select-Object -First 1
    if ($bat) { $sys += "Punjač:    " + ($(if ($bat.PowerOnline) { 'priključen' } else { 'NIJE priključen (laptop na bateriji)' })) }
} catch {}
$sys | Out-File -FilePath (Join-Path $out 'sistem.txt') -Encoding utf8
$sys | ForEach-Object { Write-Host $_ }
Write-Host ''

# ── Praćenje grafičke (temperatura, takt, potrošnja) dok test traje ─────────
$monitor = $null
$smi = Get-Command nvidia-smi -ErrorAction SilentlyContinue
if ($smi) {
    $monitor = Start-Process -FilePath $smi.Source -NoNewWindow -PassThru `
        -ArgumentList '--query-gpu=timestamp,name,temperature.gpu,utilization.gpu,clocks.sm,clocks.mem,power.draw,memory.used,memory.total', '--format=csv', '-l', '2' `
        -RedirectStandardOutput (Join-Path $out 'nvidia_smi.csv')
}

function Invoke-Step([string]$title, [string[]]$arguments) {
    Write-Host ''
    Write-Host ">>> $title" -ForegroundColor Yellow
    & $exe @arguments --log $log
    if ($LASTEXITCODE -ne 0) {
        Write-Host "    (korak je završio s kodom $LASTEXITCODE, vidi log.txt)" -ForegroundColor Red
    }
}

try {
    if ($Quick) {
        $sizes = '256,512,1024'; $cpuMax = '1024'; $stress = '15'; $stressSize = '1024'
        $erode = '500'; $erodeSize = '1024'
    } else {
        $sizes = '1024,2048,4096,8192,12288'; $cpuMax = '8192'; $stress = '120'; $stressSize = '8192'
        $erode = '5000'; $erodeSize = '8192'
    }
    Invoke-Step '1/4 Provjera: GPU daje isti rezultat kao CPU' @('--validate', '--no-bench')
    Invoke-Step "2/4 Mjerenje: mreže $sizes, GPU i CPU (do $cpuMax)" @(
        '--sizes', $sizes, '--cpu', '--cpu-max', $cpuMax, '--csv', $csv)
    Invoke-Step "3/4 Opterećenje: $stressSize², $stress s bez prekida" @(
        '--no-bench', '--stress', $stress, '--stress-size', $stressSize)
    Invoke-Step "4/4 Erozija terena $erodeSize², $erode koraka (slike)" @(
        '--no-bench', '--erode', $erode, '--erode-size', $erodeSize, '--images', $out)
} finally {
    if ($monitor -and -not $monitor.HasExited) { Stop-Process -Id $monitor.Id -Force }
}

# ── Pakovanje za slanje ─────────────────────────────────────────────────────
$zip = "$out.zip"
Start-Sleep -Milliseconds 500
try {
    Compress-Archive -Path (Join-Path $out '*') -DestinationPath $zip -Force
    Write-Host ''
    Write-Host 'Gotovo! Pošalji ovaj fajl:' -ForegroundColor Green
    Write-Host "  $zip" -ForegroundColor Green
} catch {
    Write-Host ''
    Write-Host "Gotovo. Spakuj i pošalji folder: $out" -ForegroundColor Green
}
