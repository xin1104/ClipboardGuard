#include "ui_main.h"
#include "ui_rules.h"
#include "native_utils.h"

#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <cstdio>

namespace cg {

namespace {

constexpr wchar_t kMainWndClass[] = L"ClipboardGuard_MainWindowClass";
constexpr int kIdBaseEdit = 1001;
constexpr int kIdBaseSpin = 1002;
constexpr int kIdGraceEdit = 1003;
constexpr int kIdGraceSpin = 1004;
constexpr int kIdHistoryList = 1005;

void AddRoundedPath(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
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

void DrawModernCard(Gdiplus::Graphics& g, const RECT& rc, float radius) {
    Gdiplus::GraphicsPath p;
    AddRoundedPath(p, static_cast<float>(rc.left) + 0.5f, static_cast<float>(rc.top) + 0.5f,
                   static_cast<float>(rc.right - rc.left) - 1.0f, static_cast<float>(rc.bottom - rc.top) - 1.0f, radius);
    Gdiplus::SolidBrush fill(Gdiplus::Color(255, 255, 255, 255));
    Gdiplus::Pen border(Gdiplus::Color(255, 229, 231, 235), 1.0f);
    g.FillPath(&fill, &p);
    g.DrawPath(&border, &p);
}

void DrawModernToggle(Gdiplus::Graphics& g, const RECT& rc, bool checked, bool hovered) {
    float x = static_cast<float>(rc.left) + 1.0f;
    float y = static_cast<float>(rc.top) + 1.0f;
    float w = static_cast<float>(rc.right - rc.left) - 2.0f;
    float h = static_cast<float>(rc.bottom - rc.top) - 2.0f;

    Gdiplus::Color trackColor = checked
        ? (hovered ? Gdiplus::Color(255, 29, 78, 216) : Gdiplus::Color(255, 37, 99, 235))
        : (hovered ? Gdiplus::Color(255, 156, 163, 175) : Gdiplus::Color(255, 209, 213, 219));

    Gdiplus::GraphicsPath track;
    AddRoundedPath(track, x, y, w, h, h / 2.0f);
    Gdiplus::SolidBrush trackBr(trackColor);
    g.FillPath(&trackBr, &track);

    float pad = std::max(2.5f, h * 0.14f);
    float knobD = h - pad * 2.0f;
    float knobX = checked ? (x + w - pad - knobD) : (x + pad);
    float knobY = y + pad;

    Gdiplus::SolidBrush knobBr(Gdiplus::Color(255, 255, 255, 255));
    g.FillEllipse(&knobBr, knobX, knobY, knobD, knobD);
}

void DrawModernButton(Gdiplus::Graphics& g, HDC hdc, HFONT font, const RECT& rc, const wchar_t* text, bool primary, bool hovered, bool pressed, float radius) {
    Gdiplus::Color fillColor;
    COLORREF textColor;
    bool hasBorder = false;

    if (primary) {
        fillColor = pressed ? Gdiplus::Color(255, 30, 64, 175)
                  : hovered ? Gdiplus::Color(255, 29, 78, 216)
                            : Gdiplus::Color(255, 37, 99, 235);
        textColor = RGB(255, 255, 255);
    } else {
        fillColor = pressed ? Gdiplus::Color(255, 229, 231, 235)
                  : hovered ? Gdiplus::Color(255, 243, 244, 246)
                            : Gdiplus::Color(255, 255, 255, 255);
        textColor = RGB(55, 65, 81);
        hasBorder = true;
    }

    Gdiplus::GraphicsPath p;
    AddRoundedPath(p, static_cast<float>(rc.left) + 0.5f, static_cast<float>(rc.top) + 0.5f,
                   static_cast<float>(rc.right - rc.left) - 1.0f, static_cast<float>(rc.bottom - rc.top) - 1.0f, radius);
    Gdiplus::SolidBrush br(fillColor);
    g.FillPath(&br, &p);
    if (hasBorder) {
        Gdiplus::Pen pen(Gdiplus::Color(255, 209, 213, 219), 1.0f);
        g.DrawPath(&pen, &p);
    }

    HGDIOBJ oldFont = SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, textColor);
    RECT tr = rc;
    DrawTextW(hdc, text, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldFont);
}

void DrawStatusBadge(Gdiplus::Graphics& g, HDC hdc, HFONT font, const RECT& rc, GuardVisualState state) {
    const wchar_t* text = L"正常";
    Gdiplus::Color backColor(255, 236, 253, 245);
    Gdiplus::Color dotColor(255, 16, 185, 129);
    COLORREF textColor = RGB(5, 150, 105);

    switch (state) {
        case GuardVisualState::Occupied:
            text = L"占用中";
            backColor = Gdiplus::Color(255, 255, 251, 235);
            dotColor = Gdiplus::Color(255, 245, 158, 11);
            textColor = RGB(180, 83, 9);
            break;
        case GuardVisualState::TransferGrace:
            text = L"传输宽限中";
            backColor = Gdiplus::Color(255, 239, 246, 255);
            dotColor = Gdiplus::Color(255, 59, 130, 246);
            textColor = RGB(29, 78, 216);
            break;
        case GuardVisualState::Paused:
            text = L"已暂停";
            backColor = Gdiplus::Color(255, 243, 244, 246);
            dotColor = Gdiplus::Color(255, 156, 163, 175);
            textColor = RGB(107, 114, 128);
            break;
        default:
            break;
    }

    float x = static_cast<float>(rc.left) + 0.5f;
    float y = static_cast<float>(rc.top) + 0.5f;
    float w = static_cast<float>(rc.right - rc.left) - 1.0f;
    float h = static_cast<float>(rc.bottom - rc.top) - 1.0f;

    Gdiplus::GraphicsPath p;
    AddRoundedPath(p, x, y, w, h, h / 2.0f);
    Gdiplus::SolidBrush fill(backColor);
    g.FillPath(&fill, &p);

    float dotD = std::max(6.0f, h * 0.28f);
    float dotX = x + h * 0.36f;
    float dotY = y + (h - dotD) / 2.0f;
    Gdiplus::SolidBrush dotBr(dotColor);
    g.FillEllipse(&dotBr, dotX, dotY, dotD, dotD);

    HGDIOBJ oldFont = SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, textColor);
    RECT tr = {static_cast<LONG>(dotX + dotD + h * 0.22f), rc.top, rc.right - 4, rc.bottom};
    DrawTextW(hdc, text, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldFont);
}

} // namespace

MainWindow::MainWindow(HINSTANCE hInst, ClipboardGuardEngine& engine, const TrayIconSet& icons, std::function<void()> onClosedCallback)
    : hInst_(hInst), engine_(engine), icons_(icons), onClosedCallback_(std::move(onClosedCallback)) {}

MainWindow::~MainWindow() {
    CloseIfOpen();
}

int MainWindow::S(int px) const {
    return static_cast<int>(px * dpi_ / 96.0 + 0.5);
}

void MainWindow::ShowOrActivate() {
    if (IsOpen()) {
        if (IsIconic(hwnd_)) {
            ShowWindow(hwnd_, SW_RESTORE);
        } else {
            ShowWindow(hwnd_, SW_SHOW);
        }
        SetForegroundWindow(hwnd_);
        return;
    }

    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = MainWindow::WndProc;
        wc.hInstance = hInst_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kMainWndClass;
        wc.hIcon = icons_.WindowIconBig();
        wc.hIconSm = icons_.WindowIconSmall();
        RegisterClassExW(&wc);
        registered = true;
    }

    if (!gdiplusAcquired_) {
        GdiplusLifetime::Acquire();
        gdiplusAcquired_ = true;
    }

    hwnd_ = CreateWindowExW(
        0,
        kMainWndClass,
        L"剪贴板守护",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 480, 640,
        nullptr, nullptr, hInst_, this);

    if (hwnd_) {
        SendMessageW(hwnd_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icons_.WindowIconBig()));
        SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icons_.WindowIconSmall()));
        ShowWindow(hwnd_, SW_SHOW);
        UpdateWindow(hwnd_);
        SetForegroundWindow(hwnd_);
    } else if (gdiplusAcquired_) {
        GdiplusLifetime::Release();
        gdiplusAcquired_ = false;
    }
}

void MainWindow::CloseIfOpen() {
    if (IsOpen()) {
        DestroyWindow(hwnd_);
    }
    DestroyUiResources();
}

void MainWindow::NotifySnapshotUpdated() {
    if (IsOpen()) {
        InvalidateRect(hwnd_, &statusCard_, FALSE);
        InvalidateRect(hwnd_, &footerStatusRect_, FALSE);
    }
}

void MainWindow::NotifyHistoryChanged() {
    if (IsOpen()) {
        RefreshHistoryList();
        InvalidateRect(hwnd_, &statusCard_, FALSE);
        InvalidateRect(hwnd_, &historyCard_, FALSE);
    }
}

void MainWindow::NotifySettingsSynced() {
    if (IsOpen()) {
        SyncInputsFromSettings();
        InvalidateRect(hwnd_, &settingsCard_, FALSE);
        InvalidateRect(hwnd_, &footerStatusRect_, FALSE);
    }
}

void MainWindow::InitUi(HWND hwnd) {
    hwnd_ = hwnd;
    UINT d = GetDpiForWindow(hwnd);
    dpi_ = d > 0 ? d : 96;

    native::EnableRoundedCorners(hwnd);

    sectionFont_ = CreateFontW(-MulDiv(10, dpi_, 72), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    labelFont_ = CreateFontW(-MulDiv(9, dpi_, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    valueFont_ = CreateFontW(-MulDiv(9, dpi_, 72) - 1, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    smallFont_ = CreateFontW(-MulDiv(8, dpi_, 72) - 1, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");

    int margin = S(16);
    int cardGap = S(12);
    int cardW = S(448);
    int pad = S(16);
    int contentW = cardW - pad * 2;

    // 卡片 1：剪贴板状态
    statusCard_ = {margin, margin, margin + cardW, margin + S(178)};
    badgeRect_ = {statusCard_.right - pad - S(98), statusCard_.top + S(12), statusCard_.right - pad, statusCard_.top + S(38)};
    btnRelease_ = {statusCard_.left + pad, statusCard_.top + S(134), statusCard_.left + pad + S(124), statusCard_.top + S(166)};

    // 卡片 2：守护设置
    settingsCard_ = {margin, statusCard_.bottom + cardGap, margin + cardW, statusCard_.bottom + cardGap + S(238)};
    int toggleW = S(42);
    int toggleH = S(22);
    int rightToggleX = settingsCard_.right - pad - toggleW;

    int row1Y = settingsCard_.top + S(48);
    int row2Y = settingsCard_.top + S(78);
    int row3Y = settingsCard_.top + S(108);
    int row4Y = settingsCard_.top + S(138);
    int row5Y = settingsCard_.top + S(170);
    int row6Y = settingsCard_.top + S(200);

    toggleGuard_ = {rightToggleX, row1Y, rightToggleX + toggleW, row1Y + toggleH};
    toggleUniversal_ = {rightToggleX, row2Y, rightToggleX + toggleW, row2Y + toggleH};
    toggleAutoStart_ = {rightToggleX, row3Y, rightToggleX + toggleW, row3Y + toggleH};
    btnManageRules_ = {settingsCard_.right - pad - S(68), row4Y - S(1), settingsCard_.right - pad, row4Y + S(24)};

    int unitW = S(22);
    int numW = S(68);
    int numH = S(24);
    int numX = settingsCard_.right - pad - unitW - numW - S(4);

    baseEdit_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER | ES_RIGHT,
        numX, row5Y - S(2), numW, numH,
        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdBaseEdit)), hInst_, nullptr);
    SendMessageW(baseEdit_, WM_SETFONT, reinterpret_cast<WPARAM>(labelFont_), TRUE);

    baseSpin_ = CreateWindowExW(
        0, UPDOWN_CLASSW, nullptr,
        WS_CHILD | WS_VISIBLE | UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdBaseSpin)), hInst_, nullptr);
    SendMessageW(baseSpin_, UDM_SETBUDDY, reinterpret_cast<WPARAM>(baseEdit_), 0);
    SendMessageW(baseSpin_, UDM_SETRANGE32, 2, 30);

    graceEdit_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER | ES_RIGHT,
        numX, row6Y - S(2), numW, numH,
        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdGraceEdit)), hInst_, nullptr);
    SendMessageW(graceEdit_, WM_SETFONT, reinterpret_cast<WPARAM>(labelFont_), TRUE);

    graceSpin_ = CreateWindowExW(
        0, UPDOWN_CLASSW, nullptr,
        WS_CHILD | WS_VISIBLE | UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS,
        0, 0, 0, 0,
        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdGraceSpin)), hInst_, nullptr);
    SendMessageW(graceSpin_, UDM_SETBUDDY, reinterpret_cast<WPARAM>(graceEdit_), 0);
    SendMessageW(graceSpin_, UDM_SETRANGE32, 3, 60);

    // 卡片 3：恢复记录
    historyCard_ = {margin, settingsCard_.bottom + cardGap, margin + cardW, settingsCard_.bottom + cardGap + S(162)};
    btnClearHistory_ = {historyCard_.right - pad - S(52), historyCard_.top + S(12), historyCard_.right - pad, historyCard_.top + S(36)};

    historyList_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_NOSORTHEADER,
        historyCard_.left + pad, historyCard_.top + S(44), contentW, S(104),
        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdHistoryList)), hInst_, nullptr);
    SendMessageW(historyList_, WM_SETFONT, reinterpret_cast<WPARAM>(smallFont_), TRUE);
    ListView_SetExtendedListViewStyle(historyList_, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

    LVCOLUMNW col{};
    col.mask = LVCF_TEXT | LVCF_WIDTH;
    col.pszText = const_cast<wchar_t*>(L"时间");
    col.cx = S(108);
    ListView_InsertColumn(historyList_, 0, &col);
    col.pszText = const_cast<wchar_t*>(L"进程");
    col.cx = S(126);
    ListView_InsertColumn(historyList_, 1, &col);
    col.pszText = const_cast<wchar_t*>(L"占用时长");
    col.cx = S(72);
    ListView_InsertColumn(historyList_, 2, &col);
    col.pszText = const_cast<wchar_t*>(L"处理结果");
    col.cx = contentW - S(312);
    ListView_InsertColumn(historyList_, 3, &col);

    // 底部状态栏
    int footerTop = historyCard_.bottom + S(10);
    footerStatusRect_ = {margin + S(2), footerTop, margin + S(364), footerTop + S(20)};
    footerVersionRect_ = {margin + cardW - S(72), footerTop, margin + cardW - S(2), footerTop + S(20)};

    RECT desired = {0, 0, cardW + margin * 2, footerTop + S(28)};
    AdjustWindowRectExForDpi(&desired, GetWindowLongW(hwnd, GWL_STYLE), FALSE, GetWindowLongW(hwnd, GWL_EXSTYLE), dpi_);
    int winW = desired.right - desired.left;
    int winH = desired.bottom - desired.top;

    RECT workArea{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    int x = workArea.left + ((workArea.right - workArea.left) - winW) / 2;
    int y = workArea.top + ((workArea.bottom - workArea.top) - winH) / 2;
    SetWindowPos(hwnd, nullptr, x, y, winW, winH, SWP_NOZORDER);

    SyncInputsFromSettings();
    RefreshHistoryList();
}

void MainWindow::DestroyUiResources() {
    if (sectionFont_) { DeleteObject(sectionFont_); sectionFont_ = nullptr; }
    if (labelFont_) { DeleteObject(labelFont_); labelFont_ = nullptr; }
    if (valueFont_) { DeleteObject(valueFont_); valueFont_ = nullptr; }
    if (smallFont_) { DeleteObject(smallFont_); smallFont_ = nullptr; }

    baseEdit_ = nullptr;
    baseSpin_ = nullptr;
    graceEdit_ = nullptr;
    graceSpin_ = nullptr;
    historyList_ = nullptr;
    hwnd_ = nullptr;
    hoverId_ = HitId::None;
    pressId_ = HitId::None;
    trackingMouse_ = false;

    if (gdiplusAcquired_) {
        GdiplusLifetime::Release();
        gdiplusAcquired_ = false;
    }
}

void MainWindow::SyncInputsFromSettings() {
    if (!baseSpin_ || !graceSpin_) return;
    suppressInputEvents_ = true;
    SendMessageW(baseSpin_, UDM_SETPOS32, 0, std::clamp(engine_.Settings().baseTimeoutSeconds, 2, 30));
    SendMessageW(graceSpin_, UDM_SETPOS32, 0, std::clamp(engine_.Settings().maxGraceSeconds, 3, 60));
    suppressInputEvents_ = false;
}

void MainWindow::HandleTimeoutsEdited() {
    if (suppressInputEvents_ || !baseEdit_ || !graceEdit_) return;
    wchar_t bBuf[16]{};
    wchar_t gBuf[16]{};
    GetWindowTextW(baseEdit_, bBuf, static_cast<int>(std::size(bBuf)));
    GetWindowTextW(graceEdit_, gBuf, static_cast<int>(std::size(gBuf)));
    if (bBuf[0] == L'\0' || gBuf[0] == L'\0') return;

    int baseVal = std::clamp(_wtoi(bBuf), 2, 30);
    int graceVal = std::clamp(_wtoi(gBuf), 3, 60);
    if (graceVal < baseVal) {
        graceVal = baseVal;
        suppressInputEvents_ = true;
        SendMessageW(graceSpin_, UDM_SETPOS32, 0, graceVal);
        suppressInputEvents_ = false;
    }

    if (baseVal != engine_.Settings().baseTimeoutSeconds || graceVal != engine_.Settings().maxGraceSeconds) {
        engine_.UpdateTimeouts(baseVal, graceVal);
        InvalidateRect(hwnd_, &footerStatusRect_, FALSE);
    }
}

void MainWindow::RefreshHistoryList() {
    if (!historyList_) return;
    SendMessageW(historyList_, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(historyList_);

    const auto& hist = engine_.History();
    for (size_t i = 0; i < hist.size(); ++i) {
        LVITEMW item{};
        item.mask = LVIF_TEXT;
        item.iItem = static_cast<int>(i);
        item.pszText = const_cast<wchar_t*>(hist[i].timestamp.c_str());
        int row = ListView_InsertItem(historyList_, &item);
        ListView_SetItemText(historyList_, row, 1, const_cast<wchar_t*>(hist[i].processName.c_str()));

        wchar_t durBuf[32];
        std::swprintf(durBuf, std::size(durBuf), L"%.1f 秒", hist[i].heldSeconds);
        ListView_SetItemText(historyList_, row, 2, durBuf);
        ListView_SetItemText(historyList_, row, 3, const_cast<wchar_t*>(hist[i].result.c_str()));
    }

    SendMessageW(historyList_, WM_SETREDRAW, TRUE, 0);
    ShowWindow(historyList_, hist.empty() ? SW_HIDE : SW_SHOW);
}

MainWindow::HitId MainWindow::HitTest(POINT pt) const {
    if (PtInRect(&btnRelease_, pt)) return HitId::BtnRelease;
    if (PtInRect(&toggleGuard_, pt)) return HitId::ToggleGuard;
    if (PtInRect(&toggleUniversal_, pt)) return HitId::ToggleUniversal;
    if (PtInRect(&toggleAutoStart_, pt)) return HitId::ToggleAutoStart;
    if (PtInRect(&btnManageRules_, pt)) return HitId::BtnManageRules;
    if (PtInRect(&btnClearHistory_, pt)) return HitId::BtnClearHistory;
    return HitId::None;
}

void MainWindow::OnPaint(HDC paintDc) {
    RECT client{};
    GetClientRect(hwnd_, &client);
    int w = client.right - client.left;
    int h = client.bottom - client.top;
    if (w <= 0 || h <= 0) return;

    HDC memDc = CreateCompatibleDC(paintDc);
    HBITMAP memBmp = CreateCompatibleBitmap(paintDc, w, h);
    HGDIOBJ oldBmp = SelectObject(memDc, memBmp);

    {
        Gdiplus::Graphics g(memDc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.Clear(Gdiplus::Color(255, 245, 247, 250));

        float cardRadius = static_cast<float>(S(10));
        float btnRadius = static_cast<float>(S(6));

        DrawModernCard(g, statusCard_, cardRadius);
        DrawModernCard(g, settingsCard_, cardRadius);
        DrawModernCard(g, historyCard_, cardRadius);

        int pad = S(16);
        int contentW = (statusCard_.right - statusCard_.left) - pad * 2;
        int colW = (contentW - S(16)) / 2;

        SetBkMode(memDc, TRANSPARENT);
        HGDIOBJ oldFont = SelectObject(memDc, sectionFont_);
        SetTextColor(memDc, RGB(17, 24, 39));

        RECT stTitle = {statusCard_.left + pad, statusCard_.top + S(14), badgeRect_.left - S(8), statusCard_.top + S(38)};
        DrawTextW(memDc, L"剪贴板状态", -1, &stTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        RECT cfgTitle = {settingsCard_.left + pad, settingsCard_.top + S(14), settingsCard_.right - pad, settingsCard_.top + S(38)};
        DrawTextW(memDc, L"守护设置", -1, &cfgTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        RECT hiTitle = {historyCard_.left + pad, historyCard_.top + S(14), btnClearHistory_.left - S(8), historyCard_.top + S(38)};
        DrawTextW(memDc, L"恢复记录", -1, &hiTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        // 状态徽章
        const auto& snap = engine_.CurrentSnapshot();
        DrawStatusBadge(g, memDc, smallFont_, badgeRect_, snap.state);

        // 四项实时指标
        auto drawMetric = [&](const wchar_t* lbl, const std::wstring& val, int x, int y) {
            SelectObject(memDc, smallFont_);
            SetTextColor(memDc, RGB(107, 114, 128));
            RECT lr = {x, y, x + colW, y + S(16)};
            DrawTextW(memDc, lbl, -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            SelectObject(memDc, valueFont_);
            SetTextColor(memDc, RGB(17, 24, 39));
            RECT vr = {x, y + S(17), x + colW, y + S(38)};
            DrawTextW(memDc, val.c_str(), -1, &vr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        };

        int leftX = statusCard_.left + pad;
        int rightX = leftX + colW + S(16);
        int top1 = statusCard_.top + S(50);
        int top2 = statusCard_.top + S(92);

        wchar_t heldBuf[32];
        std::swprintf(heldBuf, std::size(heldBuf), L"%.1f 秒", snap.heldSeconds);
        std::wstring countStr = std::to_wstring(engine_.Settings().totalRecoveredCount) + L" 次";

        drawMetric(L"占用进程", snap.lockProcessName, leftX, top1);
        drawMetric(L"当前所有者", snap.ownerProcessName, rightX, top1);
        drawMetric(L"占用时长", heldBuf, leftX, top2);
        drawMetric(L"累计恢复", countStr, rightX, top2);

        // 守护设置文字行
        SelectObject(memDc, labelFont_);
        SetTextColor(memDc, RGB(31, 41, 55));
        auto drawSettingLabel = [&](const wchar_t* text, int rowTop) {
            RECT r = {settingsCard_.left + pad, rowTop, settingsCard_.right - pad - S(100), rowTop + S(24)};
            DrawTextW(memDc, text, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        };
        drawSettingLabel(L"自动解锁守护", settingsCard_.top + S(47));
        drawSettingLabel(L"通用后台守护", settingsCard_.top + S(77));
        drawSettingLabel(L"开机自动启动", settingsCard_.top + S(107));
        drawSettingLabel(L"受管进程名单", settingsCard_.top + S(137));
        drawSettingLabel(L"基础超时时间", settingsCard_.top + S(169));
        drawSettingLabel(L"传输宽限上限", settingsCard_.top + S(199));

        SetTextColor(memDc, RGB(107, 114, 128));
        RECT u1 = {settingsCard_.right - pad - S(22), settingsCard_.top + S(169), settingsCard_.right - pad, settingsCard_.top + S(193)};
        RECT u2 = {settingsCard_.right - pad - S(22), settingsCard_.top + S(199), settingsCard_.right - pad, settingsCard_.top + S(223)};
        DrawTextW(memDc, L"秒", -1, &u1, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        DrawTextW(memDc, L"秒", -1, &u2, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        // 开关与按钮
        DrawModernButton(g, memDc, labelFont_, btnRelease_, L"立即释放占用", true,
                         hoverId_ == HitId::BtnRelease, pressId_ == HitId::BtnRelease, btnRadius);
        DrawModernToggle(g, toggleGuard_, engine_.Settings().guardEnabled, hoverId_ == HitId::ToggleGuard);
        DrawModernToggle(g, toggleUniversal_, engine_.Settings().universalBackgroundGuard, hoverId_ == HitId::ToggleUniversal);
        DrawModernToggle(g, toggleAutoStart_, startup_manager::IsAutoStartEnabled(), hoverId_ == HitId::ToggleAutoStart);
        DrawModernButton(g, memDc, smallFont_, btnManageRules_, L"管理", false,
                         hoverId_ == HitId::BtnManageRules, pressId_ == HitId::BtnManageRules, btnRadius);
        DrawModernButton(g, memDc, smallFont_, btnClearHistory_, L"清空", false,
                         hoverId_ == HitId::BtnClearHistory, pressId_ == HitId::BtnClearHistory, btnRadius);

        // 无恢复记录时绘制克制空态框
        if (engine_.History().empty()) {
            RECT emptyBox = {historyCard_.left + pad, historyCard_.top + S(44), historyCard_.right - pad, historyCard_.top + S(148)};
            Gdiplus::GraphicsPath ep;
            AddRoundedPath(ep, static_cast<float>(emptyBox.left) + 0.5f, static_cast<float>(emptyBox.top) + 0.5f,
                           static_cast<float>(emptyBox.right - emptyBox.left) - 1.0f, static_cast<float>(emptyBox.bottom - emptyBox.top) - 1.0f, btnRadius);
            Gdiplus::Pen epPen(Gdiplus::Color(255, 229, 231, 235), 1.0f);
            g.DrawPath(&epPen, &ep);

            SelectObject(memDc, smallFont_);
            SetTextColor(memDc, RGB(156, 163, 175));
            DrawTextW(memDc, L"暂无恢复记录", -1, &emptyBox, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        // 底部状态栏
        SelectObject(memDc, smallFont_);
        SetTextColor(memDc, RGB(107, 114, 128));
        RECT fs = footerStatusRect_;
        DrawTextW(memDc, engine_.LatestStatusMessage().c_str(), -1, &fs, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        SetTextColor(memDc, RGB(156, 163, 175));
        RECT fv = footerVersionRect_;
        DrawTextW(memDc, L"v2.0.0", -1, &fv, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        SelectObject(memDc, oldFont);
    }

    BitBlt(paintDc, 0, 0, w, h, memDc, 0, 0, SRCCOPY);
    SelectObject(memDc, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDc);
}

void MainWindow::OnMouseMove(POINT pt) {
    if (!trackingMouse_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
        TrackMouseEvent(&tme);
        trackingMouse_ = true;
    }

    HitId next = HitTest(pt);
    if (next != hoverId_) {
        hoverId_ = next;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void MainWindow::OnMouseLeave() {
    trackingMouse_ = false;
    if (hoverId_ != HitId::None || pressId_ != HitId::None) {
        hoverId_ = HitId::None;
        pressId_ = HitId::None;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void MainWindow::OnLButtonDown(POINT pt) {
    HitId hit = HitTest(pt);
    if (hit != HitId::None) {
        pressId_ = hit;
        SetCapture(hwnd_);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void MainWindow::OnLButtonUp(POINT pt) {
    if (pressId_ == HitId::None) return;
    HitId pressed = pressId_;
    pressId_ = HitId::None;
    ReleaseCapture();
    InvalidateRect(hwnd_, nullptr, FALSE);

    if (HitTest(pt) != pressed) return;

    switch (pressed) {
        case HitId::BtnRelease:
            engine_.TryManualRelease(hwnd_);
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        case HitId::ToggleGuard:
            engine_.SetGuardEnabled(!engine_.Settings().guardEnabled);
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        case HitId::ToggleUniversal:
            engine_.SetUniversalGuardEnabled(!engine_.Settings().universalBackgroundGuard);
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        case HitId::ToggleAutoStart: {
            bool target = !startup_manager::IsAutoStartEnabled();
            startup_manager::SetAutoStart(target);
            InvalidateRect(hwnd_, &settingsCard_, FALSE);
            break;
        }
        case HitId::BtnManageRules:
            ShowProcessRulesDialog(hInst_, hwnd_, engine_, icons_);
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        case HitId::BtnClearHistory:
            engine_.ClearHistory();
            RefreshHistoryList();
            InvalidateRect(hwnd_, &historyCard_, FALSE);
            InvalidateRect(hwnd_, &footerStatusRect_, FALSE);
            break;
        default:
            break;
    }
}

LRESULT CALLBACK MainWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg) {
        case WM_NCCREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
        case WM_CREATE:
            if (self) self->InitUi(hwnd);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            if (self) self->OnPaint(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE:
            if (self) {
                POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
                self->OnMouseMove(pt);
            }
            return 0;
        case WM_MOUSELEAVE:
            if (self) self->OnMouseLeave();
            return 0;
        case WM_LBUTTONDOWN:
            if (self) {
                POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
                self->OnLButtonDown(pt);
            }
            return 0;
        case WM_LBUTTONUP:
            if (self) {
                POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
                self->OnLButtonUp(pt);
            }
            return 0;
        case WM_SETCURSOR:
            if (self && LOWORD(lParam) == HTCLIENT && self->hoverId_ != HitId::None) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            break;
        case WM_COMMAND:
            if (self && HIWORD(wParam) == EN_CHANGE &&
                (LOWORD(wParam) == kIdBaseEdit || LOWORD(wParam) == kIdGraceEdit)) {
                self->HandleTimeoutsEdited();
            }
            return 0;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (self) {
                self->DestroyUiResources();
                if (self->onClosedCallback_) {
                    self->onClosedCallback_();
                }
            }
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace cg
