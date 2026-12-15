#include "ui_rules.h"
#include "classifier.h"
#include "native_utils.h"

#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>

namespace cg {

namespace {

constexpr wchar_t kRulesWndClass[] = L"ClipboardGuard_RulesDialogClass";
constexpr int kIdComboProc = 2001;
constexpr int kIdComboKind = 2002;
constexpr int kIdRulesList = 2003;

enum class RulesHitId {
    None = 0,
    BtnAdd,
    BtnRemove,
    BtnDone
};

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

void DrawButton(Gdiplus::Graphics& g, HDC hdc, HFONT font, const RECT& rc, const wchar_t* text, bool primary, bool hovered, bool pressed, float radius) {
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

    Gdiplus::GraphicsPath path;
    AddRoundedPath(path, static_cast<float>(rc.left) + 0.5f, static_cast<float>(rc.top) + 0.5f,
                   static_cast<float>(rc.right - rc.left) - 1.0f, static_cast<float>(rc.bottom - rc.top) - 1.0f, radius);
    Gdiplus::SolidBrush br(fillColor);
    g.FillPath(&br, &path);
    if (hasBorder) {
        Gdiplus::Pen pen(Gdiplus::Color(255, 209, 213, 219), 1.0f);
        g.DrawPath(&pen, &path);
    }

    HGDIOBJ oldFont = SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, textColor);
    RECT textRc = rc;
    DrawTextW(hdc, text, -1, &textRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldFont);
}

class RulesDialogState {
public:
    RulesDialogState(ClipboardGuardEngine& engine, HWND owner)
        : engine_(engine), owner_(owner), workingRules_(engine.Settings().customRules) {}

    ~RulesDialogState() {
        if (sectionFont_) DeleteObject(sectionFont_);
        if (labelFont_) DeleteObject(labelFont_);
        if (smallFont_) DeleteObject(smallFont_);
    }

    int S(int px) const {
        return static_cast<int>(px * dpi_ / 96.0 + 0.5);
    }

    void Init(HWND hwnd, HINSTANCE hInst) {
        hwnd_ = hwnd;
        UINT d = GetDpiForWindow(hwnd);
        dpi_ = d > 0 ? d : 96;

        native::EnableRoundedCorners(hwnd);

        sectionFont_ = CreateFontW(-MulDiv(10, dpi_, 72), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        labelFont_ = CreateFontW(-MulDiv(9, dpi_, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        smallFont_ = CreateFontW(-MulDiv(8, dpi_, 72) - 1, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");

        int margin = S(16);
        int cardGap = S(12);
        int cardW = S(432);
        int pad = S(16);
        int contentW = cardW - pad * 2;

        builtInCard_ = {margin, margin, margin + cardW, margin + S(122)};
        customCard_ = {margin, builtInCard_.bottom + cardGap, margin + cardW, builtInCard_.bottom + cardGap + S(270)};

        int inputY = customCard_.top + S(46);
        int addW = S(60);
        int kindW = S(96);
        int gap = S(8);
        int procW = contentW - kindW - addW - gap * 2;

        comboProc_ = CreateWindowExW(
            0, WC_COMBOBOXW, L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWN | CBS_AUTOHSCROLL,
            customCard_.left + pad, inputY, procW, S(220),
            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdComboProc)), hInst, nullptr);
        SendMessageW(comboProc_, WM_SETFONT, reinterpret_cast<WPARAM>(labelFont_), TRUE);
        PopulateRunningProcesses();

        comboKind_ = CreateWindowExW(
            0, WC_COMBOBOXW, L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST,
            customCard_.left + pad + procW + gap, inputY, kindW, S(120),
            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdComboKind)), hInst, nullptr);
        SendMessageW(comboKind_, WM_SETFONT, reinterpret_cast<WPARAM>(labelFont_), TRUE);
        SendMessageW(comboKind_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"自动解锁"));
        SendMessageW(comboKind_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"排除保护"));
        SendMessageW(comboKind_, CB_SETCURSEL, 0, 0);

        btnAdd_ = {
            customCard_.left + pad + procW + gap + kindW + gap,
            inputY - S(1),
            customCard_.right - pad,
            inputY + S(25)
        };

        int listTop = customCard_.top + S(84);
        int listH = S(132);
        listHwnd_ = CreateWindowExW(
            WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
            customCard_.left + pad, listTop, contentW, listH,
            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdRulesList)), hInst, nullptr);
        SendMessageW(listHwnd_, WM_SETFONT, reinterpret_cast<WPARAM>(smallFont_), TRUE);
        ListView_SetExtendedListViewStyle(listHwnd_, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

        LVCOLUMNW col{};
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.pszText = const_cast<wchar_t*>(L"进程名称");
        col.cx = contentW - S(122);
        ListView_InsertColumn(listHwnd_, 0, &col);
        col.pszText = const_cast<wchar_t*>(L"处理策略");
        col.cx = S(116);
        ListView_InsertColumn(listHwnd_, 1, &col);

        int rmTop = customCard_.top + S(226);
        btnRemove_ = {customCard_.left + pad, rmTop, customCard_.left + pad + S(86), rmTop + S(28)};
        hintRect_ = {btnRemove_.right + S(10), rmTop + S(3), customCard_.right - pad, rmTop + S(26)};

        int doneTop = customCard_.bottom + S(12);
        btnDone_ = {margin + cardW - S(84), doneTop, margin + cardW, doneTop + S(30)};

        RECT desired = {0, 0, cardW + margin * 2, btnDone_.bottom + margin};
        AdjustWindowRectExForDpi(&desired, GetWindowLongW(hwnd, GWL_STYLE), FALSE, GetWindowLongW(hwnd, GWL_EXSTYLE), dpi_);
        int winW = desired.right - desired.left;
        int winH = desired.bottom - desired.top;

        RECT ownerRc{};
        GetWindowRect(owner_, &ownerRc);
        int x = ownerRc.left + ((ownerRc.right - ownerRc.left) - winW) / 2;
        int y = ownerRc.top + ((ownerRc.bottom - ownerRc.top) - winH) / 2;
        SetWindowPos(hwnd, nullptr, x, y, winW, winH, SWP_NOZORDER);

        RefreshRulesList();
    }

    void PopulateRunningProcesses() {
        auto procs = native::EnumerateCurrentSessionProcesses();
        for (const auto& name : procs) {
            if (!classifier::IsSystemCritical(name)) {
                SendMessageW(comboProc_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
            }
        }
    }

    void RefreshRulesList() {
        ListView_DeleteAllItems(listHwnd_);
        auto sorted = workingRules_;
        std::sort(sorted.begin(), sorted.end(), [](const ProcessRuleItem& a, const ProcessRuleItem& b) {
            return _wcsicmp(a.processName.c_str(), b.processName.c_str()) < 0;
        });

        for (size_t i = 0; i < sorted.size(); ++i) {
            LVITEMW item{};
            item.mask = LVIF_TEXT;
            item.iItem = static_cast<int>(i);
            item.pszText = const_cast<wchar_t*>(sorted[i].processName.c_str());
            int row = ListView_InsertItem(listHwnd_, &item);
            const wchar_t* kindStr = sorted[i].kind == CustomRuleKind::Exclude ? L"排除保护" : L"自动解锁";
            ListView_SetItemText(listHwnd_, row, 1, const_cast<wchar_t*>(kindStr));
        }
    }

    void OnAdd() {
        wchar_t buf[260]{};
        GetWindowTextW(comboProc_, buf, static_cast<int>(std::size(buf)));
        std::wstring norm = GuardSettings::NormalizeProcessName(buf);
        if (norm.empty()) {
            hintText_ = L"请输入进程名称";
            InvalidateRect(hwnd_, &hintRect_, FALSE);
            return;
        }
        if (classifier::IsSystemCritical(norm)) {
            hintText_ = L"系统核心进程不可修改规则";
            InvalidateRect(hwnd_, &hintRect_, FALSE);
            return;
        }

        int sel = static_cast<int>(SendMessageW(comboKind_, CB_GETCURSEL, 0, 0));
        CustomRuleKind kind = (sel == 1) ? CustomRuleKind::Exclude : CustomRuleKind::AutoRecover;
        std::wstring base = StripExeExtension(norm);

        std::erase_if(workingRules_, [&](const ProcessRuleItem& r) {
            return EqualsIgnoreCase(StripExeExtension(r.processName), base);
        });
        workingRules_.push_back(ProcessRuleItem{norm, kind});

        engine_.UpdateCustomRules(workingRules_);
        SetWindowTextW(comboProc_, L"");
        hintText_ = L"已添加 " + norm;
        RefreshRulesList();
        InvalidateRect(hwnd_, &hintRect_, FALSE);
    }

    void OnRemove() {
        int sel = ListView_GetNextItem(listHwnd_, -1, LVNI_SELECTED);
        if (sel < 0) {
            hintText_ = L"请先选择要移除的规则";
            InvalidateRect(hwnd_, &hintRect_, FALSE);
            return;
        }

        wchar_t buf[260]{};
        ListView_GetItemText(listHwnd_, sel, 0, buf, static_cast<int>(std::size(buf)));
        std::wstring target(buf);
        std::wstring base = StripExeExtension(target);

        std::erase_if(workingRules_, [&](const ProcessRuleItem& r) {
            return EqualsIgnoreCase(StripExeExtension(r.processName), base);
        });

        engine_.UpdateCustomRules(workingRules_);
        hintText_ = L"已移除 " + target;
        RefreshRulesList();
        InvalidateRect(hwnd_, &hintRect_, FALSE);
    }

    RulesHitId HitTest(POINT pt) const {
        if (PtInRect(&btnAdd_, pt)) return RulesHitId::BtnAdd;
        if (PtInRect(&btnRemove_, pt)) return RulesHitId::BtnRemove;
        if (PtInRect(&btnDone_, pt)) return RulesHitId::BtnDone;
        return RulesHitId::None;
    }

    void OnPaint(HDC paintDc) {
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

            auto drawCard = [&](const RECT& rc) {
                Gdiplus::GraphicsPath p;
                AddRoundedPath(p, static_cast<float>(rc.left) + 0.5f, static_cast<float>(rc.top) + 0.5f,
                               static_cast<float>(rc.right - rc.left) - 1.0f, static_cast<float>(rc.bottom - rc.top) - 1.0f, static_cast<float>(S(10)));
                Gdiplus::SolidBrush fill(Gdiplus::Color(255, 255, 255, 255));
                Gdiplus::Pen border(Gdiplus::Color(255, 229, 231, 235), 1.0f);
                g.FillPath(&fill, &p);
                g.DrawPath(&border, &p);
            };

            drawCard(builtInCard_);
            drawCard(customCard_);

            int pad = S(16);
            SetBkMode(memDc, TRANSPARENT);

            // 卡片 1 标题与内置列表
            HGDIOBJ oldFont = SelectObject(memDc, sectionFont_);
            SetTextColor(memDc, RGB(17, 24, 39));
            RECT t1 = {builtInCard_.left + pad, builtInCard_.top + S(14), builtInCard_.right - pad, builtInCard_.top + S(38)};
            DrawTextW(memDc, L"内置已适配范围", -1, &t1, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            RECT t2 = {customCard_.left + pad, customCard_.top + S(14), customCard_.right - pad, customCard_.top + S(38)};
            DrawTextW(memDc, L"自定义规则", -1, &t2, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            SelectObject(memDc, smallFont_);
            SetTextColor(memDc, RGB(55, 65, 81));
            const auto& groups = classifier::BuiltInSupportedGroups();
            int contentW = (builtInCard_.right - builtInCard_.left) - pad * 2;
            int colW = (contentW - S(12)) / 2;
            for (size_t i = 0; i < groups.size(); ++i) {
                int col = static_cast<int>(i % 2);
                int row = static_cast<int>(i / 2);
                int gx = builtInCard_.left + pad + col * (colW + S(12));
                int gy = builtInCard_.top + S(46) + row * S(22);
                RECT gr = {gx, gy, gx + colW, gy + S(20)};
                std::wstring txt = L"· " + groups[i];
                DrawTextW(memDc, txt.c_str(), -1, &gr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }

            if (!hintText_.empty()) {
                SetTextColor(memDc, RGB(107, 114, 128));
                RECT hr = hintRect_;
                DrawTextW(memDc, hintText_.c_str(), -1, &hr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }

            SelectObject(memDc, oldFont);

            DrawButton(g, memDc, labelFont_, btnAdd_, L"添加", true, hoverId_ == RulesHitId::BtnAdd, pressId_ == RulesHitId::BtnAdd, static_cast<float>(S(6)));
            DrawButton(g, memDc, smallFont_, btnRemove_, L"移除选中", false, hoverId_ == RulesHitId::BtnRemove, pressId_ == RulesHitId::BtnRemove, static_cast<float>(S(6)));
            DrawButton(g, memDc, labelFont_, btnDone_, L"完成", true, hoverId_ == RulesHitId::BtnDone, pressId_ == RulesHitId::BtnDone, static_cast<float>(S(6)));
        }

        BitBlt(paintDc, 0, 0, w, h, memDc, 0, 0, SRCCOPY);
        SelectObject(memDc, oldBmp);
        DeleteObject(memBmp);
        DeleteDC(memDc);
    }

    void OnMouseMove(POINT pt) {
        if (!trackingMouse_) {
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
            TrackMouseEvent(&tme);
            trackingMouse_ = true;
        }
        RulesHitId next = HitTest(pt);
        if (next != hoverId_) {
            hoverId_ = next;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void OnMouseLeave() {
        trackingMouse_ = false;
        if (hoverId_ != RulesHitId::None || pressId_ != RulesHitId::None) {
            hoverId_ = RulesHitId::None;
            pressId_ = RulesHitId::None;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void OnLButtonDown(POINT pt) {
        RulesHitId hit = HitTest(pt);
        if (hit != RulesHitId::None) {
            pressId_ = hit;
            SetCapture(hwnd_);
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void OnLButtonUp(POINT pt) {
        if (pressId_ != RulesHitId::None) {
            RulesHitId pressed = pressId_;
            pressId_ = RulesHitId::None;
            ReleaseCapture();
            InvalidateRect(hwnd_, nullptr, FALSE);

            if (HitTest(pt) == pressed) {
                if (pressed == RulesHitId::BtnAdd) OnAdd();
                else if (pressed == RulesHitId::BtnRemove) OnRemove();
                else if (pressed == RulesHitId::BtnDone) PostMessageW(hwnd_, WM_CLOSE, 0, 0);
            }
        }
    }

    bool IsHoveringInteractive() const {
        return hoverId_ != RulesHitId::None;
    }

    bool done = false;

private:
    ClipboardGuardEngine& engine_;
    HWND owner_ = nullptr;
    HWND hwnd_ = nullptr;
    UINT dpi_ = 96;

    std::vector<ProcessRuleItem> workingRules_;
    std::wstring hintText_;

    HFONT sectionFont_ = nullptr;
    HFONT labelFont_ = nullptr;
    HFONT smallFont_ = nullptr;

    HWND comboProc_ = nullptr;
    HWND comboKind_ = nullptr;
    HWND listHwnd_ = nullptr;

    RECT builtInCard_{};
    RECT customCard_{};
    RECT btnAdd_{};
    RECT btnRemove_{};
    RECT btnDone_{};
    RECT hintRect_{};

    RulesHitId hoverId_ = RulesHitId::None;
    RulesHitId pressId_ = RulesHitId::None;
    bool trackingMouse_ = false;
};

LRESULT CALLBACK RulesDialogProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<RulesDialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg) {
        case WM_NCCREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
        case WM_CREATE:
            if (state) {
                auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
                state->Init(hwnd, cs->hInstance);
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            if (state) state->OnPaint(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE:
            if (state) {
                POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
                state->OnMouseMove(pt);
            }
            return 0;
        case WM_MOUSELEAVE:
            if (state) state->OnMouseLeave();
            return 0;
        case WM_LBUTTONDOWN:
            if (state) {
                POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
                state->OnLButtonDown(pt);
            }
            return 0;
        case WM_LBUTTONUP:
            if (state) {
                POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
                state->OnLButtonUp(pt);
            }
            return 0;
        case WM_SETCURSOR:
            if (state && LOWORD(lParam) == HTCLIENT && state->IsHoveringInteractive()) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            break;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                PostMessageW(hwnd, WM_CLOSE, 0, 0);
                return 0;
            }
            break;
        case WM_CLOSE:
            if (state) state->done = true;
            DestroyWindow(hwnd);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

void ShowProcessRulesDialog(HINSTANCE hInst, HWND ownerHwnd, ClipboardGuardEngine& engine, const TrayIconSet& icons) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = RulesDialogProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kRulesWndClass;
        wc.hIcon = icons.WindowIconBig();
        wc.hIconSm = icons.WindowIconSmall();
        RegisterClassExW(&wc);
        registered = true;
    }

    RulesDialogState state(engine, ownerHwnd);
    EnableWindow(ownerHwnd, FALSE);

    HWND dlg = CreateWindowExW(
        WS_EX_DLGMODALFRAME,
        kRulesWndClass,
        L"进程规则管理",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 464, 480,
        ownerHwnd, nullptr, hInst, &state);

    if (dlg) {
        SendMessageW(dlg, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icons.WindowIconBig()));
        SendMessageW(dlg, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icons.WindowIconSmall()));
        ShowWindow(dlg, SW_SHOW);
        UpdateWindow(dlg);

        MSG msg{};
        while (!state.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (!IsDialogMessageW(dlg, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }

    EnableWindow(ownerHwnd, TRUE);
    SetForegroundWindow(ownerHwnd);
}

} // namespace cg
