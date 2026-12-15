param(
    [string]$OutputPath = (Join-Path $PSScriptRoot "app.ico")
)

Add-Type -AssemblyName System.Drawing

function New-RoundedRectPath {
    param([float]$x, [float]$y, [float]$w, [float]$h, [float]$r)
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $r = [Math]::Min($r, [Math]::Min($w, $h) / 2.0)
    $d = $r * 2.0
    if ($d -le 0.5) {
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

function New-MasterBitmap {
    param([int]$masterSize, [bool]$detailed)
    $s = [float]$masterSize
    $bmp = New-Object System.Drawing.Bitmap($masterSize, $masterSize, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    try {
        $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
        $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
        $g.CompositingQuality = [System.Drawing.Drawing2D.CompositingQuality]::HighQuality
        $g.Clear([System.Drawing.Color]::Transparent)

        # 1. 圆角渐变底座
        $pad = $s * 0.045
        $bgW = $s - $pad * 2.0
        $bgR = $s * 0.23
        $bgRect = [System.Drawing.RectangleF]::new($pad, $pad, $bgW, $bgW)
        $bgPath = New-RoundedRectPath $pad $pad $bgW $bgW $bgR
        $bgBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
            $bgRect,
            [System.Drawing.Color]::FromArgb(255, 59, 130, 246),
            [System.Drawing.Color]::FromArgb(255, 29, 78, 216),
            [System.Drawing.Drawing2D.LinearGradientMode]::ForwardDiagonal)
        $g.FillPath($bgBrush, $bgPath)
        $bgBrush.Dispose()

        # 细腻顶部内高光边
        $inset = $s * 0.014
        $innerPath = New-RoundedRectPath ($pad + $inset) ($pad + $inset) ($bgW - $inset * 2.0) ($bgW - $inset * 2.0) ($bgR - $inset)
        $hlPen = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(65, 255, 255, 255), ($s * 0.018))
        $g.DrawPath($hlPen, $innerPath)
        $hlPen.Dispose()
        $innerPath.Dispose()
        $bgPath.Dispose()

        # 2. 剪贴板实心白色主体（高对比度，缩放不糊）
        $bx = $s * 0.24
        $by = $s * 0.23
        $bw = $s * 0.52
        $bh = $s * 0.59
        $br = $s * 0.085

        # 轻微投影增强层次
        $shadowPath = New-RoundedRectPath $bx ($by + $s * 0.025) $bw $bh $br
        $shadowBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(45, 15, 23, 42))
        $g.FillPath($shadowBrush, $shadowPath)
        $shadowBrush.Dispose()
        $shadowPath.Dispose()

        $boardPath = New-RoundedRectPath $bx $by $bw $bh $br
        $boardBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(250, 255, 255, 255))
        $g.FillPath($boardBrush, $boardPath)
        $boardBrush.Dispose()
        $boardPath.Dispose()

        # 3. 顶部立体夹头（深蓝外槽 + 纯白圆角夹扣）
        $slotW = $s * 0.30
        $slotH = $s * 0.14
        $slotX = ($s - $slotW) / 2.0
        $slotY = $s * 0.165
        $slotPath = New-RoundedRectPath $slotX $slotY $slotW $slotH ($s * 0.06)
        $slotBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 37, 99, 235))
        $g.FillPath($slotBrush, $slotPath)
        $slotBrush.Dispose()
        $slotPath.Dispose()

        $clipW = $s * 0.22
        $clipH = $s * 0.09
        $clipX = ($s - $clipW) / 2.0
        $clipY = $s * 0.185
        $clipPath = New-RoundedRectPath $clipX $clipY $clipW $clipH ($s * 0.042)
        $clipBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::White)
        $g.FillPath($clipBrush, $clipPath)
        $clipBrush.Dispose()
        $clipPath.Dispose()

        # 4. 剪贴板内部文本线条（>= 24px 渲染精致双行，小尺寸省略保锐利）
        if ($detailed) {
            $lineBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 191, 219, 254))
            $l1 = New-RoundedRectPath ($s * 0.33) ($s * 0.43) ($s * 0.34) ($s * 0.062) ($s * 0.031)
            $l2 = New-RoundedRectPath ($s * 0.33) ($s * 0.56) ($s * 0.23) ($s * 0.062) ($s * 0.031)
            $g.FillPath($lineBrush, $l1)
            $g.FillPath($lineBrush, $l2)
            $l1.Dispose()
            $l2.Dispose()
            $lineBrush.Dispose()
        }

        # 5. 右下角守护状态圆章（带切边外环 + 翡翠绿渐变 + 白色对勾）
        $dotD = $s * 0.33
        $dotX = $s * 0.615
        $dotY = $s * 0.615
        $ringPad = $s * 0.045

        $ringBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 30, 64, 175))
        $g.FillEllipse($ringBrush, $dotX - $ringPad, $dotY - $ringPad, $dotD + $ringPad * 2.0, $dotD + $ringPad * 2.0)
        $ringBrush.Dispose()

        $dotRect = [System.Drawing.RectangleF]::new($dotX, $dotY, $dotD, $dotD)
        $dotBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
            $dotRect,
            [System.Drawing.Color]::FromArgb(255, 16, 185, 129),
            [System.Drawing.Color]::FromArgb(255, 5, 150, 105),
            [System.Drawing.Drawing2D.LinearGradientMode]::ForwardDiagonal)
        $g.FillEllipse($dotBrush, $dotRect)
        $dotBrush.Dispose()

        if ($detailed) {
            $checkPen = New-Object System.Drawing.Pen([System.Drawing.Color]::White, ($s * 0.048))
            $checkPen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
            $checkPen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
            $checkPen.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
            $pts = [System.Drawing.PointF[]]@(
                [System.Drawing.PointF]::new($dotX + $dotD * 0.27, $dotY + $dotD * 0.52),
                [System.Drawing.PointF]::new($dotX + $dotD * 0.44, $dotY + $dotD * 0.69),
                [System.Drawing.PointF]::new($dotX + $dotD * 0.74, $dotY + $dotD * 0.35)
            )
            $g.DrawLines($checkPen, $pts)
            $checkPen.Dispose()
        }

        return $bmp
    }
    finally {
        $g.Dispose()
    }
}

function Render-IconPngBytes {
    param([int]$targetSize, [System.Drawing.Bitmap]$masterBmp)
    $dst = New-Object System.Drawing.Bitmap($targetSize, $targetSize, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($dst)
    try {
        $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
        $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
        $g.CompositingQuality = [System.Drawing.Drawing2D.CompositingQuality]::HighQuality
        $g.Clear([System.Drawing.Color]::Transparent)
        $g.DrawImage($masterBmp, 0, 0, $targetSize, $targetSize)

        $ms = New-Object System.IO.MemoryStream
        $dst.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
        return $ms.ToArray()
    }
    finally {
        $g.Dispose()
        $dst.Dispose()
    }
}

$masterDetailed = New-MasterBitmap -masterSize 512 -detailed $true
$masterCompact = New-MasterBitmap -masterSize 512 -detailed $false

try {
    $sizes = @(16, 20, 24, 32, 40, 48, 64, 128, 256)
    $images = @()
    foreach ($s in $sizes) {
        $src = if ($s -ge 24) { $masterDetailed } else { $masterCompact }
        $images += ,@($s, (Render-IconPngBytes -targetSize $s -masterBmp $src))
    }

    $fs = [System.IO.File]::Create($OutputPath)
    $bw = New-Object System.IO.BinaryWriter($fs)
    try {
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
}
finally {
    $masterDetailed.Dispose()
    $masterCompact.Dispose()
}

Write-Output "Generated HD icon (9 sizes, 16px-256px): $OutputPath"
