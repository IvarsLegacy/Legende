# Nexus title image and banner, same style as TradeCrafter (no generated images: plain text + real screenshots)
param([string]$Dir, [string]$LeftShot = '04_applause', [string]$RightShot = '07_rotten_vegetables', [int]$LX = 1000, [int]$LY = 300, [int]$RX = 1000, [int]$RY = 300)
Add-Type -AssemblyName System.Drawing
function Draw-Spaced($g, [string]$t, $font, $brush, [float]$cx, [float]$y, [float]$sp) {
  $fmt = [System.Drawing.StringFormat]::GenericTypographic
  $w = 0; foreach ($c in $t.ToCharArray()) { $w += $g.MeasureString([string]$c, $font, 1000, $fmt).Width + $sp }; $w -= $sp
  $x = $cx - $w / 2
  foreach ($c in $t.ToCharArray()) { $g.DrawString([string]$c, $font, $brush, $x, $y, $fmt); $x += $g.MeasureString([string]$c, $font, 1000, $fmt).Width + $sp }
}
function Save-Jpg($bmp, $path) {
  $enc = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq 'image/jpeg' }
  $ep = New-Object System.Drawing.Imaging.EncoderParameters 1
  $ep.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter([System.Drawing.Imaging.Encoder]::Quality, [long]95)
  $bmp.Save($path, $enc, $ep)
}
$white = [System.Drawing.Brushes]::White
$gold = [System.Drawing.Color]::FromArgb(255, 196, 150, 70)
# main image 1920x1080: black, white title
$m = New-Object System.Drawing.Bitmap 1920, 1080
$g = [System.Drawing.Graphics]::FromImage($m); $g.SmoothingMode = 'AntiAlias'; $g.TextRenderingHint = 'AntiAliasGridFit'; $g.Clear([System.Drawing.Color]::Black)
$f1 = New-Object System.Drawing.Font 'Georgia', 118, ([System.Drawing.FontStyle]::Regular), ([System.Drawing.GraphicsUnit]::Pixel)
$f0 = New-Object System.Drawing.Font 'Georgia', 52, ([System.Drawing.FontStyle]::Regular), ([System.Drawing.GraphicsUnit]::Pixel)
$f2 = New-Object System.Drawing.Font 'Georgia', 42, ([System.Drawing.FontStyle]::Regular), ([System.Drawing.GraphicsUnit]::Pixel)
Draw-Spaced $g 'LEGENDE' $f1 $white 960 370 34
$pen = New-Object System.Drawing.Pen $gold, 3
$g.DrawLine($pen, 610, 560, 1310, 560)
Draw-Spaced $g 'REPUTATION  -  MORALITY  -  RENOWN' $f2 $white 960 600 10
Save-Jpg $m "$Dir/Legende_Hauptbild_1920x1080.jpg"
# banner 1920x480: workshop left and right, title in the middle
$left = [System.Drawing.Bitmap]::FromFile("$Dir/../Screenshots/$LeftShot.jpg")
$right = [System.Drawing.Bitmap]::FromFile("$Dir/../Screenshots/$RightShot.jpg")
$b = New-Object System.Drawing.Bitmap 1920, 480
$g = [System.Drawing.Graphics]::FromImage($b); $g.SmoothingMode = 'AntiAlias'; $g.TextRenderingHint = 'AntiAliasGridFit'; $g.InterpolationMode = 'HighQualityBicubic'; $g.Clear([System.Drawing.Color]::Black)
$g.DrawImage($left, (New-Object System.Drawing.Rectangle 0, 0, 720, 480), (New-Object System.Drawing.Rectangle $LX, $LY, 1440, 960), 'Pixel')
$g.DrawImage($right, (New-Object System.Drawing.Rectangle 1200, 0, 720, 480), (New-Object System.Drawing.Rectangle $RX, $RY, 1440, 960), 'Pixel')
$fadeL = New-Object System.Drawing.Drawing2D.LinearGradientBrush((New-Object System.Drawing.Point 380, 0), (New-Object System.Drawing.Point 721, 0), [System.Drawing.Color]::FromArgb(0, 0, 0, 0), [System.Drawing.Color]::FromArgb(255, 0, 0, 0))
$g.FillRectangle($fadeL, 380, 0, 341, 480)
$fadeR = New-Object System.Drawing.Drawing2D.LinearGradientBrush((New-Object System.Drawing.Point 1199, 0), (New-Object System.Drawing.Point 1540, 0), [System.Drawing.Color]::FromArgb(255, 0, 0, 0), [System.Drawing.Color]::FromArgb(0, 0, 0, 0))
$g.FillRectangle($fadeR, 1199, 0, 341, 480)
$f3 = New-Object System.Drawing.Font 'Georgia', 34, ([System.Drawing.FontStyle]::Regular), ([System.Drawing.GraphicsUnit]::Pixel)
$f4 = New-Object System.Drawing.Font 'Georgia', 84, ([System.Drawing.FontStyle]::Regular), ([System.Drawing.GraphicsUnit]::Pixel)
$f5 = New-Object System.Drawing.Font 'Georgia', 28, ([System.Drawing.FontStyle]::Regular), ([System.Drawing.GraphicsUnit]::Pixel)
Draw-Spaced $g 'LEGENDE' $f4 $white 960 150 22
$g.DrawLine($pen, 700, 280, 1220, 280)
Draw-Spaced $g 'REPUTATION  -  MORALITY  -  RENOWN' $f5 $white 960 312 6
Save-Jpg $b "$Dir/Legende_Banner_1920x480.jpg"
$left.Dispose(); $right.Dispose()
