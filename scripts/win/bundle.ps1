# Builds build\Keytray, a folder with the app and everything it needs, and tries it out. -Package also packs it into
# build\release. Run it where Visual Studio's x64 tools are set up, with Blood on PATH.
param([switch]$Package)
$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..\..')
function Run { & $args[0] @($args | Select-Object -Skip 1); if ($LASTEXITCODE) { throw "$($args[0]) failed ($LASTEXITCODE)" } }

$version = [regex]::Match((Get-Content package.blood -Raw), '(?m)^\s*version: "([^"]+)"').Groups[1].Value
$new = 'build\bundle-win\Keytray'
if (Test-Path build\bundle-win) { Remove-Item build\bundle-win -Recurse -Force }
New-Item -ItemType Directory $new | Out-Null

Run blood build keytray.main --release -o "$new/keytray.exe"
Run clang -std=c23 -O2 -DUNICODE -D_UNICODE -D_CRT_SECURE_NO_WARNINGS scripts/win/finish.c -o build/bundle-win/finish.exe -luser32
Run build\bundle-win\finish.exe "$new\keytray.exe" $version
Copy-Item assets "$new\assets" -Recurse
Remove-Item "$new\assets\scene.metal"
Copy-Item LICENSE, THIRD-PARTY-NOTICES.md $new

# The finished app has to work from any folder, with only what's inside it.
$try = Join-Path (Resolve-Path build\bundle-win) 'try'
New-Item -ItemType Directory $try | Out-Null
$exe = Join-Path (Resolve-Path $new) 'keytray.exe'
$env:KEYTRAY_HOME = $try; $env:KEYTRAY_PAD = 'off'
try {
    $p = Start-Process $exe -ArgumentList '--shot', 'keys', "`"$try\keys.png`"", '960', '640' -WorkingDirectory $env:SystemRoot -PassThru
    if (-not $p.WaitForExit(60000)) { $p.Kill(); throw "The app takes too long to draw a screen." }
    if (-not (Test-Path "$try\keys.png")) { throw "The app can't draw its own screens." }
} finally { Remove-Item Env:KEYTRAY_HOME, Env:KEYTRAY_PAD }

if (Test-Path build\Keytray) { Remove-Item build\Keytray -Recurse -Force }
Move-Item $new build\Keytray
Remove-Item build\bundle-win -Recurse -Force
if ($Package) {
    New-Item -ItemType Directory build\release -Force | Out-Null
    $zip = 'build\release\Keytray-Windows-x64.zip'
    if (Test-Path $zip) { Remove-Item $zip }
    Compress-Archive build\Keytray $zip
    Get-Item $zip | ForEach-Object { "$($_.FullName), $([math]::Round($_.Length / 1MB, 1)) MB" }
}
"$(Resolve-Path build\Keytray), version $version"
