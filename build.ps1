[CmdletBinding()]
param(
    [switch]$Test
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location -LiteralPath $root

if (-not (Get-Command gcc -ErrorAction SilentlyContinue)) {
    throw "gcc not found. Install MinGW and add its bin directory to PATH."
}

$buildDir = Join-Path $root "build"
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

Write-Host "[1/3] Compiling base.c (source unchanged; only main entry name remapped)"
& gcc -std=c99 -Wall -Wextra -pedantic -Dmain=base_original_main -c base.c -o build/base.o
if ($LASTEXITCODE -ne 0) { throw "base.c compilation failed." }

Write-Host "[2/3] Compiling extension.c"
& gcc -std=c99 -Wall -Wextra -pedantic -c extension.c -o build/extension.o
if ($LASTEXITCODE -ne 0) { throw "extension.c compilation failed." }

Write-Host "[3/3] Linking build/hex_guess.exe"
& gcc build/base.o build/extension.o -o build/hex_guess.exe
if ($LASTEXITCODE -ne 0) { throw "Link failed." }

Write-Host "Build finished: build/hex_guess.exe"

if ($Test) {
    Write-Host "Running extension selftest..."
    & .\build\hex_guess.exe --selftest
    if ($LASTEXITCODE -ne 0) { throw "Extension selftest failed." }

    if (-not (Get-Command python -ErrorAction SilentlyContinue)) {
        throw "python not found. Python 3 is required for integration tests."
    }
    Write-Host "Running integration tests..."
    & python tests/integration_test.py
    if ($LASTEXITCODE -ne 0) { throw "Integration tests failed." }
}
