# Draws the Mac icons from the shapes in branding/icon.svg, the same artwork as
# windows/res/make-icons.ps1. The PNGs are committed; macos/build.sh turns them
# into .icns files. Run again only when the artwork changes:
#
#   powershell -ExecutionPolicy Bypass -File macos\res\make-icons.ps1
#
#   ReadMD.iconset        the app: the blue tile on the Mac icon grid
#   MarkdownFile.iconset  .md files opened by ReadMD: a page with the tile
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationCore, WindowsBase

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

# Draws on a 1024 canvas scaled to each size and writes one PNG.
function Save($path, $size, $art) {
    $visual = New-Object Windows.Media.DrawingVisual
    $dc = $visual.RenderOpen()
    $dc.PushTransform((New-Object Windows.Media.ScaleTransform ($size / 1024), ($size / 1024)))
    if ($art -eq 'ReadMD') {  # Mac app icons keep a margin: the tile is 824 of 1024
        $dc.PushTransform((New-Object Windows.Media.TranslateTransform 100, 100))
        $dc.PushTransform((New-Object Windows.Media.ScaleTransform (824 / 64), (824 / 64)))
        AppArt $dc $size
        $dc.Pop(); $dc.Pop()
    } else {
        $dc.PushTransform((New-Object Windows.Media.ScaleTransform 16, 16))
        FileArt $dc $size
        $dc.Pop()
    }
    $dc.Pop()
    $dc.Close()
    $bitmap = New-Object Windows.Media.Imaging.RenderTargetBitmap $size, $size, 96, 96, ([Windows.Media.PixelFormats]::Pbgra32)
    $bitmap.Render($visual)
    $encoder = New-Object Windows.Media.Imaging.PngBitmapEncoder
    $encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($bitmap))
    $stream = [IO.File]::Create($path)
    try { $encoder.Save($stream) } finally { $stream.Dispose() }
}

foreach ($art in 'ReadMD', 'MarkdownFile') {
    $folder = Join-Path $PSScriptRoot "$art.iconset"
    New-Item -ItemType Directory -Force $folder | Out-Null
    foreach ($base in 16, 32, 128, 256, 512) {
        Save (Join-Path $folder "icon_${base}x${base}.png") $base $art
        Save (Join-Path $folder "icon_${base}x${base}@2x.png") (2 * $base) $art
    }
}
