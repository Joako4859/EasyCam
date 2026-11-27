# Instala la camara virtual "Webcam USB". Requiere PowerShell como administrador.
#Requires -RunAsAdministrator
$ErrorActionPreference = 'Stop'

$target = Join-Path $env:ProgramFiles 'WebcamUsb'
$data = Join-Path $env:ProgramData 'WebcamUsb'

$source = @(
    (Join-Path $PSScriptRoot 'vcam.dll'),
    (Join-Path $PSScriptRoot '..\pc\build\Release\vcam.dll')
) | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if (-not $source) { throw 'No se encuentra vcam.dll. Compila el proyecto primero.' }

if (Get-Process -Name 'webcam-usb' -ErrorAction SilentlyContinue) {
    throw 'Cierra el programa Webcam USB antes de instalar.'
}

# Los servicios de camara cargan la DLL; se detienen y Windows los inicia cuando hacen falta.
foreach ($name in 'FrameServerMonitor', 'FrameServer') {
    Stop-Service -Name $name -Force -ErrorAction SilentlyContinue
}

# La DLL no puede estar dentro del perfil del usuario: los servicios no la podrian leer.
New-Item -ItemType Directory -Force -Path $target | Out-Null
try {
    Copy-Item -LiteralPath $source -Destination (Join-Path $target 'vcam.dll') -Force
} catch {
    throw "No se pudo copiar la DLL. Cierra los navegadores y otras apps con camara. $_"
}

$dll = Join-Path $target 'vcam.dll'
$process = Start-Process -FilePath "$env:SystemRoot\System32\regsvr32.exe" -ArgumentList '/s', "`"$dll`"" -Wait -PassThru
if ($process.ExitCode -ne 0) { throw "regsvr32 fallo con el codigo $($process.ExitCode)." }

# Carpeta del video compartido: usuarios escriben; los servicios y las apps solo leen.
New-Item -ItemType Directory -Force -Path $data | Out-Null
& "$env:SystemRoot\System32\icacls.exe" $data /grant '*S-1-5-32-545:(OI)(CI)M' '*S-1-5-19:(OI)(CI)R' '*S-1-15-2-1:(OI)(CI)R' | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'No se pudieron asignar los permisos de la carpeta de datos.' }

Write-Host 'Camara "Webcam USB" instalada.' -ForegroundColor Green
