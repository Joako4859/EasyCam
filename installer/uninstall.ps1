# Quita Webcam USB de la PC. Requiere PowerShell como administrador.
#Requires -RunAsAdministrator
$ErrorActionPreference = 'Stop'

$target = Join-Path $env:ProgramFiles 'WebcamUsb'
$data = Join-Path $env:ProgramData 'WebcamUsb'
$shortcut = Join-Path $env:ProgramData 'Microsoft\Windows\Start Menu\Programs\Webcam USB.lnk'

$files = @(
    'webcam-usb.exe', 'vcam.dll', 'adb.exe', 'AdbWinApi.dll', 'AdbWinUsbApi.dll',
    'webcam-usb.apk', 'install.ps1', 'uninstall.ps1', 'get-adb.ps1', 'README.md'
)

if (Get-Process -Name 'webcam-usb' -ErrorAction SilentlyContinue) {
    throw 'Cierra el programa Webcam USB antes de desinstalar.'
}

$installedAdb = Join-Path $target 'adb.exe'
if (Test-Path -LiteralPath $installedAdb) { & $installedAdb kill-server }

foreach ($name in 'FrameServerMonitor', 'FrameServer') {
    Stop-Service -Name $name -Force -ErrorAction SilentlyContinue
}

$dll = Join-Path $target 'vcam.dll'
if (Test-Path -LiteralPath $dll) {
    $process = Start-Process -FilePath "$env:SystemRoot\System32\regsvr32.exe" -ArgumentList '/u', '/s', "`"$dll`"" -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw "regsvr32 fallo con el codigo $($process.ExitCode)." }
}

# Solo se borran los archivos propios; una carpeta con otras cosas se deja.
$own = @(foreach ($name in @($files) + @('NOTICE-platform-tools.txt', 'NOTICE-vcam.txt')) { Join-Path $target $name })
$own += Join-Path $data 'frames.bin'
$own += $shortcut
foreach ($path in $own) {
    if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Force }
}
foreach ($folder in $target, $data) {
    if ((Test-Path -LiteralPath $folder) -and -not (Get-ChildItem -LiteralPath $folder -Force)) {
        Remove-Item -LiteralPath $folder -Force
    }
}

Write-Host 'Webcam USB desinstalada. Tus ajustes y la app del celular se conservan.' -ForegroundColor Green
