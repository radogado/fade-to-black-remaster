$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$winlibs = 'C:\Users\User\AppData\Local\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64\bin'
$mingit = 'C:\Users\User\AppData\Local\Microsoft\WinGet\Packages\Git.MinGit_Microsoft.Winget.Source_8wekyb3d8bbwe\cmd'
if (Test-Path $winlibs) { $env:PATH = "$winlibs;$env:PATH" }
if (Test-Path $mingit)  { $env:PATH = "$mingit;$env:PATH" }
$env:CCACHE_DISABLE = '1'

cmake -S $root -B "$root\build-desktop" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$root\build-desktop" --parallel
Write-Host "`nDesktop build ready: $root\build-desktop\f2b-remaster.exe" -ForegroundColor Green
