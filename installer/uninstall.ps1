# Quita la camara virtual "Webcam USB". Requiere PowerShell como administrador.
#Requires -RunAsAdministrator
$ErrorActionPreference = 'Stop'

$target = Join-Path $env:ProgramFiles 'WebcamUsb'
$data = Join-Path $env:ProgramData 'WebcamUsb'
$dll = Join-Path $target 'vcam.dll'

if (Get-Process -Name 'webcam-usb' -ErrorAction SilentlyContinue) {
    throw 'Cierra el programa Webcam USB antes de desinstalar.'
}

foreach ($name in 'FrameServerMonitor', 'FrameServer') {
    Stop-Service -Name $name -Force -ErrorAction SilentlyContinue
}

if (Test-Path -LiteralPath $dll) {
    $process = Start-Process -FilePath "$env:SystemRoot\System32\regsvr32.exe" -ArgumentList '/u', '/s', "`"$dll`"" -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw "regsvr32 fallo con el codigo $($process.ExitCode)." }
    Remove-Item -LiteralPath $dll -Force
}

# Solo se borran los archivos propios; una carpeta con otras cosas se deja.
$frames = Join-Path $data 'frames.bin'
if (Test-Path -LiteralPath $frames) { Remove-Item -LiteralPath $frames -Force }
foreach ($folder in $target, $data) {
    if ((Test-Path -LiteralPath $folder) -and -not (Get-ChildItem -LiteralPath $folder -Force)) {
        Remove-Item -LiteralPath $folder -Force
    }
}

Write-Host 'Camara "Webcam USB" desinstalada.' -ForegroundColor Green
