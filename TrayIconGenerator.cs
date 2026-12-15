using System.Drawing.Drawing2D;
using System.Drawing.Imaging;

namespace ClipboardGuard;

/// <summary>
/// 一次性预生成并缓存三态系统托盘图标，避免轮询期间重复申请 GDI 句柄。
/// </summary>
internal sealed class TrayIconSet : IDisposable
{
    private bool _disposed;

    internal Icon NormalIcon { get; }
    internal Icon OccupiedIcon { get; }
    internal Icon PausedIcon { get; }

    internal TrayIconSet()
    {
        int size = Math.Max(16, Math.Min(32, SystemInformation.SmallIconSize.Width));
        NormalIcon = CreateIcon(size, Color.FromArgb(37, 99, 235), Color.FromArgb(16, 185, 129));
        OccupiedIcon = CreateIcon(size, Color.FromArgb(217, 119, 6), Color.FromArgb(254, 243, 199));
        PausedIcon = CreateIcon(size, Color.FromArgb(107, 114, 128), Color.FromArgb(209, 213, 219));
    }

    internal Icon GetForState(GuardVisualState state) => state switch
    {
        GuardVisualState.Occupied or GuardVisualState.TransferGrace => OccupiedIcon,
        GuardVisualState.Paused => PausedIcon,
        _ => NormalIcon
    };

    private static Icon CreateIcon(int size, Color background, Color dotColor)
    {
        using var bmp = new Bitmap(size, size, PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(bmp))
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            g.Clear(Color.Transparent);

            float pad = size * 0.04f;
            float bgW = size - pad * 2f;
            float bgR = size * 0.24f;

            using (GraphicsPath bgPath = CreateRoundedRect(pad, pad, bgW, bgW, bgR))
            using (var bgBrush = new SolidBrush(background))
            {
                g.FillPath(bgBrush, bgPath);
            }

            float bx = size * 0.26f;
            float by = size * 0.25f;
            float bw = size * 0.48f;
            float bh = size * 0.55f;
            float br = size * 0.09f;
            float strokeW = Math.Max(1.3f, size * 0.09f);

            using (GraphicsPath boardPath = CreateRoundedRect(bx, by, bw, bh, br))
            using (var whitePen = new Pen(Color.White, strokeW))
            {
                g.DrawPath(whitePen, boardPath);
            }

            float cw = size * 0.28f;
            float ch = size * 0.14f;
            float cx = (size - cw) / 2f;
            float cy = size * 0.17f;

            using (GraphicsPath clipPath = CreateRoundedRect(cx, cy, cw, ch, size * 0.05f))
            using (var whiteBrush = new SolidBrush(Color.White))
            {
                g.FillPath(whiteBrush, clipPath);
            }

            float dotSize = size * 0.28f;
            float dotX = size * 0.66f;
            float dotY = size * 0.66f;

            using (var ringBrush = new SolidBrush(background))
            {
                g.FillEllipse(ringBrush, dotX - size * 0.05f, dotY - size * 0.05f, dotSize + size * 0.10f, dotSize + size * 0.10f);
            }

            using (var dotBrush = new SolidBrush(dotColor))
            {
                g.FillEllipse(dotBrush, dotX, dotY, dotSize, dotSize);
            }
        }

        IntPtr hIcon = bmp.GetHicon();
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

    private static GraphicsPath CreateRoundedRect(float x, float y, float w, float h, float r)
    {
        var path = new GraphicsPath();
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
        NormalIcon.Dispose();
        OccupiedIcon.Dispose();
        PausedIcon.Dispose();
    }
}
