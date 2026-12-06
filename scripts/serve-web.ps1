param(
    [int]$Port = 8080,
    [string]$DataPath = "$env:USERPROFILE\Downloads\Fade_to_Black"
)
$root = Split-Path -Parent $PSScriptRoot
$webDir = "$root\build-web"
$serverPy = "$PSScriptRoot\dev_server.py"
$python = 'C:\Users\User\.gemini\antigravity\scratch\tools\emsdk\python\3.13.3_64bit\python.exe'
if (-not (Test-Path $python)) { $python = 'python' }
Write-Host "Serving Fade To Black WebAssembly at http://localhost:$Port/" -ForegroundColor Cyan
& $python $serverPy --port $Port --webdir $webDir --datapath $DataPath
