# Pruebas de installer\phone-app.ps1 con un adb falso: no toca ningun celular.
# Uso:  .\scripts\test-phone-app.ps1
$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot -Parent
$script = Join-Path $root 'installer\phone-app.ps1'
$work = Join-Path $env:TEMP ('wcu_phone_' + [guid]::NewGuid().ToString('N'))
$failures = 0

function Assert-That([bool]$Condition, [string]$Message) {
    if (-not $Condition) { Write-Host "  FALLO: $Message" -ForegroundColor Red; $script:failures++ }
}

# Ejecuta el script con un adb falso en una carpeta con espacios.
function Invoke-Phone([string]$Name, [string]$Devices, [string]$Install) {
    $folder = Join-Path $work "$Name con espacios"
    New-Item -ItemType Directory -Path $folder | Out-Null
    $adb = Join-Path $folder 'adb.cmd'
    $apk = Join-Path $folder 'EasyCam.apk'
    Set-Content -LiteralPath $apk -Value 'apk'
    Set-Content -LiteralPath (Join-Path $folder 'devices.txt') -Value "List of devices attached`r`n$Devices"
    Set-Content -LiteralPath $adb -Encoding Ascii -Value @"
@echo off
echo %*>>"%~dp0llamadas.txt"
if "%~1"=="devices" (type "%~dp0devices.txt" & exit /b 0)
if not "%~1"=="-d" exit /b 0
$Install
"@
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $global:LASTEXITCODE = $null
    & $script -Adb $adb -Apk $apk -TimeoutSeconds 3 | Out-Null
    $code = $global:LASTEXITCODE
    [pscustomobject]@{
        Code = $code
        Seconds = $watch.Elapsed.TotalSeconds
        Calls = @(Get-Content -LiteralPath (Join-Path $folder 'llamadas.txt') -ErrorAction SilentlyContinue)
        Apk = $apk
    }
}

try {
    $ready = "ABC123XYZ0`tdevice"

    Write-Host 'instala en un celular autorizado'
    $r = Invoke-Phone 'bien' $ready 'exit /b 0'
    Assert-That ($r.Code -eq 0) "codigo $($r.Code)"
    $install = @($r.Calls | Where-Object { $_ -like '-d install -r*' })
    Assert-That ($install.Count -eq 1 -and $install[0].Contains("`"$($r.Apk)`"")) "llamadas: $($r.Calls -join ' | ')"
    Assert-That ($r.Calls[-1] -eq 'kill-server') 'no cerro adb'

    Write-Host 'sin celular autorizado no instala'
    foreach ($case in @{ Name = 'nada'; Devices = '' }, @{ Name = 'sinpermiso'; Devices = "ABC123XYZ0`tunauthorized" }) {
        $r = Invoke-Phone $case.Name $case.Devices 'exit /b 0'
        Assert-That ($r.Code -eq 2) "$($case.Name): codigo $($r.Code)"
        Assert-That (-not ($r.Calls -like '-d install*')) "$($case.Name): intento instalar"
        Assert-That ($r.Calls[-1] -eq 'kill-server') "$($case.Name): no cerro adb"
    }

    Write-Host 'avisa si la instalacion falla'
    $r = Invoke-Phone 'falla' $ready 'exit /b 1'
    Assert-That ($r.Code -eq 3) "codigo $($r.Code)"

    Write-Host 'no se queda esperando al celular'
    $r = Invoke-Phone 'lento' $ready "ping -n 30 127.0.0.1 >nul`r`nexit /b 0"
    Assert-That ($r.Code -eq 4) "codigo $($r.Code)"
    Assert-That ($r.Seconds -lt 20) "tardo $($r.Seconds) s"
    Assert-That ($r.Calls[-1] -eq 'kill-server') 'no cerro adb'
} finally {
    Start-Sleep -Milliseconds 300
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}

if ($failures) { Write-Host "$failures fallo(s)" -ForegroundColor Red; exit 1 }
Write-Host 'Todas las pruebas de la app del celular pasan.' -ForegroundColor Green
exit 0  # si no, queda el codigo del ultimo escenario
