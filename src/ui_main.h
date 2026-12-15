#pragma once

#include "common.h"
#include "engine.h"
#include "icons.h"
#include <functional>

namespace cg {

class MainWindow {
public:
    MainWindow(HINSTANCE hInst, ClipboardGuardEngine& engine, const TrayIconSet& icons, std::function<void()> onClosedCallback);
    ~MainWindow();

    void ShowOrActivate();
    void CloseIfOpen();
    bool IsOpen() const { return hwnd_ != nullptr && IsWindow(hwnd_) != FALSE; }
    HWND Handle() const { return hwnd_; }

    void NotifySnapshotUpdated();
    void NotifyHistoryChanged();
    void NotifySettingsSynced();

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    enum class HitId {
        None = 0,
        BtnRelease,
        ToggleGuard,
        ToggleUniversal,
        ToggleAutoStart,
        BtnManageRules,
        BtnClearHistory
    };

    int S(int px) const;
    void InitUi(HWND hwnd);
    void DestroyUiResources();
    void RefreshHistoryList();
    void SyncInputsFromSettings();
    void HandleTimeoutsEdited();
    HitId HitTest(POINT pt) const;
    void OnPaint(HDC paintDc);
    void OnMouseMove(POINT pt);
    void OnMouseLeave();
    void OnLButtonDown(POINT pt);
    void OnLButtonUp(POINT pt);

    HINSTANCE hInst_ = nullptr;
    ClipboardGuardEngine& engine_;
    const TrayIconSet& icons_;
    std::function<void()> onClosedCallback_;

    HWND hwnd_ = nullptr;
    UINT dpi_ = 96;
    bool gdiplusAcquired_ = false;
    bool suppressInputEvents_ = false;

    HFONT sectionFont_ = nullptr;
    HFONT labelFont_ = nullptr;
    HFONT valueFont_ = nullptr;
    HFONT smallFont_ = nullptr;

    HWND baseEdit_ = nullptr;
    HWND baseSpin_ = nullptr;
    HWND graceEdit_ = nullptr;
    HWND graceSpin_ = nullptr;
    HWND historyList_ = nullptr;

    RECT statusCard_{};
    RECT settingsCard_{};
    RECT historyCard_{};

    RECT badgeRect_{};
    RECT btnRelease_{};
    RECT toggleGuard_{};
    RECT toggleUniversal_{};
    RECT toggleAutoStart_{};
    RECT btnManageRules_{};
    RECT btnClearHistory_{};
    RECT footerStatusRect_{};
    RECT footerVersionRect_{};

    HitId hoverId_ = HitId::None;
    HitId pressId_ = HitId::None;
    bool trackingMouse_ = false;
};

} // namespace cg
