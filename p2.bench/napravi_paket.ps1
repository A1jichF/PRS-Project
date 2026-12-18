# Pravi paket za test na drugom računaru: p2.bench/dist/PRS_GPU_test.zip
# (gpu_bench.exe + pokreni.bat/.ps1 + UPUTSTVO.txt). Prije pakovanja gradi
# Release verziju i pokreće GPU testove na ovom računaru.
#
#   powershell -ExecutionPolicy Bypass -File p2.bench/napravi_paket.ps1

$ErrorActionPreference = 'Stop'
$root  = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$build = Join-Path $root 'build'
$dist  = Join-Path $root 'p2.bench/dist'
$pkg   = Join-Path $dist 'PRS_GPU_test'
$zip   = Join-Path $dist 'PRS_GPU_test.zip'

$env:PATH = 'C:\msys64\ucrt64\bin;' + $env:PATH

function Invoke-Native([string]$exe, [string[]]$arguments) {
    # Bez prekida na stderr izlazu (PowerShell 5.1 + Stop), samo na izlaznom kodu.
    $ErrorActionPreference = 'Continue'
    & $exe @arguments
    if ($LASTEXITCODE -ne 0) { throw "$exe završio s kodom $LASTEXITCODE" }
}

Invoke-Native 'cmake' @('-S', $root, '-B', $build, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release')
Invoke-Native 'cmake' @('--build', $build, '--target', 'gpu_bench', 'erosion_gpu_tests')
Invoke-Native (Join-Path $build 'erosion_gpu_tests.exe') @()

if (Test-Path $pkg) { Remove-Item -Recurse -Force $pkg }
New-Item -ItemType Directory -Force -Path $pkg | Out-Null
Copy-Item (Join-Path $build 'gpu_bench.exe') $pkg
Copy-Item (Join-Path $root 'p2.bench/paket_kolega/*') $pkg
if (Test-Path $zip) { Remove-Item -Force $zip }
Compress-Archive -Path (Join-Path $pkg '*') -DestinationPath $zip
Write-Host "Paket: $zip"
