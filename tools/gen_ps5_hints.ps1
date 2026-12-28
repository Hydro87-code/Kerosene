# The PS5 build's button hints: data\ps5\hint_*.png (0.15.0-ps5-beta.2). VIModLoader shows at most 360 shapes a frame and each
# letter is one; the hints at the bottom of the menu are the same on every page, so each is one picture there instead of a
# dozen letters. White letters on nothing would take the menu's colour, but the overlay can't tint a picture: they're in the
# menu's own dim text colour, and a theme with another one gets the letters (ui.cpp, footerCell).
#
# usage: powershell -ExecutionPolicy Bypass -File tools\gen_ps5_hints.ps1
Add-Type -AssemblyName System.Drawing
$out = Join-Path $PSScriptRoot '..\data\ps5'
New-Item -ItemType Directory -Force $out | Out-Null
$hints = [ordered]@{ search = 'Square: Search'; favorite = 'Triangle: Favorite'; page = 'D-Pad L/R: Page'; adjust = 'D-Pad L/R: Adjust'
                     select = 'Cross: Select'; back = 'Circle: Back'; close = 'R1+Left: Close' }
$w = 256; $h = 40; $em = 26.0   # ui.cpp has the same three numbers
$family = New-Object System.Drawing.FontFamily 'Segoe UI Semibold'
$style = [System.Drawing.FontStyle]::Regular
$cap = 0.70 * $em; $ascent = $em * $family.GetCellAscent($style) / $family.GetEmHeight($style)
foreach ($name in $hints.Keys) {
    $bmp = New-Object System.Drawing.Bitmap $w, $h, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'; $g.PixelOffsetMode = 'HighQuality'
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    # the capitals centred on the picture's middle, as the menu's text is on its line
    $path.AddString($hints[$name], $family, [int]$style, $em, (New-Object System.Drawing.PointF 0, ($h / 2 + $cap / 2 - $ascent)), [System.Drawing.StringFormat]::GenericTypographic)
    $b = $path.GetBounds()
    if ($b.Width -gt $w - 4) { throw "$name is $($b.Width) wide" }
    $m = New-Object System.Drawing.Drawing2D.Matrix; $m.Translate(($w - $b.Width) / 2 - $b.X, 0); $path.Transform($m)
    $g.FillPath((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 0xA5, 0x9C, 0xBD))), $path)
    $g.Dispose(); $bmp.Save((Join-Path $out "hint_$name.png"), [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
}
