#include "icons.h"
#include "resource.h"

#include <objidl.h>
#include <gdiplus.h>

namespace cg {

namespace {

int g_gdiplusRefCount = 0;
ULONG_PTR g_gdiplusToken = 0;

void AddRoundedRect(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
    r = std::min(r, std::min(w, h) / 2.0f);
    float d = r * 2.0f;
    if (d <= 0.5f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

HICON RenderSupersampledIcon(
    int targetSize,
    Gdiplus::Color bgStart,
    Gdiplus::Color bgEnd,
    Gdiplus::Color ringColor,
    Gdiplus::Color dotStart,
    Gdiplus::Color dotEnd,
    bool showCheckmark) {
    constexpr int kMaster = 256;
    const float s = static_cast<float>(kMaster);
    const bool detailed = targetSize >= 24;

    Gdiplus::Bitmap master(kMaster, kMaster, PixelFormat32bppARGB);
    {
        Gdiplus::Graphics g(&master);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.SetCompositingQuality(Gdiplus::CompositingQualityHighQuality);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));

        float pad = s * 0.045f;
        float bgW = s - pad * 2.0f;
        float bgR = s * 0.23f;
        Gdiplus::RectF bgRect(pad, pad, bgW, bgW);

        {
            Gdiplus::GraphicsPath bgPath;
            AddRoundedRect(bgPath, pad, pad, bgW, bgW, bgR);
            Gdiplus::LinearGradientBrush bgBrush(bgRect, bgStart, bgEnd, Gdiplus::LinearGradientModeForwardDiagonal);
            g.FillPath(&bgBrush, &bgPath);
        }

        {
            float inset = s * 0.014f;
            Gdiplus::GraphicsPath innerPath;
            AddRoundedRect(innerPath, pad + inset, pad + inset, bgW - inset * 2.0f, bgW - inset * 2.0f, bgR - inset);
            Gdiplus::Pen hlPen(Gdiplus::Color(65, 255, 255, 255), s * 0.018f);
            g.DrawPath(&hlPen, &innerPath);
        }

        float bx = s * 0.24f;
        float by = s * 0.23f;
        float bw = s * 0.52f;
        float bh = s * 0.59f;
        float br = s * 0.085f;

        {
            Gdiplus::GraphicsPath shadowPath;
            AddRoundedRect(shadowPath, bx, by + s * 0.025f, bw, bh, br);
            Gdiplus::SolidBrush shadowBrush(Gdiplus::Color(45, 15, 23, 42));
            g.FillPath(&shadowBrush, &shadowPath);
        }

        {
            Gdiplus::GraphicsPath boardPath;
            AddRoundedRect(boardPath, bx, by, bw, bh, br);
            Gdiplus::SolidBrush boardBrush(Gdiplus::Color(250, 255, 255, 255));
            g.FillPath(&boardBrush, &boardPath);
        }

        {
            float slotW = s * 0.30f;
            float slotH = s * 0.14f;
            float slotX = (s - slotW) / 2.0f;
            float slotY = s * 0.165f;
            Gdiplus::GraphicsPath slotPath;
            AddRoundedRect(slotPath, slotX, slotY, slotW, slotH, s * 0.06f);
            Gdiplus::SolidBrush slotBrush(bgEnd);
            g.FillPath(&slotBrush, &slotPath);
        }

        {
            float clipW = s * 0.22f;
            float clipH = s * 0.09f;
            float clipX = (s - clipW) / 2.0f;
            float clipY = s * 0.185f;
            Gdiplus::GraphicsPath clipPath;
            AddRoundedRect(clipPath, clipX, clipY, clipW, clipH, s * 0.042f);
            Gdiplus::SolidBrush clipBrush(Gdiplus::Color(255, 255, 255, 255));
            g.FillPath(&clipBrush, &clipPath);
        }

        if (detailed) {
            Gdiplus::SolidBrush lineBrush(Gdiplus::Color(140, bgStart.GetR(), bgStart.GetG(), bgStart.GetB()));
            Gdiplus::GraphicsPath l1;
            AddRoundedRect(l1, s * 0.33f, s * 0.43f, s * 0.34f, s * 0.062f, s * 0.031f);
            g.FillPath(&lineBrush, &l1);
            Gdiplus::GraphicsPath l2;
            AddRoundedRect(l2, s * 0.33f, s * 0.56f, s * 0.23f, s * 0.062f, s * 0.031f);
            g.FillPath(&lineBrush, &l2);
        }

        float dotD = s * 0.33f;
        float dotX = s * 0.615f;
        float dotY = s * 0.615f;
        float ringPad = s * 0.045f;

        {
            Gdiplus::SolidBrush ringBrush(ringColor);
            g.FillEllipse(&ringBrush, dotX - ringPad, dotY - ringPad, dotD + ringPad * 2.0f, dotD + ringPad * 2.0f);
        }

        {
            Gdiplus::RectF dotRect(dotX, dotY, dotD, dotD);
            Gdiplus::LinearGradientBrush dotBrush(dotRect, dotStart, dotEnd, Gdiplus::LinearGradientModeForwardDiagonal);
            g.FillEllipse(&dotBrush, dotRect);
        }

        if (showCheckmark) {
            Gdiplus::Pen checkPen(Gdiplus::Color(255, 255, 255, 255), s * 0.05f);
            checkPen.SetStartCap(Gdiplus::LineCapRound);
            checkPen.SetEndCap(Gdiplus::LineCapRound);
            checkPen.SetLineJoin(Gdiplus::LineJoinRound);
            Gdiplus::PointF pts[3] = {
                Gdiplus::PointF(dotX + dotD * 0.27f, dotY + dotD * 0.52f),
                Gdiplus::PointF(dotX + dotD * 0.44f, dotY + dotD * 0.69f),
                Gdiplus::PointF(dotX + dotD * 0.74f, dotY + dotD * 0.35f)
            };
            g.DrawLines(&checkPen, pts, 3);
        }
    }

    Gdiplus::Bitmap scaled(targetSize, targetSize, PixelFormat32bppARGB);
    {
        Gdiplus::Graphics gs(&scaled);
        gs.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        gs.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        gs.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        gs.SetCompositingQuality(Gdiplus::CompositingQualityHighQuality);
        gs.Clear(Gdiplus::Color(0, 0, 0, 0));
        gs.DrawImage(&master, 0, 0, targetSize, targetSize);
    }

    HICON hIcon = nullptr;
    scaled.GetHICON(&hIcon);
    return hIcon;
}

} // namespace

void GdiplusLifetime::Acquire() {
    if (g_gdiplusRefCount == 0) {
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&g_gdiplusToken, &input, nullptr);
    }
    ++g_gdiplusRefCount;
}

void GdiplusLifetime::Release() {
    if (g_gdiplusRefCount <= 0) return;
    --g_gdiplusRefCount;
    if (g_gdiplusRefCount == 0 && g_gdiplusToken != 0) {
        Gdiplus::GdiplusShutdown(g_gdiplusToken);
        g_gdiplusToken = 0;
    }
}

TrayIconSet::TrayIconSet(HINSTANCE hInst) {
    int sysSm = GetSystemMetrics(SM_CXSMICON);
    int traySize = std::clamp(sysSm > 0 ? sysSm : 16, 16, 64);

    // 仅在渲染 3 个托盘图标的瞬间启动 GDI+，完成后立即关闭释放全部缓冲内存
    GdiplusLifetime::Acquire();
    {
        normalIcon_ = RenderSupersampledIcon(
            traySize,
            Gdiplus::Color(255, 59, 130, 246),
            Gdiplus::Color(255, 29, 78, 216),
            Gdiplus::Color(255, 30, 64, 175),
            Gdiplus::Color(255, 16, 185, 129),
            Gdiplus::Color(255, 5, 150, 105),
            traySize >= 24);

        occupiedIcon_ = RenderSupersampledIcon(
            traySize,
            Gdiplus::Color(255, 245, 158, 11),
            Gdiplus::Color(255, 217, 119, 6),
            Gdiplus::Color(255, 180, 83, 9),
            Gdiplus::Color(255, 254, 243, 199),
            Gdiplus::Color(255, 253, 230, 138),
            false);

        pausedIcon_ = RenderSupersampledIcon(
            traySize,
            Gdiplus::Color(255, 156, 163, 175),
            Gdiplus::Color(255, 75, 85, 99),
            Gdiplus::Color(255, 55, 65, 81),
            Gdiplus::Color(255, 229, 231, 235),
            Gdiplus::Color(255, 209, 213, 219),
            false);
    }
    GdiplusLifetime::Release();

    int bigCx = GetSystemMetrics(SM_CXICON);
    int smCx = GetSystemMetrics(SM_CXSMICON);
    windowIconBig_ = static_cast<HICON>(LoadImageW(
        hInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, bigCx > 0 ? bigCx : 48, bigCx > 0 ? bigCx : 48, LR_DEFAULTCOLOR));
    windowIconSmall_ = static_cast<HICON>(LoadImageW(
        hInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, smCx > 0 ? smCx : 24, smCx > 0 ? smCx : 24, LR_DEFAULTCOLOR));
}

TrayIconSet::~TrayIconSet() {
    if (normalIcon_) DestroyIcon(normalIcon_);
    if (occupiedIcon_) DestroyIcon(occupiedIcon_);
    if (pausedIcon_) DestroyIcon(pausedIcon_);
    if (windowIconBig_) DestroyIcon(windowIconBig_);
    if (windowIconSmall_) DestroyIcon(windowIconSmall_);
}

HICON TrayIconSet::ForState(GuardVisualState state) const {
    switch (state) {
        case GuardVisualState::Occupied:
        case GuardVisualState::TransferGrace:
            return occupiedIcon_;
        case GuardVisualState::Paused:
            return pausedIcon_;
        default:
            return normalIcon_;
    }
}

} // namespace cg
