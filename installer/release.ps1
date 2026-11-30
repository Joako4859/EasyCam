# Arma el ZIP que se publica en GitHub a partir de dist\WebcamUsb (ejecuta antes package.ps1).
# No incluye adb: install.ps1 lo descarga de Google con get-adb.ps1.
# Uso (desde la raiz):  .\installer\release.ps1 -Version 1.0.0
param([Parameter(Mandatory)][ValidatePattern('^\d+\.\d+\.\d+$')][string]$Version)
$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot -Parent
$dist = Join-Path $root 'dist\WebcamUsb'

$included = @(
    'webcam-usb.exe', 'vcam.dll', 'webcam-usb.apk', 'install.ps1', 'uninstall.ps1', 'get-adb.ps1',
    'README.md', 'NOTICE-vcam.txt'
)
$paths = foreach ($name in $included) {
    $path = Join-Path $dist $name
    if (-not (Test-Path -LiteralPath $path)) { throw "Falta $name en $dist. Ejecuta installer\package.ps1." }
    $path
}

$zip = Join-Path $root "dist\EasyCam-$Version.zip"
Compress-Archive -LiteralPath $paths -DestinationPath $zip -Force
$hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLower()
Write-Host "Listo: $zip" -ForegroundColor Green
Write-Host "SHA-256: $hash"
