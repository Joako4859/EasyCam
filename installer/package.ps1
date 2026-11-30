# Compila todo y arma dist\WebcamUsb, la carpeta que se instala.
# Uso (desde la raiz del proyecto):  .\installer\package.ps1
$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot -Parent
. "$root\scripts\env.ps1"
$dist = Join-Path $root 'dist\WebcamUsb'

# Los mismos nombres que usan install.ps1 y uninstall.ps1.
$files = @(
    'webcam-usb.exe', 'vcam.dll', 'adb.exe', 'AdbWinApi.dll', 'AdbWinUsbApi.dll',
    'webcam-usb.apk', 'install.ps1', 'uninstall.ps1', 'get-adb.ps1', 'README.md'
)

function Invoke-Step([scriptblock]$Step) {
    & $Step
    if ($LASTEXITCODE -ne 0) { throw "Fallo: $Step" }
}

if (-not (Test-Path "$root\pc\build\CMakeCache.txt")) {
    Invoke-Step { cmake --preset x64 -S "$root\pc" }
}
Invoke-Step { cmake --build "$root\pc\build" --config Release }
Invoke-Step { & "$root\android\gradlew.bat" -p "$root\android" assembleDebug --console=plain -q }

$tools = Join-Path $env:ANDROID_HOME 'platform-tools'
$sources = @{
    'webcam-usb.exe'   = "$root\pc\build\Release\webcam-usb.exe"
    'vcam.dll'         = "$root\pc\build\Release\vcam.dll"
    'adb.exe'          = "$tools\adb.exe"
    'AdbWinApi.dll'    = "$tools\AdbWinApi.dll"
    'AdbWinUsbApi.dll' = "$tools\AdbWinUsbApi.dll"
    'webcam-usb.apk'   = "$root\android\app\build\outputs\apk\debug\app-debug.apk"
    'install.ps1'      = "$root\installer\install.ps1"
    'uninstall.ps1'    = "$root\installer\uninstall.ps1"
    'get-adb.ps1'      = "$root\installer\get-adb.ps1"
    'README.md'        = "$root\README.md"
}

New-Item -ItemType Directory -Force -Path $dist | Out-Null
foreach ($name in $files) {
    Copy-Item -LiteralPath $sources[$name] -Destination (Join-Path $dist $name) -Force
}
# Licencias de lo que se redistribuye.
Copy-Item -LiteralPath "$tools\NOTICE.txt" -Destination (Join-Path $dist 'NOTICE-platform-tools.txt') -Force
Copy-Item -LiteralPath "$root\pc\vcam\NOTICE" -Destination (Join-Path $dist 'NOTICE-vcam.txt') -Force

Write-Host "Listo: $dist" -ForegroundColor Green
