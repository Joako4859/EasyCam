# Dibuja el logo (lente con base) y genera pc\app\app.ico con entradas PNG.
# Uso (desde la raiz):  .\tools\make-icon.ps1 [-Preview ruta.png]
param([string]$Preview)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

function New-Logo([int]$Size) {
    $bitmap = New-Object System.Drawing.Bitmap $Size, $Size, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bitmap)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.Clear([System.Drawing.Color]::Transparent)
    $g.ScaleTransform($Size / 64.0, $Size / 64.0)   # la geometria esta en un lienzo de 64

    # Cuadrado redondeado violeta, radio 15.
    $box = New-Object System.Drawing.Drawing2D.GraphicsPath
    $box.AddArc(0, 0, 30, 30, 180, 90)
    $box.AddArc(34, 0, 30, 30, 270, 90)
    $box.AddArc(34, 34, 30, 30, 0, 90)
    $box.AddArc(0, 34, 30, 30, 90, 90)
    $box.CloseFigure()
    $violet = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 0x6F, 0x4E, 0xF2))
    $g.FillPath($violet, $box)

    $pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::White), 5
    $pen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
    $pen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
    $g.DrawEllipse($pen, 17, 12, 30, 30)                          # aro: centro (32,27), radio 15
    $g.FillEllipse([System.Drawing.Brushes]::White, 27, 22, 10, 10)  # punto: radio 5
    $g.DrawLine($pen, 32, 42, 32, 52)
    $g.DrawLine($pen, 22, 53, 42, 53)
    $g.Dispose()
    $bitmap
}

$sizes = 16, 24, 32, 48, 64, 128, 256
$images = foreach ($size in $sizes) {
    $logo = New-Logo $size
    $stream = New-Object System.IO.MemoryStream
    $logo.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
    if ($Preview -and $size -eq 256) { $logo.Save($Preview, [System.Drawing.Imaging.ImageFormat]::Png) }
    $logo.Dispose()
    , $stream.ToArray()
}

$path = Join-Path (Split-Path $PSScriptRoot -Parent) 'pc\app\app.ico'
$writer = New-Object System.IO.BinaryWriter ([System.IO.File]::Create($path))
$writer.Write([uint16]0); $writer.Write([uint16]1); $writer.Write([uint16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $side = [byte]($sizes[$i] % 256)   # 256 se escribe como 0
    $writer.Write($side); $writer.Write($side); $writer.Write([byte]0); $writer.Write([byte]0)
    $writer.Write([uint16]1); $writer.Write([uint16]32)
    $writer.Write([uint32]$images[$i].Length); $writer.Write([uint32]$offset)
    $offset += $images[$i].Length
}
foreach ($image in $images) { $writer.Write([byte[]]$image) }
$writer.Close()
Write-Host "Icono escrito: $path"
