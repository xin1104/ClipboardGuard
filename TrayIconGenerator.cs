using System.Drawing.Drawing2D;
using System.Drawing.Imaging;

namespace ClipboardGuard;

/// <summary>
/// 采用高分辨率母版超采样预渲染三态托盘图标与高清窗口图标，避免轮询期间重复申请 GDI 句柄。
/// </summary>
internal sealed class TrayIconSet : IDisposable
{
    private const int MasterCanvasSize = 256;
    private bool _disposed;

    internal Icon WindowIcon { get; }
    internal Icon NormalIcon { get; }
    internal Icon OccupiedIcon { get; }
    internal Icon PausedIcon { get; }

    internal TrayIconSet()
    {
        int traySize = Math.Clamp(SystemInformation.SmallIconSize.Width, 16, 64);

        NormalIcon = CreateSupersampledIcon(
            traySize,
            Color.FromArgb(59, 130, 246),
            Color.FromArgb(29, 78, 216),
            Color.FromArgb(30, 64, 175),
            Color.FromArgb(16, 185, 129),
            Color.FromArgb(5, 150, 105),
            showCheckmark: traySize >= 24);

        OccupiedIcon = CreateSupersampledIcon(
            traySize,
            Color.FromArgb(245, 158, 11),
            Color.FromArgb(217, 119, 6),
            Color.FromArgb(180, 83, 9),
            Color.FromArgb(254, 243, 199),
            Color.FromArgb(253, 230, 138),
            showCheckmark: false);

        PausedIcon = CreateSupersampledIcon(
            traySize,
            Color.FromArgb(156, 163, 175),
            Color.FromArgb(75, 85, 99),
            Color.FromArgb(55, 65, 81),
            Color.FromArgb(229, 231, 235),
            Color.FromArgb(209, 213, 219),
            showCheckmark: false);

        WindowIcon = LoadHighResWindowIcon();
    }

    internal Icon GetForState(GuardVisualState state) => state switch
    {
        GuardVisualState.Occupied or GuardVisualState.TransferGrace => OccupiedIcon,
        GuardVisualState.Paused => PausedIcon,
        _ => NormalIcon
    };

    private static Icon LoadHighResWindowIcon()
    {
        try
        {
            string? exePath = Environment.ProcessPath;
            if (!string.IsNullOrWhiteSpace(exePath) && File.Exists(exePath))
            {
                Icon? extracted = Icon.ExtractAssociatedIcon(exePath);
                if (extracted is not null)
                {
                    return extracted;
                }
            }
        }
        catch
        {
            // 回退至内存中生成的高清 64px 图标
        }

        return CreateSupersampledIcon(
            64,
            Color.FromArgb(59, 130, 246),
            Color.FromArgb(29, 78, 216),
            Color.FromArgb(30, 64, 175),
            Color.FromArgb(16, 185, 129),
            Color.FromArgb(5, 150, 105),
            showCheckmark: true);
    }

    private static Icon CreateSupersampledIcon(
        int targetSize,
        Color bgStart,
        Color bgEnd,
        Color ringColor,
        Color dotStart,
        Color dotEnd,
        bool showCheckmark)
    {
        bool detailed = targetSize >= 24;
        using var master = RenderMasterBitmap(MasterCanvasSize, bgStart, bgEnd, ringColor, dotStart, dotEnd, detailed, showCheckmark);
        using var scaled = new Bitmap(targetSize, targetSize, PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(scaled))
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            g.CompositingQuality = CompositingQuality.HighQuality;
            g.Clear(Color.Transparent);
            g.DrawImage(master, 0, 0, targetSize, targetSize);
        }

        IntPtr hIcon = scaled.GetHicon();
        try
        {
            using Icon temp = Icon.FromHandle(hIcon);
            return (Icon)temp.Clone();
        }
        finally
        {
            NativeMethods.DestroyIcon(hIcon);
        }
    }

    private static Bitmap RenderMasterBitmap(
        int size,
        Color bgStart,
        Color bgEnd,
        Color ringColor,
        Color dotStart,
        Color dotEnd,
        bool detailed,
        bool showCheckmark)
    {
        float s = size;
        var bmp = new Bitmap(size, size, PixelFormat.Format32bppArgb);
        using var g = Graphics.FromImage(bmp);

        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.InterpolationMode = InterpolationMode.HighQualityBicubic;
        g.PixelOffsetMode = PixelOffsetMode.HighQuality;
        g.CompositingQuality = CompositingQuality.HighQuality;
        g.Clear(Color.Transparent);

        float pad = s * 0.045f;
        float bgW = s - pad * 2f;
        float bgR = s * 0.23f;
        var bgRect = new RectangleF(pad, pad, bgW, bgW);

        using (GraphicsPath bgPath = CreateRoundedRect(pad, pad, bgW, bgW, bgR))
        using (var bgBrush = new LinearGradientBrush(bgRect, bgStart, bgEnd, LinearGradientMode.ForwardDiagonal))
        {
            g.FillPath(bgBrush, bgPath);
        }

        float inset = s * 0.014f;
        using (GraphicsPath innerPath = CreateRoundedRect(pad + inset, pad + inset, bgW - inset * 2f, bgW - inset * 2f, bgR - inset))
        using (var hlPen = new Pen(Color.FromArgb(65, 255, 255, 255), s * 0.018f))
        {
            g.DrawPath(hlPen, innerPath);
        }

        float bx = s * 0.24f;
        float by = s * 0.23f;
        float bw = s * 0.52f;
        float bh = s * 0.59f;
        float br = s * 0.085f;

        using (GraphicsPath shadowPath = CreateRoundedRect(bx, by + s * 0.025f, bw, bh, br))
        using (var shadowBrush = new SolidBrush(Color.FromArgb(45, 15, 23, 42)))
        {
            g.FillPath(shadowBrush, shadowPath);
        }

        using (GraphicsPath boardPath = CreateRoundedRect(bx, by, bw, bh, br))
        using (var boardBrush = new SolidBrush(Color.FromArgb(250, 255, 255, 255)))
        {
            g.FillPath(boardBrush, boardPath);
        }

        float slotW = s * 0.30f;
        float slotH = s * 0.14f;
        float slotX = (s - slotW) / 2f;
        float slotY = s * 0.165f;
        using (GraphicsPath slotPath = CreateRoundedRect(slotX, slotY, slotW, slotH, s * 0.06f))
        using (var slotBrush = new SolidBrush(bgEnd))
        {
            g.FillPath(slotBrush, slotPath);
        }

        float clipW = s * 0.22f;
        float clipH = s * 0.09f;
        float clipX = (s - clipW) / 2f;
        float clipY = s * 0.185f;
        using (GraphicsPath clipPath = CreateRoundedRect(clipX, clipY, clipW, clipH, s * 0.042f))
        using (var clipBrush = new SolidBrush(Color.White))
        {
            g.FillPath(clipBrush, clipPath);
        }

        if (detailed)
        {
            using var lineBrush = new SolidBrush(Color.FromArgb(140, bgStart));
            using GraphicsPath l1 = CreateRoundedRect(s * 0.33f, s * 0.43f, s * 0.34f, s * 0.062f, s * 0.031f);
            using GraphicsPath l2 = CreateRoundedRect(s * 0.33f, s * 0.56f, s * 0.23f, s * 0.062f, s * 0.031f);
            g.FillPath(lineBrush, l1);
            g.FillPath(lineBrush, l2);
        }

        float dotD = s * 0.33f;
        float dotX = s * 0.615f;
        float dotY = s * 0.615f;
        float ringPad = s * 0.045f;

        using (var ringBrush = new SolidBrush(ringColor))
        {
            g.FillEllipse(ringBrush, dotX - ringPad, dotY - ringPad, dotD + ringPad * 2f, dotD + ringPad * 2f);
        }

        var dotRect = new RectangleF(dotX, dotY, dotD, dotD);
        using (var dotBrush = new LinearGradientBrush(dotRect, dotStart, dotEnd, LinearGradientMode.ForwardDiagonal))
        {
            g.FillEllipse(dotBrush, dotRect);
        }

        if (showCheckmark)
        {
            using var checkPen = new Pen(Color.White, s * 0.05f)
            {
                StartCap = LineCap.Round,
                EndCap = LineCap.Round,
                LineJoin = LineJoin.Round
            };
            PointF[] pts =
            [
                new PointF(dotX + dotD * 0.27f, dotY + dotD * 0.52f),
                new PointF(dotX + dotD * 0.44f, dotY + dotD * 0.69f),
                new PointF(dotX + dotD * 0.74f, dotY + dotD * 0.35f)
            ];
            g.DrawLines(checkPen, pts);
        }

        return bmp;
    }

    private static GraphicsPath CreateRoundedRect(float x, float y, float w, float h, float r)
    {
        var path = new GraphicsPath();
        r = Math.Min(r, Math.Min(w, h) / 2f);
        float d = r * 2f;
        if (d <= 0.1f)
        {
            path.AddRectangle(new RectangleF(x, y, w, h));
            return path;
        }

        path.AddArc(x, y, d, d, 180, 90);
        path.AddArc(x + w - d, y, d, d, 270, 90);
        path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
        path.AddArc(x, y + h - d, d, d, 90, 90);
        path.CloseFigure();
        return path;
    }

    public void Dispose()
    {
        if (_disposed)
        {
            return;
        }

        _disposed = true;
        WindowIcon.Dispose();
        NormalIcon.Dispose();
        OccupiedIcon.Dispose();
        PausedIcon.Dispose();
    }
}
