# Installs what building on Windows needs (docs/BUILD.md): MSYS2 (clang, lld, make, SDL3, FFmpeg, Vulkan, shaderc) and
# Python 3.12, then makes tools\venv (the recompiler's packages). build.bat runs it when something is missing. Safe to
# run again: what is already there is left as it is.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

function Assert-Ok($what) {
    if ($LASTEXITCODE -ne 0) { Write-Host "ERROR: $what failed (exit code $LASTEXITCODE)."; exit 1 }
}
function Assert-Winget {
    if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
        Write-Host 'ERROR: winget is missing. Install "App Installer" from the Microsoft Store and run this again.'
        exit 1
    }
}

if (-not (Test-Path C:\msys64\usr\bin\pacman.exe)) {
    Assert-Winget
    winget install --id MSYS2.MSYS2 -e --accept-source-agreements --accept-package-agreements --silent
    Assert-Ok 'Installing MSYS2'
}
$env:MSYSTEM = 'UCRT64'
$env:CHERE_INVOKING = '1'
$bash = 'C:\msys64\usr\bin\bash.exe'
$ucrt = 'clang', 'lld', 'sdl3', 'ffmpeg', 'vulkan-headers', 'vulkan-loader', 'shaderc', 'spirv-tools', 'pkgconf',
        'vulkan-memory-allocator'
$pkgs = (@('make') + ($ucrt | ForEach-Object { "mingw-w64-ucrt-x86_64-$_" })) -join ' '
& $bash -lc "pacman -Q $pkgs >/dev/null 2>&1"
if ($LASTEXITCODE -ne 0) {
    & $bash -lc 'pacman -Syuu --noconfirm'  # (MSYS2 has no partial updates; the first pass may only update pacman)
    & $bash -lc 'pacman -Syuu --noconfirm'
    & $bash -lc "pacman -S --needed --noconfirm $pkgs"
    Assert-Ok 'Installing the MSYS2 packages'
}

# the python.org build: unicorn and capstone have wheels for it, not for MSYS2's Python
$venv = "$root\tools\venv\Scripts\python.exe"
if (-not (Test-Path $venv)) {
    $py = "$env:LOCALAPPDATA\Programs\Python\Python312\python.exe"
    if (-not (Test-Path $py)) {
        Assert-Winget
        winget install --id Python.Python.3.12 -e --scope user --accept-source-agreements --accept-package-agreements --silent
        Assert-Ok 'Installing Python 3.12'
    }
    & $py -m venv "$root\tools\venv"
    Assert-Ok 'Making tools\venv'
}
& $venv -m pip install -q --disable-pip-version-check -r "$root\tools\requirements.txt"
Assert-Ok 'Installing the Python packages'
Write-Host 'The build tools are ready.'
exit 0
