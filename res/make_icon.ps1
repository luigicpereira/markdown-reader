# Generates res\app.ico (the Markdown mark, white on a blue background) in several sizes.
# Only needs to be run again if you want to change the icon.
Add-Type -AssemblyName System.Drawing
$out = Join-Path $PSScriptRoot 'app.ico'
$sizes = 16, 20, 24, 32, 40, 48, 64, 256
$images = @()
foreach ($s in $sizes) {
    $bmp = New-Object System.Drawing.Bitmap $s, $s, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.Clear([System.Drawing.Color]::Transparent)
    $r = [single]([Math]::Max(2, $s * 0.2))
    $w = [single]($s - 1)
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $p.AddArc(0, 0, 2 * $r, 2 * $r, 180, 90)
    $p.AddArc($w - 2 * $r, 0, 2 * $r, 2 * $r, 270, 90)
    $p.AddArc($w - 2 * $r, $w - 2 * $r, 2 * $r, 2 * $r, 0, 90)
    $p.AddArc(0, $w - 2 * $r, 2 * $r, 2 * $r, 90, 90)
    $p.CloseFigure()
    $g.FillPath((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 9, 105, 218))), $p)
    # "M" mark + down arrow (Markdown Mark geometry, public domain)
    $k = 0.80 * $s / 155.0
    $ox = ($s - 155 * $k) / 2 - 30 * $k
    $oy = ($s - 68 * $k) / 2 - 30 * $k
    $pt = { param($x, $y) New-Object System.Drawing.PointF ([single]($ox + $x * $k)), ([single]($oy + $y * $k)) }
    $m = @((& $pt 30 98), (& $pt 30 30), (& $pt 50 30), (& $pt 70 55), (& $pt 90 30), (& $pt 110 30),
           (& $pt 110 98), (& $pt 90 98), (& $pt 90 59), (& $pt 70 84), (& $pt 50 59), (& $pt 50 98))
    $a = @((& $pt 155 98), (& $pt 125 65), (& $pt 145 65), (& $pt 145 30), (& $pt 165 30), (& $pt 165 65), (& $pt 185 65))
    $white = [System.Drawing.Brushes]::White
    $g.FillPolygon($white, [System.Drawing.PointF[]]$m)
    $g.FillPolygon($white, [System.Drawing.PointF[]]$a)
    $g.Dispose()
    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    $images += , @($s, $ms.ToArray())
}
$fs = [System.IO.File]::Create($out)
$bw = New-Object System.IO.BinaryWriter $fs
$bw.Write([uint16]0); $bw.Write([uint16]1); $bw.Write([uint16]$images.Count)
$offset = 6 + 16 * $images.Count
foreach ($im in $images) {
    $s = $im[0]; $data = $im[1]
    $bw.Write([byte]($s % 256)); $bw.Write([byte]($s % 256))
    $bw.Write([byte]0); $bw.Write([byte]0)
    $bw.Write([uint16]1); $bw.Write([uint16]32)
    $bw.Write([uint32]$data.Length); $bw.Write([uint32]$offset)
    $offset += $data.Length
}
foreach ($im in $images) { $bw.Write([byte[]]$im[1]) }
$bw.Close()
Write-Host "Icon generated: $out"
