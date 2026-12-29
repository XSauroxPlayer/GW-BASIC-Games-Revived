# Builds dist/GW-BASIC-Games-Revived.zip: the exe (Release), the repaired games and the readme, with 7-Zip.
#   -Data  folder with the original .BAS files (default: original/)
param([string]$Data = '')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
if (-not $Data) { $Data = "$root\original" }
$cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
if (-not $cmake) { $cmake = "$env:ProgramFiles\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" }
$sevenZip = "$env:ProgramFiles\7-Zip\7z.exe"
if (-not (Test-Path $sevenZip)) { throw '7-Zip not found' }

& $cmake -S "$root\port" -B "$root\port\build"
if ($LASTEXITCODE) { throw 'cmake configure failed' }
& $cmake --build "$root\port\build" --config Release
if ($LASTEXITCODE) { throw 'build failed' }

# A fresh folder: no settings or scores of whoever builds it.
$stage = "$root\dist\GW-BASIC-Games-Revived"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
python "$root\tools\build.py" --data $Data --out $stage
if ($LASTEXITCODE) { throw 'build.py failed' }

$zip = "$stage.zip"
if (Test-Path $zip) { Remove-Item $zip }
Push-Location "$root\dist"
& $sevenZip a -tzip -mx=9 $zip 'GW-BASIC-Games-Revived' | Out-Null
$failed = $LASTEXITCODE
Pop-Location
if ($failed) { throw '7-Zip failed' }
"$zip  $((Get-Item $zip).Length) bytes  SHA-256 $((Get-FileHash $zip -Algorithm SHA256).Hash)"
