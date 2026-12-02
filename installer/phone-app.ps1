# Instala la app en el celular conectado por USB sin quedarse esperando. Lo llama el
# instalador de EasyCam.
# Codigo de salida: 0 instalada, 2 sin celular autorizado, 3 fallo,
# 4 el celular no respondio a tiempo.
param(
    [Parameter(Mandatory)][string]$Adb,
    [Parameter(Mandatory)][string]$Apk,
    [int]$TimeoutSeconds = 120
)
$ErrorActionPreference = 'Stop'

# Devuelve el codigo de salida de adb, o nada si se agoto el tiempo. Su salida no se
# redirige: el servidor de adb se quedaria con ella abierta.
function Invoke-Adb([string[]]$Arguments) {
    $process = Start-Process -FilePath $Adb -ArgumentList $Arguments -WindowStyle Hidden -PassThru
    $null = $process.Handle  # sin esto PowerShell 5.1 pierde el codigo de salida
    if (-not $process.WaitForExit($TimeoutSeconds * 1000)) {
        $process.Kill()
        return $null
    }
    $process.ExitCode
}

$result = 3
try {
    if ((Invoke-Adb 'start-server') -eq 0) {
        if (@(& $Adb devices) -match "`tdevice$") {
            # El celular puede mostrar un aviso y esperar a que lo acepten.
            $code = Invoke-Adb '-d', 'install', '-r', "`"$Apk`""
            if ($null -eq $code) { $result = 4 }
            elseif ($code -eq 0) { $result = 0 }
        } else {
            $result = 2
        }
    }
} catch {
    $result = 3
} finally {
    # Se cierra el adb abierto como administrador; el programa abrira el suyo.
    try { $null = Invoke-Adb 'kill-server' } catch { }
}
exit $result
