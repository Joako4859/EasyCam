# Compila todo y arma las descargas: dist\EasyCam-Setup-<version>.exe y
# dist\EasyCam-<version>.apk.
# Uso (desde la raiz del proyecto):  .\installer\package.ps1 -Version 1.1.0
param([Parameter(Mandatory)][ValidatePattern('^\d+\.\d+\.\d+$')][string]$Version)
$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot -Parent
. "$root\scripts\env.ps1"
$iscc = "$DevTools\innosetup\ISCC.exe"
$dist = Join-Path $root 'dist'
$stage = Join-Path $dist 'EasyCam'

function Invoke-Step([scriptblock]$Step) {
    & $Step
    if ($LASTEXITCODE -ne 0) { throw "Fallo: $Step" }
}

if (-not (Select-String -LiteralPath "$root\android\app\build.gradle.kts" -SimpleMatch "versionName = `"$Version`"" -Quiet)) {
    throw "La version $Version no es el versionName de android\app\build.gradle.kts."
}
if (-not (Test-Path -LiteralPath $iscc)) { throw "Falta Inno Setup: $iscc" }

if (-not (Test-Path "$root\pc\build\CMakeCache.txt")) {
    Invoke-Step { cmake --preset x64 -S "$root\pc" }
}
Invoke-Step { cmake --build "$root\pc\build" --config Release }
Invoke-Step { & "$root\android\gradlew.bat" -p "$root\android" assembleDebug --console=plain -q }

$sources = @{
    'EasyCam.exe'     = "$root\pc\build\Release\EasyCam.exe"
    'vcam.dll'        = "$root\pc\build\Release\vcam.dll"
    'EasyCam.apk'     = "$root\android\app\build\outputs\apk\debug\app-debug.apk"
    'NOTICE-vcam.txt' = "$root\pc\vcam\NOTICE"
    'README.md'       = "$root\README.md"
}
New-Item -ItemType Directory -Force -Path $stage | Out-Null
foreach ($name in $sources.Keys) {
    Copy-Item -LiteralPath $sources[$name] -Destination (Join-Path $stage $name) -Force
}

Invoke-Step { & $iscc /Qp "/DAppVersion=$Version" "/DStageDir=$stage" "/DOutputDir=$dist" "$root\installer\easycam.iss" }
Copy-Item -LiteralPath (Join-Path $stage 'EasyCam.apk') -Destination (Join-Path $dist "EasyCam-$Version.apk") -Force

foreach ($name in "EasyCam-Setup-$Version.exe", "EasyCam-$Version.apk") {
    $path = Join-Path $dist $name
    Write-Host "Listo: $path" -ForegroundColor Green
    Write-Host "SHA-256: $((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLower())"
}
