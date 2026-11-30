# Descarga de Google las platform-tools de Android y copia adb a la carpeta indicada.
# Pide aceptar las condiciones de Google y comprueba que los archivos esten firmados por
# Google antes de copiarlos. Lo llama install.ps1 cuando adb no viene en la carpeta.
# Uso:  .\get-adb.ps1 -Destination <carpeta>
param(
    [Parameter(Mandatory)][string]$Destination,
    [string]$Url = 'https://dl.google.com/android/repository/platform-tools-latest-windows.zip',
    [scriptblock]$Ask = { Read-Host 'Escribe ACEPTO para aceptarlas y descargar adb' }
)
$ErrorActionPreference = 'Stop'
$needed = @('adb.exe', 'AdbWinApi.dll', 'AdbWinUsbApi.dll')

Write-Host ''
Write-Host 'Webcam USB necesita adb, la herramienta de Google que comunica la PC con el celular.'
Write-Host 'Se descargaran las "SDK Platform-Tools" (unos pocos MB) desde:'
Write-Host "  $Url"
Write-Host 'Antes debes aceptar las condiciones del SDK de Android. Puedes leerlas en:'
Write-Host '  https://developer.android.com/studio/terms'
if ("$(& $Ask)".Trim() -cne 'ACEPTO') {
    throw 'No se aceptaron las condiciones de Google: no se descargo nada.'
}

# La carpeta de trabajo va dentro del destino: en Archivos de programa solo un
# administrador puede cambiar los archivos entre la comprobacion y la copia.
$work = Join-Path $Destination ('descarga-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work | Out-Null
try {
    $zip = Join-Path $work 'platform-tools.zip'
    try {
        [Net.ServicePointManager]::SecurityProtocol =
            [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
        (New-Object Net.WebClient).DownloadFile($Url, $zip)
    } catch {
        throw "No se pudo descargar adb. Revisa la conexion a Internet. $($_.Exception.Message)"
    }
    Expand-Archive -LiteralPath $zip -DestinationPath $work

    # Se comprueban los tres antes de copiar ninguno.
    $folder = Join-Path $work 'platform-tools'
    foreach ($name in $needed) {
        $path = Join-Path $folder $name
        if (-not (Test-Path -LiteralPath $path)) { throw "La descarga no contiene $name." }
        $signature = Get-AuthenticodeSignature -LiteralPath $path
        if ($signature.Status -ne 'Valid' -or
            $signature.SignerCertificate.Subject -notmatch '(^|, )O=Google LLC(,|$)') {
            throw "La firma de $name no es una firma valida de Google ($($signature.Status)): no se instala."
        }
    }
    foreach ($name in $needed) {
        Copy-Item -LiteralPath (Join-Path $folder $name) -Destination (Join-Path $Destination $name) -Force
    }
    $notice = Join-Path $folder 'NOTICE.txt'
    if (Test-Path -LiteralPath $notice) {
        Copy-Item -LiteralPath $notice -Destination (Join-Path $Destination 'NOTICE-platform-tools.txt') -Force
    }
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host 'adb descargado de Google y verificado.' -ForegroundColor Green
