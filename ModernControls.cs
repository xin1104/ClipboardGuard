using System.ComponentModel;
using System.Drawing.Drawing2D;

namespace ClipboardGuard;

internal static class DrawingHelper
{
    internal static GraphicsPath CreateRoundedRectangle(RectangleF rect, float radius)
    {
        var path = new GraphicsPath();
        float r = Math.Min(radius, Math.Min(rect.Width, rect.Height) / 2f);
        float d = r * 2f;
        if (d <= 0.5f)
        {
            path.AddRectangle(rect);
            return path;
        }

        path.AddArc(rect.X, rect.Y, d, d, 180, 90);
        path.AddArc(rect.Right - d, rect.Y, d, d, 270, 90);
        path.AddArc(rect.Right - d, rect.Bottom - d, d, d, 0, 90);
        path.AddArc(rect.X, rect.Bottom - d, d, d, 90, 90);
        path.CloseFigure();
        return path;
    }
}

/// <summary>
/// 纯白圆角结构卡片容器。
/// </summary>
internal sealed class ModernCard : Panel
{
    [DesignerSerializationVisibility(DesignerSerializationVisibility.Hidden)]
    public int CornerRadius { get; set; } = 10;

    [DesignerSerializationVisibility(DesignerSerializationVisibility.Hidden)]
    public Color BorderColor { get; set; } = Color.FromArgb(229, 231, 235);

    [DesignerSerializationVisibility(DesignerSerializationVisibility.Hidden)]
    public Color FillColor { get; set; } = Color.White;

    public ModernCard()
    {
        SetStyle(
            ControlStyles.UserPaint |
            ControlStyles.AllPaintingInWmPaint |
            ControlStyles.OptimizedDoubleBuffer |
            ControlStyles.ResizeRedraw,
            true);
        BackColor = Color.White;
    }

    protected override void OnPaintBackground(PaintEventArgs e)
    {
        Color parentBack = Parent?.BackColor ?? Color.FromArgb(245, 247, 250);
        using var bg = new SolidBrush(parentBack);
        e.Graphics.FillRectangle(bg, ClientRectangle);
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
        var rect = new RectangleF(0.5f, 0.5f, Width - 1.5f, Height - 1.5f);
        using GraphicsPath path = DrawingHelper.CreateRoundedRectangle(rect, CornerRadius);
        using var fill = new SolidBrush(FillColor);
        using var pen = new Pen(BorderColor, 1f);
        e.Graphics.FillPath(fill, path);
        e.Graphics.DrawPath(pen, path);
    }
}

/// <summary>
/// 语义状态圆角胶囊标签。
/// </summary>
internal sealed class ModernBadge : Control
{
    private Color _badgeBackColor = Color.FromArgb(236, 253, 245);
    private Color _badgeForeColor = Color.FromArgb(5, 150, 105);
    private Color _dotColor = Color.FromArgb(16, 185, 129);

    public ModernBadge()
    {
        SetStyle(
            ControlStyles.UserPaint |
            ControlStyles.AllPaintingInWmPaint |
            ControlStyles.OptimizedDoubleBuffer |
            ControlStyles.ResizeRedraw,
            true);
        TabStop = false;
    }

    public void SetState(string text, Color backColor, Color foreColor, Color dotColor)
    {
        Text = text;
        _badgeBackColor = backColor;
        _badgeForeColor = foreColor;
        _dotColor = dotColor;
        Invalidate();
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
        e.Graphics.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;

        Color parentBack = Parent?.BackColor ?? Color.White;
        using (var pBg = new SolidBrush(parentBack))
        {
            e.Graphics.FillRectangle(pBg, ClientRectangle);
        }

        var rect = new RectangleF(0.5f, 0.5f, Width - 1.5f, Height - 1.5f);
        using GraphicsPath path = DrawingHelper.CreateRoundedRectangle(rect, Height / 2f);
        using var fill = new SolidBrush(_badgeBackColor);
        e.Graphics.FillPath(fill, path);

        float dotSize = Math.Max(6f, Height * 0.28f);
        float dotX = Height * 0.36f;
        float dotY = (Height - dotSize) / 2f;
        using (var dotBrush = new SolidBrush(_dotColor))
        {
            e.Graphics.FillEllipse(dotBrush, dotX, dotY, dotSize, dotSize);
        }

        int textLeft = (int)Math.Ceiling(dotX + dotSize + Height * 0.22f);
        var textRect = new Rectangle(textLeft, 0, Math.Max(1, Width - textLeft - 4), Height);
        TextRenderer.DrawText(
            e.Graphics,
            Text,
            Font,
            textRect,
            _badgeForeColor,
            TextFormatFlags.VerticalCenter | TextFormatFlags.Left | TextFormatFlags.NoPadding);
    }
}

/// <summary>
/// 抗锯齿现代拨动开关。
/// </summary>
internal sealed class ModernToggle : Control
{
    private bool _checked;
    private bool _hovered;

    public event EventHandler? CheckedChanged;

    [DesignerSerializationVisibility(DesignerSerializationVisibility.Hidden)]
    public bool Checked
    {
        get => _checked;
        set
        {
            if (_checked == value)
            {
                return;
            }
            _checked = value;
            Invalidate();
            CheckedChanged?.Invoke(this, EventArgs.Empty);
        }
    }

    public ModernToggle()
    {
        SetStyle(
            ControlStyles.UserPaint |
            ControlStyles.AllPaintingInWmPaint |
            ControlStyles.OptimizedDoubleBuffer |
            ControlStyles.ResizeRedraw |
            ControlStyles.Selectable,
            true);
        Cursor = Cursors.Hand;
        TabStop = true;
    }

    public void SetCheckedSilently(bool value)
    {
        if (_checked == value)
        {
            return;
        }
        _checked = value;
        Invalidate();
    }

    protected override void OnMouseEnter(EventArgs e)
    {
        base.OnMouseEnter(e);
        _hovered = true;
        Invalidate();
    }

    protected override void OnMouseLeave(EventArgs e)
    {
        base.OnMouseLeave(e);
        _hovered = false;
        Invalidate();
    }

    protected override void OnClick(EventArgs e)
    {
        base.OnClick(e);
        Checked = !Checked;
    }

    protected override void OnKeyDown(KeyEventArgs e)
    {
        base.OnKeyDown(e);
        if (e.KeyCode is Keys.Space or Keys.Enter)
        {
            e.Handled = true;
            Checked = !Checked;
        }
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
        Color parentBack = Parent?.BackColor ?? Color.White;
        using (var bg = new SolidBrush(parentBack))
        {
            e.Graphics.FillRectangle(bg, ClientRectangle);
        }

        Color trackColor = _checked
            ? (_hovered ? Color.FromArgb(29, 78, 216) : Color.FromArgb(37, 99, 235))
            : (_hovered ? Color.FromArgb(156, 163, 175) : Color.FromArgb(209, 213, 219));

        var trackRect = new RectangleF(1f, 1f, Width - 2.5f, Height - 2.5f);
        using GraphicsPath trackPath = DrawingHelper.CreateRoundedRectangle(trackRect, trackRect.Height / 2f);
        using (var trackBrush = new SolidBrush(trackColor))
        {
            e.Graphics.FillPath(trackBrush, trackPath);
        }

        float pad = Math.Max(2.5f, Height * 0.14f);
        float knobSize = trackRect.Height - pad * 2f;
        float knobX = _checked ? (trackRect.Right - pad - knobSize) : (trackRect.X + pad);
        float knobY = trackRect.Y + pad;

        using var knobBrush = new SolidBrush(Color.White);
        e.Graphics.FillEllipse(knobBrush, knobX, knobY, knobSize, knobSize);
    }
}

/// <summary>
/// 扁平圆角操作按钮。
/// </summary>
internal sealed class ModernButton : Control
{
    private bool _hovered;
    private bool _pressed;

    [DesignerSerializationVisibility(DesignerSerializationVisibility.Hidden)]
    public bool IsPrimary { get; set; } = true;

    [DesignerSerializationVisibility(DesignerSerializationVisibility.Hidden)]
    public int CornerRadius { get; set; } = 6;

    public ModernButton()
    {
        SetStyle(
            ControlStyles.UserPaint |
            ControlStyles.AllPaintingInWmPaint |
            ControlStyles.OptimizedDoubleBuffer |
            ControlStyles.ResizeRedraw |
            ControlStyles.Selectable,
            true);
        Cursor = Cursors.Hand;
        TabStop = true;
    }

    protected override void OnMouseEnter(EventArgs e)
    {
        base.OnMouseEnter(e);
        _hovered = true;
        Invalidate();
    }

    protected override void OnMouseLeave(EventArgs e)
    {
        base.OnMouseLeave(e);
        _hovered = false;
        _pressed = false;
        Invalidate();
    }

    protected override void OnMouseDown(MouseEventArgs e)
    {
        base.OnMouseDown(e);
        if (e.Button == MouseButtons.Left)
        {
            _pressed = true;
            Invalidate();
        }
    }

    protected override void OnMouseUp(MouseEventArgs e)
    {
        base.OnMouseUp(e);
        if (_pressed)
        {
            _pressed = false;
            Invalidate();
        }
    }

    protected override void OnKeyDown(KeyEventArgs e)
    {
        base.OnKeyDown(e);
        if (e.KeyCode is Keys.Space or Keys.Enter)
        {
            e.Handled = true;
            OnClick(EventArgs.Empty);
        }
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
        Color parentBack = Parent?.BackColor ?? Color.White;
        using (var bg = new SolidBrush(parentBack))
        {
            e.Graphics.FillRectangle(bg, ClientRectangle);
        }

        Color fillColor;
        Color textColor;
        Color? borderColor = null;

        if (IsPrimary)
        {
            fillColor = _pressed
                ? Color.FromArgb(30, 64, 175)
                : _hovered
                    ? Color.FromArgb(29, 78, 216)
                    : Color.FromArgb(37, 99, 235);
            textColor = Color.White;
        }
        else
        {
            fillColor = _pressed
                ? Color.FromArgb(229, 231, 235)
                : _hovered
                    ? Color.FromArgb(243, 244, 246)
                    : Color.White;
            textColor = Color.FromArgb(55, 65, 81);
            borderColor = Color.FromArgb(209, 213, 219);
        }

        var rect = new RectangleF(0.5f, 0.5f, Width - 1.5f, Height - 1.5f);
        using GraphicsPath path = DrawingHelper.CreateRoundedRectangle(rect, CornerRadius);
        using (var fill = new SolidBrush(fillColor))
        {
            e.Graphics.FillPath(fill, path);
        }

        if (borderColor.HasValue)
        {
            using var pen = new Pen(borderColor.Value, 1f);
            e.Graphics.DrawPath(pen, path);
        }

        TextRenderer.DrawText(
            e.Graphics,
            Text,
            Font,
            ClientRectangle,
            textColor,
            TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPadding);
    }
}

/// <summary>
/// 开启双缓冲防闪烁的简洁列表视图。
/// </summary>
internal sealed class BufferedListView : ListView
{
    public BufferedListView()
    {
        DoubleBuffered = true;
        SetStyle(ControlStyles.OptimizedDoubleBuffer | ControlStyles.AllPaintingInWmPaint, true);
    }
}

/// <summary>
/// 托盘右键菜单简洁渲染器。
/// </summary>
internal sealed class ModernMenuRenderer : ToolStripProfessionalRenderer
{
    public ModernMenuRenderer() : base(new ModernMenuColorTable())
    {
        RoundedEdges = false;
    }

    private sealed class ModernMenuColorTable : ProfessionalColorTable
    {
        public override Color MenuItemSelected => Color.FromArgb(239, 246, 255);
        public override Color MenuItemBorder => Color.FromArgb(191, 219, 254);
        public override Color MenuBorder => Color.FromArgb(229, 231, 235);
        public override Color ToolStripDropDownBackground => Color.White;
        public override Color ImageMarginGradientBegin => Color.White;
        public override Color ImageMarginGradientMiddle => Color.White;
        public override Color ImageMarginGradientEnd => Color.White;
        public override Color SeparatorDark => Color.FromArgb(229, 231, 235);
        public override Color SeparatorLight => Color.Transparent;
        public override Color CheckBackground => Color.FromArgb(239, 246, 255);
        public override Color CheckSelectedBackground => Color.FromArgb(219, 234, 254);
    }
}
