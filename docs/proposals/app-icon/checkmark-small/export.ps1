param([Parameter(Mandatory = $true)][string]$Source)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$destination = $PSScriptRoot
$master = [System.Drawing.Image]::FromFile($Source)
$sizes = @(16, 24, 32, 48, 64, 128, 256)
try {
    foreach ($size in $sizes) {
        $bitmap = New-Object System.Drawing.Bitmap($size, $size)
        $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
        $graphics.CompositingMode = [System.Drawing.Drawing2D.CompositingMode]::SourceCopy
        $graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $graphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
        $graphics.DrawImage($master, 0, 0, $size, $size)
        $bitmap.Save((Join-Path $destination "simpleorder-$size.png"), [System.Drawing.Imaging.ImageFormat]::Png)
        $graphics.Dispose()
        $bitmap.Dispose()
    }
} finally { $master.Dispose() }

# PNG entries preserve the alpha channel in the multi-resolution Windows icon.
$entries = @($sizes | ForEach-Object { ,([System.IO.File]::ReadAllBytes((Join-Path $destination "simpleorder-$_.png"))) })
$stream = [System.IO.File]::Create((Join-Path $destination 'simpleorder.ico'))
$writer = New-Object System.IO.BinaryWriter($stream)
try {
    $writer.Write([uint16]0); $writer.Write([uint16]1); $writer.Write([uint16]$sizes.Count)
    $offset = 6 + 16 * $sizes.Count
    for ($i = 0; $i -lt $sizes.Count; $i++) {
        $dimension = [byte]($sizes[$i] % 256)
        $writer.Write($dimension); $writer.Write($dimension)
        $writer.Write([byte]0); $writer.Write([byte]0)
        $writer.Write([uint16]1); $writer.Write([uint16]32)
        $writer.Write([uint32]$entries[$i].Length); $writer.Write([uint32]$offset)
        $offset += $entries[$i].Length
    }
    foreach ($entry in $entries) { $writer.Write([byte[]]$entry) }
} finally { $writer.Dispose() }

$sheet = New-Object System.Drawing.Bitmap(1000, 560)
$graphics = [System.Drawing.Graphics]::FromImage($sheet)
$graphics.Clear([System.Drawing.Color]::FromArgb(245, 246, 248))
$font = New-Object System.Drawing.Font('Segoe UI', 13)
$heading = New-Object System.Drawing.Font('Segoe UI', 20)
$graphics.DrawString('SimpleOrder / small-size icon preview', $heading, [System.Drawing.Brushes]::Black, 28, 20)
$previewSizes = @(16, 24, 32, 48)
for ($i = 0; $i -lt $previewSizes.Count; $i++) {
    $size = $previewSizes[$i]
    $x = 30 + $i * 245
    $graphics.DrawString("$size px", $font, [System.Drawing.Brushes]::Black, $x, 80)
    $icon = [System.Drawing.Image]::FromFile((Join-Path $destination "simpleorder-$size.png"))
    $graphics.FillRectangle([System.Drawing.Brushes]::White, $x, 117, 210, 80)
    $graphics.DrawImageUnscaled($icon, $x + 20, 117 + [int]((80 - $size) / 2))
    $dark = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(32, 33, 38))
    $graphics.FillRectangle($dark, $x, 207, 210, 80)
    $graphics.DrawImageUnscaled($icon, $x + 20, 207 + [int]((80 - $size) / 2))
    $graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
    $graphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
    $graphics.DrawImage($icon, $x, 330, 192, 192)
    $icon.Dispose(); $dark.Dispose()
}
$graphics.DrawString('Actual size above / enlarged pixels below', $font, [System.Drawing.Brushes]::DimGray, 30, 297)
$sheet.Save((Join-Path $destination 'preview.png'), [System.Drawing.Imaging.ImageFormat]::Png)
$graphics.Dispose(); $sheet.Dispose(); $font.Dispose(); $heading.Dispose()
Write-Output "Exported PNG, ICO and preview to $destination"
