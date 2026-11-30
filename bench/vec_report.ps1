# Izvještaj GCC auto-vektorizacije (-fopt-info-vec) za jedan izvorni fajl.
#
# Za svaku petlju u fajlu ispisuje da li je vektorizovana i, ako nije, prvi
# razlog koji GCC navodi. Prevodi se s istim zastavicama kao biblioteka
# (-O3 -fno-math-errno -fopenmp) plus -mavx2 -ffp-contract=off (osim uz -Sse2).
#
#   powershell -File bench/vec_report.ps1                          # src/KernelsSeq.cpp
#   powershell -File bench/vec_report.ps1 -Source src/KernelsSimd.cpp -OutFile bench/results/vec_simd.txt
param(
    [string]$Source  = "src/KernelsSeq.cpp",
    [string]$OutFile = "",
    [switch]$Sse2
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$gxx = "C:\msys64\ucrt64\bin\g++.exe"
if (-not (Test-Path $gxx)) { $gxx = "g++" }

$flags = @("-std=c++20", "-O3", "-DNDEBUG", "-fno-math-errno", "-fopenmp", "-DPRS_HAS_OPENMP=1",
           "-Iinclude", "-Isrc", "-c", $Source, "-o", "NUL", "-fopt-info-vec-all")
if (-not $Sse2) { $flags += @("-mavx2", "-ffp-contract=off") }

# GCC piše izvještaj na stderr; PowerShell 5.1 uz Stop bi prekinuo na tome.
$ErrorActionPreference = "Continue"
$raw = & $gxx @flags 2>&1 | ForEach-Object { "$_" }
$ErrorActionPreference = "Stop"

$file  = [IO.Path]::GetFileName($Source)
$lines = [IO.File]::ReadAllLines((Join-Path $root $Source))

# Linije izvještaja oblika "fajl:red:kolona: optimized|missed: poruka", samo za
# redove u kojima počinje petlja (for).
$pattern = [regex]::Escape($file) + ':(\d+):(\d+): (optimized|missed): (.*)$'
$loops   = @{}
$bodyWhy = @{}
foreach ($line in $raw) {
    $m = [regex]::Match($line, $pattern)
    if (-not $m.Success) { continue }
    $row  = [int]$m.Groups[1].Value
    $kind = $m.Groups[3].Value
    $msg  = $m.Groups[4].Value.Trim()
    $src  = $lines[$row - 1].Trim()
    if ($src -notmatch '^for\s*\(') {
        # Neke razloge GCC prijavi na redu u tijelu petlje (npr. "data ref
        # analysis failed" kod nepravilnog čitanja). Pamti se za najbližu petlju iznad.
        if ($kind -eq "missed" -and $msg -match '^not vectorized: (.*)') {
            $why = "red ${row}: $($Matches[1])"
            for ($r = $row - 1; $r -ge 1; --$r) {
                if ($lines[$r - 1].Trim() -match '^for\s*\(') {
                    # "no vectype" je posljedica; "data ref analysis failed" je pravi razlog.
                    if (-not $bodyWhy.ContainsKey("$r") -or $why -match 'data ref') { $bodyWhy["$r"] = $why }
                    break
                }
            }
        }
        continue
    }
    $key = "$row"
    if (-not $loops.ContainsKey($key)) { $loops[$key] = @{ row = $row; src = $src; ok = $null; why = $null } }
    $e = $loops[$key]
    if ($kind -eq "optimized" -and $msg -match '^loop vectorized (.*)') {
        $e.ok = $Matches[1]                      # glavna petlja (ne "epilogue loop")
    } elseif ($kind -eq "optimized" -and $msg -match 'loop vectorized (.*)' -and -not $e.ok) {
        $e.ok = $Matches[1]
    } elseif ($kind -eq "missed" -and -not $e.why -and $msg -ne "couldn't vectorize loop") {
        $e.why = $msg -replace '^not vectorized: ', ''
    }
}

$isa    = if ($Sse2) { "SSE2 (zadano x86-64)" } else { "AVX2 (-mavx2, bez FMA)" }
$report = New-Object System.Collections.Generic.List[string]
$report.Add("Auto-vektorizacija: $Source, GCC -O3, $isa")
$report.Add("Generisano: bench/vec_report.ps1")
$report.Add("")
$vec = 0
foreach ($e in ($loops.Values | Sort-Object { $_.row })) {
    $why = if ($e.why) { $e.why } elseif ($bodyWhy.ContainsKey("$($e.row)")) { $bodyWhy["$($e.row)"] } else { "?" }
    if ($e.ok) { $status = "DA  ($($e.ok))"; $vec++ } else { $status = "NE  ($why)" }
    $report.Add(("{0,4}: {1}" -f $e.row, $e.src))
    $report.Add(("      -> {0}" -f $status))
}
$report.Add("")
$report.Add("Vektorizovano: $vec od $($loops.Count) petlji")

$report | ForEach-Object { Write-Output $_ }
if ($OutFile) {
    $path = Join-Path $root $OutFile
    [IO.File]::WriteAllLines($path, $report.ToArray(), (New-Object Text.UTF8Encoding $false))
    Write-Output "Upisano u $OutFile"
}
