# Draws the icon files of this folder and of editor/vscode again. Only needed after a change here.
# The Sunrise icon in all sizes: sun #f0a91b over two green lines, on a white square with round corners.
Add-Type -AssemblyName System.Drawing
function Draw([int]$size, [string]$kind) {
  $b = New-Object Drawing.Bitmap $size, $size
  $g = [Drawing.Graphics]::FromImage($b); $g.SmoothingMode = 'AntiAlias'; $g.PixelOffsetMode = 'HighQuality'
  $s = $size / 64.0; $g.ScaleTransform($s, $s)
  $green = [Drawing.ColorTranslator]::FromHtml('#0a5c4c'); $sun = [Drawing.ColorTranslator]::FromHtml('#f0a91b')
  if ($kind -ne 'bare') {
    $p = New-Object Drawing.Drawing2D.GraphicsPath; $r = 26
    if ($kind -eq 'app') { $x = 1; $y = 1; $w = 62; $h = 62 } else { $x = 8; $y = 1; $w = 48; $h = 62; $r = 12 }
    $p.AddArc($x, $y, $r, $r, 180, 90); $p.AddArc($x + $w - $r, $y, $r, $r, 270, 90); $p.AddArc($x + $w - $r, $y + $h - $r, $r, $r, 0, 90); $p.AddArc($x, $y + $h - $r, $r, $r, 90, 90); $p.CloseFigure()
    $g.FillPath([Drawing.Brushes]::White, $p)
    $g.DrawPath((New-Object Drawing.Pen ([Drawing.ColorTranslator]::FromHtml('#cfdcd8')), ([Math]::Max(1.5, 1 / $s))), $p)
    $f = if ($kind -eq 'app') { 0.74 } else { 0.58 }
    $g.TranslateTransform(32, 32); $g.ScaleTransform($f, $f); $g.TranslateTransform(-32, -37)
  }
  $g.FillPie((New-Object Drawing.SolidBrush $sun), 11, 16, 42, 42, 180, 180)
  $pen = New-Object Drawing.Pen $green, $(if ($size -le 24) { 7.5 } else { 6 }); $pen.StartCap = $pen.EndCap = 'Round'
  $g.DrawLine($pen, 8, 46, 56, 46); $g.DrawLine($pen, 19, 57, 45, 57)
  $g.Dispose(); $b
}
function Save-Icon([string]$kind, [string]$to) {
  $sizes = 16, 20, 24, 32, 40, 48, 64, 128, 256; $all = @()
  foreach ($n in $sizes) { $m = New-Object IO.MemoryStream; (Draw $n $kind).Save($m, 'Png'); $all += , $m.ToArray() }
  $o = New-Object IO.MemoryStream; $w = New-Object IO.BinaryWriter $o
  $w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$sizes.Count); $at = 6 + 16 * $sizes.Count
  for ($i = 0; $i -lt $sizes.Count; $i++) { $d = $sizes[$i] % 256; $w.Write([byte]$d); $w.Write([byte]$d); $w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]32); $w.Write([uint32]$all[$i].Length); $w.Write([uint32]$at); $at += $all[$i].Length }
  foreach ($d in $all) { $w.Write([byte[]]$d) }
  [IO.File]::WriteAllBytes($to, $o.ToArray())
}
$d = $PSScriptRoot
Save-Icon 'app' "$d\asaan.ico"; Save-Icon 'file' "$d\an-file.ico"; (Draw 256 'app').Save("$d\..\..\editor\vscode\icon.png")
