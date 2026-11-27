# Comprueba la conexion con el celular: la app debe estar transmitiendo ("Iniciar").
# Uso:  .\scripts\probe-link.ps1 [-Facing 0] [-Width 1920] [-Height 1080] [-Seconds 5]
param([int]$Facing = 0, [int]$Width = 1920, [int]$Height = 1080, [int]$Fps = 30,
      [int]$Bitrate = 16000000, [int]$Seconds = 5)
$ErrorActionPreference = 'Stop'

$adb = 'E:\dev-tools\android-sdk\platform-tools\adb.exe'
& $adb -d forward tcp:27183 localabstract:webcamusb | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'adb forward fallo.' }

$client = New-Object System.Net.Sockets.TcpClient
$client.Connect('127.0.0.1', 27183)
$client.ReceiveTimeout = 4000
$stream = $client.GetStream()

function Send-Message([byte]$Type, [byte[]]$Payload) {
    $header = [BitConverter]::GetBytes([uint32]$Payload.Length) + [byte[]]@($Type)
    $bytes = [byte[]]($header + $Payload)
    $stream.Write($bytes, 0, $bytes.Length)
}

function Read-Exactly([int]$Count) {
    $buffer = New-Object byte[] $Count
    $done = 0
    while ($done -lt $Count) {
        $read = $stream.Read($buffer, $done, $Count - $done)
        if ($read -le 0) { throw 'El celular cerro la conexion (esta la app iniciada?).' }
        $done += $read
    }
    , $buffer
}

function Read-Message {
    $header = Read-Exactly 5
    $length = [BitConverter]::ToUInt32($header, 0)
    if ($length -gt 8388608) { throw "Longitud imposible: $length" }
    [pscustomobject]@{ Type = $header[4]; Payload = (Read-Exactly $length) }
}

try {
    Send-Message 1 ([byte[]]@(1, 0, 2))                      # HELLO, rol PC
    $hello = Read-Message
    "HELLO: tipo $($hello.Type), version $($hello.Payload[0]), rol $($hello.Payload[2])"
    $caps = Read-Message
    if ($caps.Type -ne 2) { throw "Se esperaba CAPS y llego el tipo $($caps.Type)." }

    # Recorre CAPS para encontrar la camara del lado pedido.
    $p = $caps.Payload; $i = 1; $cameraId = $null
    for ($c = 0; $c -lt $p[0]; $c++) {
        $n = $p[$i]; $id = [Text.Encoding]::UTF8.GetString($p, $i + 1, $n); $i += 1 + $n
        $side = $p[$i]; $i += 22
        $modes = [BitConverter]::ToUInt16($p, $i); $i += 2 + 5 * $modes
        "CAPS: camara $id, lado $side, $modes modos"
        if ($side -eq $Facing -and $null -eq $cameraId) { $cameraId = $id }
    }
    if ($null -eq $cameraId) { throw "No hay camara del lado $Facing." }

    $idBytes = [Text.Encoding]::UTF8.GetBytes($cameraId)
    $start = [byte[]](@([byte]$idBytes.Length) + $idBytes + [BitConverter]::GetBytes([uint16]$Width) +
        [BitConverter]::GetBytes([uint16]$Height) + @([byte]$Fps) + [BitConverter]::GetBytes([uint32]$Bitrate))
    Send-Message 3 $start

    $frames = 0; $keys = 0; $bytes = 0; $config = $false; $clock = $null
    while ($null -eq $clock -or $clock.Elapsed.TotalSeconds -lt $Seconds) {
        $m = Read-Message
        switch ($m.Type) {
            7 { $config = $true
                "CONFIG: $([BitConverter]::ToUInt16($m.Payload, 0))x$([BitConverter]::ToUInt16($m.Payload, 2)) a $($m.Payload[4]) fps, $($m.Payload.Length - 5) bytes SPS/PPS" }
            8 { if ($null -eq $clock) {
                    $clock = [Diagnostics.Stopwatch]::StartNew()
                    # Tipos NAL al principio del primer fotograma (7 = SPS, 8 = PPS, 5 = clave).
                    $d = $m.Payload; $types = @()
                    for ($k = 9; $k -lt [Math]::Min($d.Length - 4, 200); $k++) {
                        if ($d[$k] -eq 0 -and $d[$k+1] -eq 0 -and $d[$k+2] -eq 1) { $types += ($d[$k+3] -band 31) }
                    }
                    "Primer fotograma, NAL: $($types -join ', ')"
                }
                $frames++; $bytes += $m.Payload.Length; if ($m.Payload[8] -band 1) { $keys++ } }
            9 { throw "STATUS $($m.Payload[0]): $([Text.Encoding]::UTF8.GetString($m.Payload, 2, $m.Payload[1]))" }
        }
    }
    Send-Message 4 ([byte[]]@())                             # STOP
    "FRAME: $frames en $Seconds s ($keys clave), {0:N1} Mbps" -f ($bytes * 8 / $Seconds / 1e6)
    if ($config -and $frames -ge 20 * $Seconds) { 'RESULTADO: CORRECTO' } else { 'RESULTADO: FALLO'; exit 1 }
} finally {
    $client.Close()
    & $adb -d forward --remove tcp:27183 | Out-Null
}
