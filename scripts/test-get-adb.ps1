# Pruebas de installer\get-adb.ps1 sin salir a Internet: los ZIP se arman con las
# platform-tools ya instaladas en esta PC.  Uso:  .\scripts\test-get-adb.ps1
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem

$root = Split-Path $PSScriptRoot -Parent
$script = Join-Path $root 'installer\get-adb.ps1'
$tools = 'E:\dev-tools\android-sdk\platform-tools'
$names = 'adb.exe', 'AdbWinApi.dll', 'AdbWinUsbApi.dll'
$work = Join-Path $env:TEMP ('wcu_getadb_' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work | Out-Null
$failures = 0

function Assert-That([bool]$Condition, [string]$Message) {
    if (-not $Condition) { Write-Host "  FALLO: $Message" -ForegroundColor Red; $script:failures++ }
}

# ZIP con la misma forma que el de Google. $Change altera la carpeta antes de comprimir.
function New-FakeZip([string]$Name, [scriptblock]$Change) {
    $folder = Join-Path $work "$Name\platform-tools"
    New-Item -ItemType Directory -Path $folder | Out-Null
    foreach ($file in $names + 'NOTICE.txt') { Copy-Item -LiteralPath (Join-Path $tools $file) -Destination $folder }
    if ($Change) { & $Change $folder }
    $zip = Join-Path $work "$Name.zip"
    [IO.Compression.ZipFile]::CreateFromDirectory((Join-Path $work $Name), $zip)
    ([uri]$zip).AbsoluteUri
}

# Ejecuta el descargador y devuelve el mensaje de error, o vacio si termino bien.
function Invoke-Getter([string]$Name, [string]$Url, [string]$Answer = 'ACEPTO') {
    $destination = Join-Path $work "destino-$Name"
    New-Item -ItemType Directory -Path $destination | Out-Null
    $message = ''
    try { & $script -Destination $destination -Url $Url -Ask { $Answer }.GetNewClosure() | Out-Null }
    catch { $message = "$($_.Exception.Message)" }
    [pscustomobject]@{ Error = $message; Files = @(Get-ChildItem -LiteralPath $destination -Force | ForEach-Object Name) }
}

try {
    Write-Host 'copia los tres archivos firmados por Google'
    $r = Invoke-Getter 'bueno' (New-FakeZip 'bueno')
    Assert-That ($r.Error -eq '') "error inesperado: $($r.Error)"
    foreach ($file in $names + 'NOTICE-platform-tools.txt') { Assert-That ($r.Files -contains $file) "falta $file" }
    Assert-That ($r.Files.Count -eq 4) "sobran archivos: $($r.Files -join ', ')"

    Write-Host 'rechaza un archivo modificado'
    $url = New-FakeZip 'alterado' { param($f) Add-Content -LiteralPath (Join-Path $f 'AdbWinApi.dll') -Value 'x' }
    $r = Invoke-Getter 'alterado' $url
    Assert-That ($r.Error -match 'firma') "no lo rechazo: '$($r.Error)'"
    Assert-That ($r.Files.Count -eq 0) "quedaron archivos: $($r.Files -join ', ')"

    Write-Host 'rechaza un archivo sin firma'
    $url = New-FakeZip 'sinfirma' { param($f) Set-Content -LiteralPath (Join-Path $f 'adb.exe') -Value 'no soy adb' }
    $r = Invoke-Getter 'sinfirma' $url
    Assert-That ($r.Error -match 'firma') "no lo rechazo: '$($r.Error)'"
    Assert-That ($r.Files.Count -eq 0) 'quedaron archivos'

    Write-Host 'rechaza un archivo firmado por otra empresa'
    $url = New-FakeZip 'otro' { param($f) Copy-Item -LiteralPath "$env:SystemRoot\explorer.exe" -Destination (Join-Path $f 'adb.exe') -Force }
    $r = Invoke-Getter 'otro' $url
    Assert-That ($r.Error -match 'firma') "no lo rechazo: '$($r.Error)'"
    Assert-That ($r.Files.Count -eq 0) 'quedaron archivos'

    Write-Host 'rechaza un ZIP incompleto'
    $url = New-FakeZip 'incompleto' { param($f) Remove-Item -LiteralPath (Join-Path $f 'AdbWinUsbApi.dll') }
    $r = Invoke-Getter 'incompleto' $url
    Assert-That ($r.Error -match 'AdbWinUsbApi') "no lo dijo: '$($r.Error)'"
    Assert-That ($r.Files.Count -eq 0) 'quedaron archivos'

    Write-Host 'sin aceptar las condiciones no descarga nada'
    foreach ($answer in '', 'no', 'acepto', 's') {
        $r = Invoke-Getter "no-$([guid]::NewGuid().ToString('N'))" 'file:///C:/no/existe.zip' $answer
        Assert-That ($r.Error -match 'condiciones') "respuesta '$answer': '$($r.Error)'"
        Assert-That ($r.Files.Count -eq 0) 'quedaron archivos'
    }

    Write-Host 'un fallo de descarga se explica y no deja restos'
    $r = Invoke-Getter 'caida' 'file:///C:/no/existe.zip'
    Assert-That ($r.Error -match 'descargar') "mensaje: '$($r.Error)'"
    Assert-That ($r.Files.Count -eq 0) 'quedaron archivos'

    Write-Host 'la direccion por defecto es la oficial de Google'
    $text = Get-Content -LiteralPath $script -Raw
    Assert-That ($text -match [regex]::Escape("https://dl.google.com/android/repository/platform-tools-latest-windows.zip")) 'otra direccion'
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}

if ($failures) { Write-Host "$failures fallo(s)" -ForegroundColor Red; exit 1 }
Write-Host 'Todas las pruebas del descargador pasan.' -ForegroundColor Green
