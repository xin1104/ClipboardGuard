param(
    [string]$OutputPath = (Join-Path $PSScriptRoot "app.ico")
)

Add-Type -AssemblyName System.Drawing

function New-RoundedRectPath {
    param([float]$x, [float]$y, [float]$w, [float]$h, [float]$r)
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = $r * 2
    if ($d -le 0) {
        $path.AddRectangle([System.Drawing.RectangleF]::new($x, $y, $w, $h))
        return $path
    }
    $path.AddArc($x, $y, $d, $d, 180, 90)
    $path.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $path.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $path.CloseFigure()
    return $path
}

function Render-IconPngBytes {
    param([int]$size)
    $bmp = New-Object System.Drawing.Bitmap($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    try {
        $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
        $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
        $g.Clear([System.Drawing.Color]::Transparent)

        $pad = [float]($size * 0.06)
        $bgW = [float]($size - $pad * 2)
        $bgR = [float]($size * 0.24)
        $bgPath = New-RoundedRectPath $pad $pad $bgW $bgW $bgR
        $bgBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 37, 99, 235))
        $g.FillPath($bgBrush, $bgPath)
        $bgBrush.Dispose()
        $bgPath.Dispose()

        # 剪贴板主体白色轮廓
        $bx = [float]($size * 0.26)
        $by = [float]($size * 0.24)
        $bw = [float]($size * 0.48)
        $bh = [float]($size * 0.56)
        $br = [float]($size * 0.09)
        $boardPath = New-RoundedRectPath $bx $by $bw $bh $br
        $strokeW = [Math]::Max(1.4, [float]($size * 0.085))
        $whitePen = New-Object System.Drawing.Pen([System.Drawing.Color]::White, $strokeW)
        $g.DrawPath($whitePen, $boardPath)
        $boardPath.Dispose()
        $whitePen.Dispose()

        # 顶部夹子
        $cw = [float]($size * 0.26)
        $ch = [float]($size * 0.13)
        $cx = [float](($size - $cw) / 2.0)
        $cy = [float]($size * 0.17)
        $cr = [float]($size * 0.05)
        $clipPath = New-RoundedRectPath $cx $cy $cw $ch $cr
        $whiteBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::White)
        $g.FillPath($whiteBrush, $clipPath)
        $clipPath.Dispose()
        $whiteBrush.Dispose()

        # 右下角守护状态点
        $dotSize = [float]($size * 0.24)
        $dotX = [float]($size * 0.68)
        $dotY = [float]($size * 0.68)
        $ringBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 37, 99, 235))
        $g.FillEllipse($ringBrush, $dotX - $size * 0.04, $dotY - $size * 0.04, $dotSize + $size * 0.08, $dotSize + $size * 0.08)
        $ringBrush.Dispose()

        $greenBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 16, 185, 129))
        $g.FillEllipse($greenBrush, $dotX, $dotY, $dotSize, $dotSize)
        $greenBrush.Dispose()

        $ms = New-Object System.IO.MemoryStream
        $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
        return $ms.ToArray()
    }
    finally {
        $g.Dispose()
        $bmp.Dispose()
    }
}

$sizes = @(16, 24, 32, 48, 64)
$images = @()
foreach ($s in $sizes) {
    $images += ,@($s, (Render-IconPngBytes -size $s))
}

$fs = [System.IO.File]::Create($OutputPath)
$bw = New-Object System.IO.BinaryWriter($fs)
try {
    # ICONDIR header
    $bw.Write([uint16]0)
    $bw.Write([uint16]1)
    $bw.Write([uint16]$images.Count)

    $offset = 6 + (16 * $images.Count)
    foreach ($entry in $images) {
        $s = [int]$entry[0]
        $bytes = [byte[]]$entry[1]
        $bw.Write([byte]($(if ($s -ge 256) { 0 } else { $s })))
        $bw.Write([byte]($(if ($s -ge 256) { 0 } else { $s })))
        $bw.Write([byte]0)
        $bw.Write([byte]0)
        $bw.Write([uint16]1)
        $bw.Write([uint16]32)
        $bw.Write([uint32]$bytes.Length)
        $bw.Write([uint32]$offset)
        $offset += $bytes.Length
    }

    foreach ($entry in $images) {
        $bw.Write([byte[]]$entry[1])
    }
}
finally {
    $bw.Dispose()
    $fs.Dispose()
}

Write-Output "Generated icon: $OutputPath"
