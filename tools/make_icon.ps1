# Genera res\deskboard.ico: calendario azul con anillas y una nota ámbar encima con la esquina doblada
# (propuesta A, elegida por el usuario el 30-10-2026). Varios tamaños; el de 256 px va como PNG dentro del ICO.
# Uso: powershell -NoProfile -ExecutionPolicy Bypass -File tools\make_icon.ps1
Add-Type -AssemblyName System.Drawing
$out = Join-Path $PSScriptRoot "..\res\deskboard.ico"
$sizes = 16, 20, 24, 32, 40, 48, 64, 256

function Brush([int]$rgb, [int]$a = 255) {
  New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb($a, ($rgb -shr 16) -band 255, ($rgb -shr 8) -band 255, $rgb -band 255))
}

# Rectángulo redondeado en unidades de la rejilla de 64.
function RoundRect([single]$x, [single]$y, [single]$w, [single]$h, [single]$r) {
  $p = New-Object System.Drawing.Drawing2D.GraphicsPath
  $d = 2 * $r
  $p.AddArc($x, $y, $d, $d, 180, 90)
  $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
  $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
  $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
  $p.CloseFigure()
  return $p
}

function Poly($pts) {
  $arr = for ($i = 0; $i -lt $pts.Count; $i += 2) { New-Object System.Drawing.PointF ([single]$pts[$i]), ([single]$pts[$i + 1]) }
  return [System.Drawing.PointF[]]$arr
}

function Draw-Icon([int]$s) {
  $bmp = New-Object System.Drawing.Bitmap $s, $s, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.SmoothingMode = 'AntiAlias'
  $g.PixelOffsetMode = 'HighQuality'
  $g.Clear([System.Drawing.Color]::Transparent)
  $g.ScaleTransform([single]($s / 64.0), [single]($s / 64.0))  # se dibuja en la rejilla de 64 de la propuesta

  # Calendario: cuerpo azul claro, cabecera azul oscura y dos anillas.
  $g.FillPath((Brush 0x85B7EB), (RoundRect 6 10 44 44 6))
  $g.FillPath((Brush 0x3E7CB8), (RoundRect 6 10 44 12 6))
  $g.FillRectangle((Brush 0x3E7CB8), [single]6, [single]16, [single]44, [single]6)
  $g.FillPath((Brush 0x24527F), (RoundRect 15 6 4 9 2))
  $g.FillPath((Brush 0x24527F), (RoundRect 37 6 4 9 2))
  # Casillas de días que asoman por la izquierda de la nota.
  foreach ($c in @(@(12, 27), @(21, 27), @(12, 36), @(12, 45))) { $g.FillPath((Brush 0xFFFFFF 230), (RoundRect $c[0] $c[1] 6 5 1)) }

  # Nota ámbar algo girada, con la esquina inferior derecha doblada.
  $g.FillPolygon((Brush 0xFAC775), (Poly @(28, 30, 58, 27, 60, 52, 46, 55, 31, 56)))
  $g.FillPolygon((Brush 0xD9A04A), (Poly @(46, 55, 60, 52, 48, 46)))
  if ($s -ge 24) {  # las rayas de texto, solo donde se distinguen
    $state = $g.Save()
    $g.TranslateTransform([single]43, [single]38); $g.RotateTransform([single]-6); $g.TranslateTransform([single]-43, [single]-38)
    $g.FillPath((Brush 0x9A6A1E), (RoundRect 34 34.75 18 2.5 1))
    $g.FillPath((Brush 0x9A6A1E), (RoundRect 34 41.75 13 2.5 1))
    $g.Restore($state)
  }
  $g.Dispose()

  $ms = New-Object System.IO.MemoryStream
  if ($s -ge 256) {
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)  # 256 px: PNG dentro del ICO
  } else {
    # Tamaños pequeños: DIB clásico (BITMAPINFOHEADER + BGRA de abajo arriba + máscara AND vacía)
    $bw = New-Object System.IO.BinaryWriter $ms
    $bw.Write([UInt32]40); $bw.Write([Int32]$s); $bw.Write([Int32](2 * $s)); $bw.Write([UInt16]1); $bw.Write([UInt16]32)
    $bw.Write([UInt32]0); $bw.Write([UInt32]0); $bw.Write([Int32]0); $bw.Write([Int32]0); $bw.Write([UInt32]0); $bw.Write([UInt32]0)
    $data = $bmp.LockBits((New-Object System.Drawing.Rectangle 0, 0, $s, $s), 'ReadOnly', ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb))
    $row = New-Object byte[] ($s * 4)
    for ($y = $s - 1; $y -ge 0; $y--) {
      [System.Runtime.InteropServices.Marshal]::Copy([IntPtr]($data.Scan0.ToInt64() + $y * $data.Stride), $row, 0, $s * 4)
      $bw.Write($row)
    }
    $bmp.UnlockBits($data)
    $maskRow = [int]([Math]::Ceiling($s / 32.0) * 4)
    $bw.Write((New-Object byte[] ($maskRow * $s)))
    $bw.Flush()
  }
  if ($env:ICON_PREVIEW) { $bmp.Save((Join-Path $env:ICON_PREVIEW "icono-$s.png"), [System.Drawing.Imaging.ImageFormat]::Png) }
  $bmp.Dispose()
  return ,$ms.ToArray()
}

$images = foreach ($s in $sizes) { ,(Draw-Icon $s) }
$fs = [System.IO.File]::Create($out)
$w = New-Object System.IO.BinaryWriter $fs
$w.Write([UInt16]0); $w.Write([UInt16]1); $w.Write([UInt16]$sizes.Count)   # ICONDIR
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {                                      # ICONDIRENTRY
  $s = $sizes[$i]; $len = $images[$i].Length
  $w.Write([byte]($(if ($s -ge 256) { 0 } else { $s }))); $w.Write([byte]($(if ($s -ge 256) { 0 } else { $s })))
  $w.Write([byte]0); $w.Write([byte]0); $w.Write([UInt16]1); $w.Write([UInt16]32)
  $w.Write([UInt32]$len); $w.Write([UInt32]$offset); $offset += $len
}
foreach ($img in $images) { $w.Write($img) }
$w.Close()
"Escrito $out"
