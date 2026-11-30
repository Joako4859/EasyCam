# Instala Webcam USB. Requiere PowerShell como administrador.
#Requires -RunAsAdministrator
$ErrorActionPreference = 'Stop'

$target = Join-Path $env:ProgramFiles 'WebcamUsb'
$data = Join-Path $env:ProgramData 'WebcamUsb'
$shortcut = Join-Path $env:ProgramData 'Microsoft\Windows\Start Menu\Programs\Webcam USB.lnk'

$files = @(
    'webcam-usb.exe', 'vcam.dll', 'adb.exe', 'AdbWinApi.dll', 'AdbWinUsbApi.dll',
    'webcam-usb.apk', 'install.ps1', 'uninstall.ps1', 'get-adb.ps1', 'README.md'
)

# Se instala desde la carpeta empaquetada: la de este script o dist\WebcamUsb.
$source = @($PSScriptRoot, (Join-Path $PSScriptRoot '..\dist\WebcamUsb')) |
    Where-Object { Test-Path -LiteralPath (Join-Path $_ 'webcam-usb.exe') } | Select-Object -First 1
if (-not $source) { throw 'No hay nada que instalar. Ejecuta antes installer\package.ps1.' }
# La descarga publicada no trae adb: se conserva el instalado o se baja de Google.
$adbFiles = @('adb.exe', 'AdbWinApi.dll', 'AdbWinUsbApi.dll')
$missing = $files | Where-Object { $_ -notin $adbFiles -and -not (Test-Path -LiteralPath (Join-Path $source $_)) }
if ($missing) { throw "Faltan archivos en ${source}: $($missing -join ', ')." }
if ((Resolve-Path -LiteralPath $source).Path -eq $target) {
    throw 'Ejecuta el instalador desde la carpeta empaquetada, no desde la instalada.'
}

if (Get-Process -Name 'webcam-usb' -ErrorAction SilentlyContinue) {
    throw 'Cierra el programa Webcam USB antes de instalar.'
}

# Una version instalada puede tener adb abierto y bloquear sus archivos.
$installedAdb = Join-Path $target 'adb.exe'
if (Test-Path -LiteralPath $installedAdb) { & $installedAdb kill-server }

# Se descarga antes de cambiar nada: si no se aceptan las condiciones, todo queda como estaba.
$inSource = @($adbFiles | Where-Object { Test-Path -LiteralPath (Join-Path $source $_) }).Count
$inTarget = @($adbFiles | Where-Object { Test-Path -LiteralPath (Join-Path $target $_) }).Count
$downloaded = $false
if ($inSource -lt $adbFiles.Count -and $inTarget -lt $adbFiles.Count) {
    New-Item -ItemType Directory -Force -Path $target | Out-Null
    & (Join-Path $source 'get-adb.ps1') -Destination $target
    $downloaded = $true
}

# Los servicios de camara cargan la DLL; se detienen y Windows los inicia cuando hacen falta.
foreach ($name in 'FrameServerMonitor', 'FrameServer') {
    Stop-Service -Name $name -Force -ErrorAction SilentlyContinue
}

# La DLL no puede estar dentro del perfil del usuario: los servicios no la podrian leer.
New-Item -ItemType Directory -Force -Path $target | Out-Null
foreach ($name in @($files) + @('NOTICE-platform-tools.txt', 'NOTICE-vcam.txt')) {
    $from = Join-Path $source $name
    if (-not (Test-Path -LiteralPath $from)) { continue }
    # Una copia suelta o incompleta de adb no pisa la que se acaba de verificar.
    if ($downloaded -and ($name -in $adbFiles -or $name -eq 'NOTICE-platform-tools.txt')) { continue }
    try {
        Copy-Item -LiteralPath $from -Destination (Join-Path $target $name) -Force
    } catch {
        throw "No se pudo copiar $name. Cierra los navegadores y otras apps con camara. $_"
    }
}

$dll = Join-Path $target 'vcam.dll'
$process = Start-Process -FilePath "$env:SystemRoot\System32\regsvr32.exe" -ArgumentList '/s', "`"$dll`"" -Wait -PassThru
if ($process.ExitCode -ne 0) { throw "regsvr32 fallo con el codigo $($process.ExitCode)." }

# Carpeta del video compartido: usuarios escriben; los servicios y las apps solo leen.
New-Item -ItemType Directory -Force -Path $data | Out-Null
& "$env:SystemRoot\System32\icacls.exe" $data /grant '*S-1-5-32-545:(OI)(CI)M' '*S-1-5-19:(OI)(CI)R' '*S-1-15-2-1:(OI)(CI)R' | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'No se pudieron asignar los permisos de la carpeta de datos.' }

$link = (New-Object -ComObject WScript.Shell).CreateShortcut($shortcut)
$link.TargetPath = Join-Path $target 'webcam-usb.exe'
$link.WorkingDirectory = $target
$link.Save()

Write-Host 'Webcam USB instalada. Abrela desde el menu Inicio.' -ForegroundColor Green

# La app del celular, si hay uno conectado por USB y autorizado.
$adb = Join-Path $target 'adb.exe'
$devices = & $adb devices
if ($devices -match "`tdevice$") {
    & $adb -d install -r (Join-Path $target 'webcam-usb.apk')
    if ($LASTEXITCODE -ne 0) {
        Write-Host 'No se pudo instalar la app en el celular (ver el mensaje de arriba).' -ForegroundColor Yellow
    } else {
        Write-Host 'App instalada en el celular.' -ForegroundColor Green
    }
} else {
    Write-Host 'No hay un celular autorizado: conectalo y vuelve a ejecutar este script para instalar la app.' -ForegroundColor Yellow
}
# Se cierra el adb abierto como administrador; el programa abrira el suyo.
& $adb kill-server
