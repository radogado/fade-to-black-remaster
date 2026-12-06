$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$emsdk = 'C:\Users\User\.gemini\antigravity\scratch\tools\emsdk'
$cmakeDir = 'C:\Users\User\AppData\Local\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64\bin'

$cmd = "set PATH=$cmakeDir;%PATH% && call `"$emsdk\emsdk_env.bat`" && emcmake cmake -S `"$root`" -B `"$root\build-web`" -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build `"$root\build-web`" --parallel"
cmd.exe /c $cmd
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Write-Host "`nWebAssembly build ready: $root\build-web\index.html" -ForegroundColor Green
