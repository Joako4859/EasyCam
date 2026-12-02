# Pruebas de installer\easycam.iss: se compila una version de prueba (sin administrador, en
# carpetas temporales, sin tocar camara ni celular) y se instala y desinstala de verdad.
# El adb "descargado" es un ZIP local con las platform-tools de esta PC.
# Uso:  .\scripts\test-installer.ps1
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem

$root = Split-Path $PSScriptRoot -Parent
$iscc = 'E:\dev-tools\innosetup\ISCC.exe'
$tools = 'E:\dev-tools\android-sdk\platform-tools'
$adbFiles = 'adb.exe', 'AdbWinApi.dll', 'AdbWinUsbApi.dll'
$appFiles = 'EasyCam.exe', 'vcam.dll', 'EasyCam.apk', 'NOTICE-vcam.txt', 'README.md'
$work = Join-Path $env:TEMP ('wcu_inno_' + [guid]::NewGuid().ToString('N'))
$testRoot = Join-Path $work 'pc'
$app = Join-Path $testRoot 'app'
$marker = Join-Path $testRoot 'vieja-quitada.txt'
$data = Join-Path $testRoot 'data'
$frames = Join-Path $data 'frames.bin'
$failures = 0

function Assert-That([bool]$Condition, [string]$Message) {
    if (-not $Condition) { Write-Host "  FALLO: $Message" -ForegroundColor Red; $script:failures++ }
}

function New-Installer([string]$Name, [string]$AdbUrl) {
    $output = Join-Path $work "salida-$Name"
    & $iscc /Qp '/DAppVersion=1.1.0' "/DStageDir=$stage" "/DOutputDir=$output" "/DTestRoot=$testRoot" "/DAdbUrl=$AdbUrl" "$root\installer\easycam.iss" | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "ISCC fallo con el codigo $LASTEXITCODE." }
    Join-Path $output 'EasyCam-Setup-1.1.0.exe'
}

# Instala en silencio y devuelve el codigo de salida.
function Invoke-Setup([string]$Installer, [string[]]$Extra) {
    $log = Join-Path $work ('registro-' + [guid]::NewGuid().ToString('N') + '.log')
    $arguments = @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', "/LOG=`"$log`"") + $Extra
    (Start-Process -FilePath $Installer -ArgumentList $arguments -Wait -PassThru).ExitCode
}

function Test-Link([string]$Path) {
    $item = Get-Item -LiteralPath $Path -Force -ErrorAction SilentlyContinue
    [bool]($item -and ($item.Attributes -band [IO.FileAttributes]::ReparsePoint))
}

function Test-Fails([scriptblock]$Action) {
    try { & $Action | Out-Null; $false } catch { $true }
}

# Un usuario sin permisos solo puede leer y escribir el video: no crear, borrar ni
# cambiar la carpeta (podria convertirla en un enlace hacia archivos del sistema).
function Assert-VideoFolder {
    Assert-That (Test-Path -LiteralPath $data -PathType Container) 'no hay carpeta de video'
    Assert-That (-not (Test-Link $data)) 'la carpeta de video sigue siendo un enlace'
    Assert-That (Test-Path -LiteralPath $frames -PathType Leaf) 'no se creo frames.bin'
    if (-not (Test-Path -LiteralPath $frames -PathType Leaf)) { return }
    $failed = Test-Fails {
        $stream = [IO.File]::Open($frames, 'Open', 'ReadWrite', 'ReadWrite')
        try { $stream.SetLength(4096) } finally { $stream.Dispose() }
    }
    Assert-That (-not $failed) 'no se puede escribir el video'
    Assert-That (Test-Fails { [IO.File]::WriteAllText((Join-Path $data 'intruso.txt'), 'x') }) 'se pueden crear archivos'
    Assert-That (Test-Fails { [IO.File]::Delete($frames) }) 'se puede borrar frames.bin'
    $readers = (Get-Acl -LiteralPath $data).GetAccessRules($true, $true, [Security.Principal.SecurityIdentifier]) |
        ForEach-Object { $_.IdentityReference.Value }
    foreach ($sid in 'S-1-5-19', 'S-1-15-2-1', 'S-1-5-18', 'S-1-5-32-544') {
        Assert-That ($readers -contains $sid) "falta el permiso de $sid"
    }
}

# Devuelve el control de la carpeta de prueba para poder borrarla sin administrador.
function Restore-Access {
    if ((Test-Path -LiteralPath $data) -and -not (Test-Link $data)) {
        & "$env:SystemRoot\System32\icacls.exe" $data /reset /T /Q | Out-Null
    }
}

function Get-AppFiles {
    if (-not (Test-Path -LiteralPath $app)) { return @() }
    @(Get-ChildItem -LiteralPath $app -Recurse -File -Force | ForEach-Object Name)
}

try {
    $stage = Join-Path $work 'stage'
    New-Item -ItemType Directory -Path $stage, (Join-Path $testRoot 'old'), (Join-Path $work 'zip\platform-tools') | Out-Null
    foreach ($file in $appFiles) { Set-Content -LiteralPath (Join-Path $stage $file) -Value $file }
    foreach ($file in $adbFiles + 'NOTICE.txt') {
        Copy-Item -LiteralPath (Join-Path $tools $file) -Destination (Join-Path $work 'zip\platform-tools')
    }
    $zip = Join-Path $work 'platform-tools.zip'
    [IO.Compression.ZipFile]::CreateFromDirectory((Join-Path $work 'zip'), $zip)
    Set-Content -LiteralPath (Join-Path $testRoot 'old\uninstall.ps1') -Value "Set-Content -LiteralPath '$marker' -Value 'si'"

    $good = New-Installer 'bueno' ([uri]$zip).AbsoluteUri
    $bad = New-Installer 'sinred' 'file:///C:/no/existe.zip'

    Write-Host 'a. sin aceptar las condiciones no instala nada'
    $code = Invoke-Setup $good @()
    Assert-That ($code -ne 0) "codigo $code"
    Assert-That (@(Get-AppFiles).Count -eq 0) "quedaron archivos: $(Get-AppFiles)"
    Assert-That (-not (Test-Path -LiteralPath $marker)) 'quito la version anterior'

    Write-Host 'b. si la descarga falla no cambia nada'
    $code = Invoke-Setup $bad @('/ACCEPTADB=1')
    Assert-That ($code -ne 0) "codigo $code"
    Assert-That (@(Get-AppFiles).Count -eq 0) "quedaron archivos: $(Get-AppFiles)"
    Assert-That (-not (Test-Path -LiteralPath $marker)) 'quito la version anterior'

    Write-Host 'f. con el programa abierto no instala'
    $held = New-Object System.Threading.Mutex($false, 'Local\WebcamUsbApp-prueba')
    try {
        $code = Invoke-Setup $good @('/ACCEPTADB=1')
        Assert-That ($code -ne 0) "codigo $code"
        Assert-That (@(Get-AppFiles).Count -eq 0) "quedaron archivos: $(Get-AppFiles)"
    } finally { $held.Dispose() }

    Write-Host 'c. instala, baja adb y quita la version anterior'
    # Alguien dejo en el lugar de la carpeta de video un enlace hacia otra carpeta.
    $victim = Join-Path $testRoot 'victima'
    New-Item -ItemType Directory -Path $victim | Out-Null
    Set-Content -LiteralPath (Join-Path $victim 'intacto.txt') -Value 'no tocar'
    $victimAcl = (Get-Acl -LiteralPath $victim).Sddl
    New-Item -ItemType Junction -Path $data -Target $victim | Out-Null
    $code = Invoke-Setup $good @('/ACCEPTADB=1')
    Assert-That ($code -eq 0) "codigo $code"
    $present = Get-AppFiles
    foreach ($file in $appFiles + $adbFiles + 'NOTICE-platform-tools.txt' + 'phone-app.ps1') {
        Assert-That ($present -contains $file) "falta $file"
    }
    Assert-That (-not ($present -contains 'get-adb.ps1')) 'quedo get-adb.ps1 instalado'
    Assert-That (-not (Get-ChildItem -LiteralPath $app -Directory -ErrorAction SilentlyContinue)) 'quedaron carpetas de descarga'
    Assert-That (Test-Path -LiteralPath $marker) 'no quito la version anterior'
    Assert-That ((Get-Acl -LiteralPath $victim).Sddl -eq $victimAcl) 'cambio los permisos de otra carpeta'
    Assert-That (@(Get-ChildItem -LiteralPath $victim -Force).Count -eq 1) 'escribio en otra carpeta'
    Assert-VideoFolder

    Write-Host 'd. reinstalar no vuelve a descargar'
    $code = Invoke-Setup $bad @()
    Assert-That ($code -eq 0) "codigo $code"
    Assert-That (@(Get-AppFiles) -contains 'adb.exe') 'se perdio adb'
    Assert-VideoFolder

    Write-Host 'e. desinstalar quita todo'
    Restore-Access
    New-Item -ItemType Directory -Force -Path $data | Out-Null
    Set-Content -LiteralPath $frames -Value 'video'
    $uninstaller = Join-Path $app 'unins000.exe'
    Assert-That (Test-Path -LiteralPath $uninstaller) 'no hay desinstalador'
    if (Test-Path -LiteralPath $uninstaller) {
        $code = (Start-Process -FilePath $uninstaller -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -Wait -PassThru).ExitCode
        Assert-That ($code -eq 0) "codigo $code"
        for ($i = 0; $i -lt 50 -and (Test-Path -LiteralPath $app); $i++) { Start-Sleep -Milliseconds 200 }
        Assert-That (-not (Test-Path -LiteralPath $app)) "quedo la carpeta: $(Get-AppFiles)"
        Assert-That (-not (Test-Path -LiteralPath $data)) 'quedo el video compartido'
    }
} finally {
    # Si algo fallo a mitad, no dejar la instalacion de prueba registrada.
    Restore-Access
    $left = Join-Path $app 'unins000.exe'
    if (Test-Path -LiteralPath $left) {
        Start-Process -FilePath $left -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -Wait
    }
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}

if ($failures) { Write-Host "$failures fallo(s)" -ForegroundColor Red; exit 1 }
Write-Host 'Todas las pruebas del instalador pasan.' -ForegroundColor Green
