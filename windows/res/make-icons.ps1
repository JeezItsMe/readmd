# Draws ReadMD's Windows icons from the shapes in branding/icon.svg and
# branding/icon-options/f-mono-md.svg (bolder, for 16-24 px), using only
# what ships with Windows (WPF). The .ico files are committed; run this again
# only when the artwork changes:
#
#   powershell -ExecutionPolicy Bypass -File windows\res\make-icons.ps1 [-Preview sheet.png]
#
#   readmd.ico  the app
#   mdfile.ico  Markdown files opened by ReadMD: a page with the ReadMD tile
#   setup.ico   the installer: a pixel-art computer with a CD
#   ..\msix\Assets\*.png   the Microsoft Store package icons
param([string]$Preview)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationCore, WindowsBase, System.Drawing

$Sizes = 16, 20, 24, 32, 40, 48, 64, 96, 128, 256
$Blue = '#3451d1'

function Brush($hex) { New-Object Windows.Media.SolidColorBrush ([Windows.Media.ColorConverter]::ConvertFromString($hex)) }
function Pen($hex, $width) {
    $p = New-Object Windows.Media.Pen (Brush $hex), $width
    $p.StartLineCap = 'Round'; $p.EndLineCap = 'Round'; $p.LineJoin = 'Round'
    $p
}
function Shape($dc, $path, $fill, $pen) { $dc.DrawGeometry($fill, $pen, [Windows.Media.Geometry]::Parse($path)) }
function Point($x, $y) { New-Object Windows.Point $x, $y }

# The ".md" lettering, in the 64x64 coordinates of the SVG files.
function Lettering($dc, $hex, $width, $dot) {
    $pen = Pen $hex $width
    $dc.DrawEllipse((Brush $hex), $pen, (Point 13.5 41.6), $dot, $dot)
    Shape $dc 'M22 44V31a3 3 0 0 1 6 0V44M28 31a3 3 0 0 1 6 0V44M22 31V28.5' $null $pen
    $dc.DrawEllipse($null, $pen, (Point 44.5 37.5), 4.8, 6.5)
    Shape $dc 'M49.3 21.5V44h2.2M46.8 21.5h2.5' $null $pen
}

# branding/icon.svg: blue tile, white page with a folded corner, ".md".
function AppArt($dc, $size) {
    $dc.DrawRoundedRectangle((Brush $Blue), $null, (New-Object Windows.Rect 0, 0, 64, 64), 14, 14)
    if ($size -le 24) {  # f-mono-md.svg: a big white ".md" straight on the tile
        $dc.PushTransform((New-Object Windows.Media.ScaleTransform 1.3, 1.3, 32, 33))
        Lettering $dc '#ffffff' 4.2 1.3
        $dc.Pop()
        return
    }
    Shape $dc 'M18 12h20l10 10v30a2 2 0 0 1-2 2H18a2 2 0 0 1-2-2V14a2 2 0 0 1 2-2z' (Brush '#ffffff') $null
    Shape $dc 'M38 12v8a2 2 0 0 0 2 2h8z' (Brush '#c7d0f7') $null
    $dc.PushTransform((New-Object Windows.Media.TranslateTransform 32, 39))
    $dc.PushTransform((New-Object Windows.Media.ScaleTransform 0.6, 0.6))
    $dc.PushTransform((New-Object Windows.Media.TranslateTransform -32.5, -33))
    Lettering $dc $Blue 5 1.4
    $dc.Pop(); $dc.Pop(); $dc.Pop()
}

# A document page with the ReadMD tile on it, like Office document icons. It
# stays a page at every size, so a .md file never looks like the app itself.
function FileArt($dc, $size) {
    $small = $size -le 24
    $edge = [Math]::Max(1.5, 64.0 / $size)  # at least one pixel
    Shape $dc 'M13 2H40L55 17V59a3 3 0 0 1-3 3H13a3 3 0 0 1-3-3V5a3 3 0 0 1 3-3z' (Brush '#ffffff') (Pen '#8c93a8' $edge)
    Shape $dc 'M40 2V14a3 3 0 0 0 3 3H55z' (Brush '#dfe4f7') (Pen '#8c93a8' $edge)
    if ($small) {  # no text lines, and a larger tile so it still reads
        $x = 4; $y = 22; $scale = 0.62; $stroke = 4.6
    } else {
        foreach ($line in 13, 20) { Shape $dc "M18 ${line}H33" $null (Pen '#c3c8d8' 2.6) }
        $x = 3; $y = 24; $scale = 0.58; $stroke = 4.0
    }
    $dc.PushTransform((New-Object Windows.Media.TranslateTransform $x, $y))
    $dc.PushTransform((New-Object Windows.Media.ScaleTransform $scale, $scale))
    $dc.DrawRoundedRectangle((Brush $Blue), $null, (New-Object Windows.Rect 0, 0, 64, 64), 14, 14)
    $dc.PushTransform((New-Object Windows.Media.ScaleTransform 1.3, 1.3, 32, 33))
    Lettering $dc '#ffffff' $stroke 1.2
    $dc.Pop(); $dc.Pop(); $dc.Pop()
}

# The installer: our own Windows 95 style pixel art, a computer with a CD.
# Drawn pixel by pixel on 32x32 and 16x16 grids and scaled without smoothing.
$pal = @{ k = '#000000'; g = '#c0c0c0'; d = '#808080'; w = '#ffffff'; b = '#3451d1'; n = '#101c6e'; l = '#8fa0ee'
          c = '#00d8e8'; y = '#f4e04d'; s = '#d8d8e0'; e = '#20c040' }

function New-Art($n) { $script:art = New-Object Drawing.Bitmap $n, $n }
function Dot($x, $y, $c) { if ($x -ge 0 -and $y -ge 0 -and $x -lt $art.Width -and $y -lt $art.Height) { $art.SetPixel($x, $y, [Drawing.ColorTranslator]::FromHtml($pal[$c])) } }
function Fill($x, $y, $w, $h, $c) { for ($j = 0; $j -lt $h; $j++) { for ($i = 0; $i -lt $w; $i++) { Dot ($x + $i) ($y + $j) $c } } }
# A raised grey panel with a black outline, the Windows 95 look.
function Panel($x, $y, $w, $h) {
    Fill $x $y $w $h 'k'
    Fill ($x + 1) ($y + 1) ($w - 2) ($h - 2) 'g'
    Fill ($x + 1) ($y + 1) ($w - 3) 1 'w'; Fill ($x + 1) ($y + 1) 1 ($h - 3) 'w'
    Fill ($x + 1) ($y + $h - 2) ($w - 2) 1 'd'; Fill ($x + $w - 2) ($y + 1) 1 ($h - 2) 'd'
}
function Glyph($x, $y, [string[]]$rows, $c) {
    for ($j = 0; $j -lt $rows.Count; $j++) { for ($i = 0; $i -lt $rows[$j].Length; $i++) { if ($rows[$j][$i] -eq '#') { Dot ($x + $i) ($y + $j) $c } } }
}
function Disc($cx, $cy, $r) {
    for ($y = 0; $y -lt $art.Height; $y++) {
        for ($x = 0; $x -lt $art.Width; $x++) {
            $dx = $x + 0.5 - $cx; $dy = $y + 0.5 - $cy; $dist = [Math]::Sqrt($dx * $dx + $dy * $dy)
            if ($dist -gt $r) { continue }
            $a = [Math]::Atan2($dy, $dx) * 180 / [Math]::PI
            $c = 's'
            if ($a -gt -150 -and $a -lt -110) { $c = 'c' } elseif ($a -ge -110 -and $a -lt -80) { $c = 'y' }
            elseif ($a -gt 30 -and $a -lt 70) { $c = 'c' } elseif ($a -ge 70 -and $a -lt 100) { $c = 'y' }
            if ($dist -gt $r - 1) { $c = 'k' }
            elseif ($dist -lt $r * 0.13) { $c = 'w' }
            elseif ($dist -lt $r * 0.3) { $c = 'k' }
            Dot $x $y $c
        }
    }
}

New-Art 32
Panel 5 0 24 21                       # monitor
Fill 8 3 18 14 'n'; Fill 9 4 16 12 'b'
Fill 10 5 3 1 'l'; Fill 10 6 1 2 'l'   # glint
Glyph 10 12 @('##', '##') 'w'
Glyph 13 9 @('##.#.', '#.#.#', '#.#.#', '#.#.#', '#.#.#') 'w'
Glyph 19 7 @('...#', '...#', '.###', '#..#', '#..#', '#..#', '.###') 'w'
Fill 25 18 2 1 'e'
Panel 13 20 8 4                       # neck
Panel 8 23 24 8                       # computer
Fill 20 26 9 2 'k'; Fill 21 27 7 1 'd'
Disc 9 23 9
$big = $art

New-Art 16
Panel 3 0 13 11
Fill 4 1 11 9 'n'; Fill 5 2 9 7 'b'
Glyph 5 4 @('##.#.', '#.#.#', '#.#.#', '#.#.#') 'w'
Glyph 11 3 @('..#', '..#', '###', '#.#', '###') 'w'
Panel 4 11 12 5
Fill 10 13 4 1 'k'
Disc 4.5 11.5 4.5
$small = $art

function SetupBitmap([int]$size) {
    $src = if ($size -ge 32) { $big } else { $small }
    $n = [int][Math]::Floor($size / $src.Width) * $src.Width  # whole multiples only
    $o = [int]($size - $n) / 2
    $b = New-Object Drawing.Bitmap $size, $size
    $g = [Drawing.Graphics]::FromImage($b)
    $g.InterpolationMode = 'NearestNeighbor'; $g.PixelOffsetMode = 'Half'
    $g.DrawImage($src, (New-Object Drawing.Rectangle $o, $o, $n, $n))
    $g.Dispose()
    $png = New-Object IO.MemoryStream
    $b.Save($png, [Drawing.Imaging.ImageFormat]::Png)
    $png.Position = 0
    [Windows.Media.Imaging.BitmapFrame]::Create($png, 'None', 'OnLoad')
}

function Render([string]$kind, [int]$size) {
    if ($kind -eq 'SetupArt') { return SetupBitmap $size }
    $visual = New-Object Windows.Media.DrawingVisual
    $dc = $visual.RenderOpen()
    $dc.PushTransform((New-Object Windows.Media.ScaleTransform ($size / 64.0), ($size / 64.0)))
    & $kind $dc $size
    $dc.Pop(); $dc.Close()
    $bmp = New-Object Windows.Media.Imaging.RenderTargetBitmap $size, $size, 96, 96, ([Windows.Media.PixelFormats]::Pbgra32)
    $bmp.Render($visual)
    $bmp
}

# One .ico image: a PNG at 256 px, a 32-bit bitmap below (needed for Windows 7).
function IconImage($bmp, [int]$size) {
    $out = New-Object IO.MemoryStream
    if ($size -ge 256) {
        $png = New-Object Windows.Media.Imaging.PngBitmapEncoder
        $png.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($bmp))
        $png.Save($out)
        return , $out.ToArray()
    }
    $straight = New-Object Windows.Media.Imaging.FormatConvertedBitmap $bmp, ([Windows.Media.PixelFormats]::Bgra32), $null, 0
    $stride = $size * 4
    $pixels = New-Object byte[] ($stride * $size)
    $straight.CopyPixels($pixels, $stride, 0)
    $maskStride = [int][Math]::Floor(($size + 31) / 32) * 4
    $w = New-Object IO.BinaryWriter $out
    $w.Write([int]40); $w.Write([int]$size); $w.Write([int]($size * 2))
    $w.Write([int16]1); $w.Write([int16]32); $w.Write([int]0)
    $w.Write([int]($stride * $size + $maskStride * $size))
    $w.Write([int]0); $w.Write([int]0); $w.Write([int]0); $w.Write([int]0)
    for ($y = $size - 1; $y -ge 0; $y--) { $w.Write($pixels, $y * $stride, $stride) }
    for ($y = $size - 1; $y -ge 0; $y--) {
        $row = New-Object byte[] $maskStride
        for ($x = 0; $x -lt $size; $x++) {
            if ($pixels[$y * $stride + $x * 4 + 3] -eq 0) {
                $i = $x -shr 3
                $row[$i] = $row[$i] -bor (0x80 -shr ($x -band 7))
            }
        }
        $w.Write($row)
    }
    $w.Flush()
    , $out.ToArray()
}

function WriteIco([string]$kind, [string]$path) {
    $images = @(foreach ($s in $Sizes) { , (IconImage (Render $kind $s) $s) })
    $file = [IO.File]::Create($path)
    $w = New-Object IO.BinaryWriter $file
    $w.Write([int16]0); $w.Write([int16]1); $w.Write([int16]$Sizes.Count)
    $offset = 6 + 16 * $Sizes.Count
    for ($i = 0; $i -lt $Sizes.Count; $i++) {
        $s = $Sizes[$i] % 256  # 0 means 256
        $w.Write([byte]$s); $w.Write([byte]$s); $w.Write([byte]0); $w.Write([byte]0)
        $w.Write([int16]1); $w.Write([int16]32)
        $w.Write([int]$images[$i].Length); $w.Write([int]$offset)
        $offset += $images[$i].Length
    }
    foreach ($img in $images) { $w.Write([byte[]]$img) }
    $w.Close()
    "wrote $path ($([Math]::Round((Get-Item $path).Length / 1KB)) KB)"
}

WriteIco 'AppArt' (Join-Path $PSScriptRoot 'readmd.ico')
WriteIco 'FileArt' (Join-Path $PSScriptRoot 'mdfile.ico')
WriteIco 'SetupArt' (Join-Path $PSScriptRoot 'setup.ico')

# The Microsoft Store package icons (windows/msix/Assets), from the same art.
function WritePng([string]$kind, [int]$canvas, [int]$art, [string]$name) {
    $visual = New-Object Windows.Media.DrawingVisual
    $dc = $visual.RenderOpen()
    $o = ($canvas - $art) / 2.0
    $dc.DrawImage((Render $kind $art), (New-Object Windows.Rect $o, $o, $art, $art))
    $dc.Close()
    $bmp = New-Object Windows.Media.Imaging.RenderTargetBitmap $canvas, $canvas, 96, 96, ([Windows.Media.PixelFormats]::Pbgra32)
    $bmp.Render($visual)
    $png = New-Object Windows.Media.Imaging.PngBitmapEncoder
    $png.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($bmp))
    $stream = [IO.File]::Create((Join-Path $assets $name))
    $png.Save($stream)
    $stream.Close()
}

$assets = Join-Path $PSScriptRoot '..\msix\Assets'
New-Item -ItemType Directory -Force $assets | Out-Null
foreach ($scale in 100, 200) {
    $k = $scale / 100
    WritePng 'AppArt' (50 * $k) (50 * $k) "StoreLogo.scale-$scale.png"
    WritePng 'AppArt' (44 * $k) (44 * $k) "Square44x44Logo.scale-$scale.png"
    WritePng 'AppArt' (150 * $k) (96 * $k) "Square150x150Logo.scale-$scale.png"  # a tile needs a margin
}
foreach ($s in 16, 24, 32, 48, 256) {
    WritePng 'AppArt' $s $s "Square44x44Logo.targetsize-$s.png"
    WritePng 'AppArt' $s $s "Square44x44Logo.targetsize-${s}_altform-unplated.png"
    WritePng 'FileArt' $s $s "MarkdownFile.targetsize-$s.png"
}
"wrote $((Get-ChildItem $assets -Filter *.png).Count) package icons to $assets"

if ($Preview) {
    $shown = 256, 96, 48, 32, 24, 16
    $rows = @(@('AppArt', 'App'), @('FileArt', '.md file'), @('SetupArt', 'Installer'))
    $visual = New-Object Windows.Media.DrawingVisual
    $dc = $visual.RenderOpen()
    $width = 760; $rowH = 280
    $dc.DrawRectangle((Brush '#f7f6f2'), $null, (New-Object Windows.Rect 0, 0, $width, ($rowH * 3)))
    $dc.DrawRectangle((Brush '#1f1f1f'), $null, (New-Object Windows.Rect 620, 0, 140, ($rowH * 3)))
    $face = New-Object Windows.Media.Typeface 'Segoe UI'
    $r = 0
    foreach ($row in $rows) {
        $text = New-Object Windows.Media.FormattedText $row[1], ([Globalization.CultureInfo]::InvariantCulture), 'LeftToRight', $face, 16, (Brush '#222222'), 1.0
        $dc.DrawText($text, (Point 10 ($r * $rowH + 4)))
        $x = 10
        foreach ($s in $shown) {
            $dc.DrawImage((Render $row[0] $s), (New-Object Windows.Rect $x, ($r * $rowH + 270 - $s), $s, $s))
            $x += $s + 24
        }
        $dy = 20
        foreach ($s in 48, 32, 24, 16) {  # the same on a dark background
            $dc.DrawImage((Render $row[0] $s), (New-Object Windows.Rect 666, ($r * $rowH + $dy), $s, $s))
            $dy += $s + 24
        }
        $r++
    }
    $dc.Close()
    $bmp = New-Object Windows.Media.Imaging.RenderTargetBitmap $width, ($rowH * 3), 96, 96, ([Windows.Media.PixelFormats]::Pbgra32)
    $bmp.Render($visual)
    $png = New-Object Windows.Media.Imaging.PngBitmapEncoder
    $png.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($bmp))
    $stream = [IO.File]::Create($Preview)
    $png.Save($stream)
    $stream.Close()
    "preview: $Preview"
}
