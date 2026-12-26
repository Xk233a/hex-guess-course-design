[CmdletBinding()]
param(
    [switch]$Test,
    [switch]$TestTui,
    [switch]$ClassroomMusic
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location -LiteralPath $root

if (-not (Get-Command gcc -ErrorAction SilentlyContinue)) {
    throw "gcc not found. Install MinGW and add its bin directory to PATH."
}

$buildDir = Join-Path $root "build"
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

$flags = @("-std=c99", "-O2", "-finput-charset=UTF-8", "-fexec-charset=UTF-8", "-Wall", "-Wextra", "-pedantic")

Write-Host "[1/3] Compiling the unchanged base.c with its console adapter"
& gcc @flags -Dmain=base_original_main -include classic_hook.h -c base.c -o build/base.o
if ($LASTEXITCODE -ne 0) { throw "base.c compilation failed." }

Write-Host "[2/3] Compiling game, terminal renderer and audio mixer"
$resourceFlags = @()
$music = @{
    music_room = "3619ab92be7d6ec95e4a2fe4c21624854829dd9be5cac9888df80f9cc0711e3e"
    music_game = "902556e2551c2aeff3af086b9c22d0ff0ec9a914d89159446ea322b79abf7add"
}
# Classroom tracks stay in the ignored build directory. Downloads require explicit opt-in.
if ($ClassroomMusic) {
    $url = "https://lilishader.github.io/game-audio-library/audio/tile-vertical/01_BGM_%E8%83%8C%E6%99%AF%E9%9F%B3%E4%B9%90"
    foreach ($track in $music.Keys) {
        $mp3 = "build/$track.mp3"
        if (!(Test-Path $mp3) -or (Get-FileHash $mp3).Hash -ne $music[$track]) {
            & curl.exe -fsSL --retry 2 --max-time 90 "$url/$track.mp3" -o $mp3
            if ($LASTEXITCODE -ne 0 -or (Get-FileHash $mp3).Hash -ne $music[$track]) {
                throw "Download or verification failed for $track."
            }
        }
        & ffmpeg -v error -nostdin -y -i $mp3 -map_metadata -1 -bitexact -ar 22050 -ac 2 -c:a pcm_s16le "build/$track.wav"
        if ($LASTEXITCODE -ne 0) { throw "Music conversion failed for $track." }
    }
}
if ((Test-Path build/music_room.wav) -and (Test-Path build/music_game.wav)) {
    $resourceFlags += "-DCLASSROOM_MUSIC"
} else {
    Write-Host "Building with CC0 effects only. For classroom use, run build.ps1 -ClassroomMusic with FFmpeg."
}
& windres @resourceFlags -i audio.rc -o build/audio.o
if ($LASTEXITCODE -ne 0) { throw "Audio resource compilation failed." }
$objects = @("build/base.o", "build/audio.o")
foreach ($name in @("extension", "arcade", "timed_input", "records", "storage", "classic_bridge", "tui_terminal", "tui_art", "tui_scenery", "tui_views", "tui_arena", "tui_challenges", "tui_pages", "tui_app", "tui_sound")) {
    $object = "build/$name.o"
    & gcc @flags -c "$name.c" -o $object
    if ($LASTEXITCODE -ne 0) { throw "$name.c compilation failed." }
    $objects += $object
}

Write-Host "[3/3] Linking build/hex_guess.exe"
& gcc @objects -lwinmm -lm -o build/hex_guess.exe
if ($LASTEXITCODE -ne 0) {
    Write-Host "The standard executable may be running. Linking a separate build/hex_guess-new.exe."
    & gcc @objects -lwinmm -lm -o build/hex_guess-new.exe
    if ($LASTEXITCODE -ne 0) { throw "Link failed." }
    $exe = "build/hex_guess-new.exe"
} else { $exe = "build/hex_guess.exe" }

Write-Host "Build finished: $exe"

if ($Test -or $TestTui) {
    Write-Host "Running extension selftest..."
    & ".\$exe" --selftest
    if ($LASTEXITCODE -ne 0) { throw "Extension selftest failed." }

    if (-not (Get-Command python -ErrorAction SilentlyContinue)) {
        throw "python not found. Python 3 is required for integration tests."
    }
    Write-Host "Running integration tests..."
    $previousPythonIoEncoding = $env:PYTHONIOENCODING
    try {
        $env:PYTHONIOENCODING = "utf-8"
        $previousTestExe = $env:HEXGUESS_EXE
        $env:HEXGUESS_EXE = Join-Path $root $exe
        & python tests/integration_test.py
        if ($LASTEXITCODE -ne 0) { throw "Integration tests failed." }
        if ($TestTui) {
            Write-Host "Running Windows console interaction tests..."
            & python tests/tui_test.py
            if ($LASTEXITCODE -ne 0) { throw "Console interaction tests failed." }
        }
    } finally {
        if ($null -eq $previousPythonIoEncoding) {
            Remove-Item Env:PYTHONIOENCODING -ErrorAction SilentlyContinue
        } else {
            $env:PYTHONIOENCODING = $previousPythonIoEncoding
        }
        if ($null -eq $previousTestExe) {
            Remove-Item Env:HEXGUESS_EXE -ErrorAction SilentlyContinue
        } else { $env:HEXGUESS_EXE = $previousTestExe }
    }
}
