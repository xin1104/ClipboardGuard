#include "common.h"
#include "engine.h"
#include "icons.h"
#include "native_utils.h"
#include "settings.h"
#include "ui_main.h"

#include <commctrl.h>
#include <shellapi.h>
#include <memory>

namespace {

constexpr wchar_t kMutexName[] = L"Local\\ClipboardGuard_SingleInstance_Mutex";
constexpr wchar_t kWakeEventName[] = L"Local\\ClipboardGuard_WakeUp_Event";
constexpr wchar_t kTrayHostClass[] = L"ClipboardGuard_TrayHostClass";

constexpr UINT kWmTrayIcon = WM_APP + 1;
constexpr UINT kWmShowMain = WM_APP + 2;

constexpr UINT_PTR kTimerPollId = 1;
constexpr UINT_PTR kTimerTrimMemId = 2;

constexpr UINT kTrayIconId = 1;

constexpr UINT kCmdOpen = 3001;
constexpr UINT kCmdRelease = 3002;
constexpr UINT kCmdToggleGuard = 3003;
constexpr UINT kCmdToggleUniversal = 3004;
constexpr UINT kCmdToggleAutoStart = 3005;
constexpr UINT kCmdExit = 3006;

const wchar_t* TooltipForState(cg::GuardVisualState state) {
    switch (state) {
        case cg::GuardVisualState::Occupied:
            return L"剪贴板守护 - 检测到占用";
        case cg::GuardVisualState::TransferGrace:
            return L"剪贴板守护 - 传输宽限中";
        case cg::GuardVisualState::Paused:
            return L"剪贴板守护 - 已暂停";
        default:
            return L"剪贴板守护 - 运行中";
    }
}

struct AppHost {
    HINSTANCE hInst = nullptr;
    HWND trayHwnd = nullptr;
    UINT msgTaskbarCreated = 0;
    NOTIFYICONDATAW nid{};
    cg::GuardVisualState lastTrayState = cg::GuardVisualState::Normal;

    std::unique_ptr<cg::TrayIconSet> icons;
    std::unique_ptr<cg::ClipboardGuardEngine> engine;
    std::unique_ptr<cg::MainWindow> mainWindow;

    void AddTrayIcon() {
        nid = {};
        nid.cbSize = sizeof(nid);
        nid.hWnd = trayHwnd;
        nid.uID = kTrayIconId;
        nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        nid.uCallbackMessage = kWmTrayIcon;
        lastTrayState = engine->CurrentSnapshot().state;
        nid.hIcon = icons->ForState(lastTrayState);
        wcscpy_s(nid.szTip, TooltipForState(lastTrayState));
        Shell_NotifyIconW(NIM_ADD, &nid);
    }

    void UpdateTrayIcon(cg::GuardVisualState state) {
        if (state == lastTrayState) return;
        lastTrayState = state;
        nid.uFlags = NIF_ICON | NIF_TIP;
        nid.hIcon = icons->ForState(state);
        wcscpy_s(nid.szTip, TooltipForState(state));
        Shell_NotifyIconW(NIM_MODIFY, &nid);
    }

    void RemoveTrayIcon() {
        Shell_NotifyIconW(NIM_DELETE, &nid);
    }

    void ScheduleMemoryTrim(UINT delayMs) {
        SetTimer(trayHwnd, kTimerTrimMemId, delayMs, nullptr);
    }

    void ShowTrayContextMenu() {
        HMENU menu = CreatePopupMenu();
        if (!menu) return;

        AppendMenuW(menu, MF_STRING, kCmdOpen, L"打开主界面");
        SetMenuDefaultItem(menu, kCmdOpen, FALSE);
        AppendMenuW(menu, MF_STRING, kCmdRelease, L"立即释放占用");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING | (engine->Settings().guardEnabled ? MF_CHECKED : MF_UNCHECKED), kCmdToggleGuard, L"自动解锁守护");
        AppendMenuW(menu, MF_STRING | (engine->Settings().universalBackgroundGuard ? MF_CHECKED : MF_UNCHECKED), kCmdToggleUniversal, L"通用后台守护");
        AppendMenuW(menu, MF_STRING | (cg::startup_manager::IsAutoStartEnabled() ? MF_CHECKED : MF_UNCHECKED), kCmdToggleAutoStart, L"开机自动启动");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, kCmdExit, L"退出");

        POINT pt{};
        GetCursorPos(&pt);
        SetForegroundWindow(trayHwnd);
        UINT cmd = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, trayHwnd, nullptr);
        PostMessageW(trayHwnd, WM_NULL, 0, 0);
        DestroyMenu(menu);

        switch (cmd) {
            case kCmdOpen:
                mainWindow->ShowOrActivate();
                break;
            case kCmdRelease:
                engine->TryManualRelease(mainWindow->Handle());
                break;
            case kCmdToggleGuard:
                engine->SetGuardEnabled(!engine->Settings().guardEnabled);
                mainWindow->NotifySettingsSynced();
                break;
            case kCmdToggleUniversal:
                engine->SetUniversalGuardEnabled(!engine->Settings().universalBackgroundGuard);
                mainWindow->NotifySettingsSynced();
                break;
            case kCmdToggleAutoStart:
                cg::startup_manager::SetAutoStart(!cg::startup_manager::IsAutoStartEnabled());
                mainWindow->NotifySettingsSynced();
                break;
            case kCmdExit:
                mainWindow->CloseIfOpen();
                RemoveTrayIcon();
                PostQuitMessage(0);
                break;
            default:
                break;
        }
    }
};

VOID CALLBACK WakeWaitCallback(PVOID param, BOOLEAN) {
    HWND trayHwnd = static_cast<HWND>(param);
    if (trayHwnd && IsWindow(trayHwnd)) {
        PostMessageW(trayHwnd, kWmShowMain, 0, 0);
    }
}

LRESULT CALLBACK TrayHostWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* app = reinterpret_cast<AppHost*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    if (app && app->msgTaskbarCreated != 0 && msg == app->msgTaskbarCreated) {
        app->AddTrayIcon();
        return 0;
    }

    switch (msg) {
        case WM_NCCREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
        case WM_TIMER:
            if (!app) return 0;
            if (wParam == kTimerPollId) {
                app->engine->PollOnce();
            } else if (wParam == kTimerTrimMemId) {
                KillTimer(hwnd, kTimerTrimMemId);
                if (!app->mainWindow->IsOpen()) {
                    cg::native::TrimProcessWorkingSet();
                }
            }
            return 0;
        case kWmShowMain:
            if (app) app->mainWindow->ShowOrActivate();
            return 0;
        case kWmTrayIcon:
            if (!app) return 0;
            if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK) {
                app->mainWindow->ShowOrActivate();
            } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
                app->ShowTrayContextMenu();
            }
            return 0;
        case WM_QUERYENDSESSION:
            return TRUE;
        case WM_ENDSESSION:
            if (wParam && app) {
                app->RemoveTrayIcon();
            }
            return 0;
        case WM_DESTROY:
            if (app) app->RemoveTrayIcon();
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool HasSilentFlag() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool silent = false;
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            if (_wcsicmp(argv[i], L"--silent") == 0 ||
                _wcsicmp(argv[i], L"--minimized") == 0 ||
                _wcsicmp(argv[i], L"-silent") == 0) {
                silent = true;
                break;
            }
        }
        LocalFree(argv);
    }
    return silent;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    const bool startSilent = HasSilentFlag();

    HANDLE hMutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (!startSilent) {
            HANDLE hExistingWake = OpenEventW(EVENT_MODIFY_STATE, FALSE, kWakeEventName);
            if (hExistingWake) {
                SetEvent(hExistingWake);
                CloseHandle(hExistingWake);
            }
        }
        CloseHandle(hMutex);
        return 0;
    }

    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_UPDOWN_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    HANDLE hWakeEvent = CreateEventW(nullptr, FALSE, FALSE, kWakeEventName);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = TrayHostWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kTrayHostClass;
    RegisterClassExW(&wc);

    AppHost app;
    app.hInst = hInst;
    app.msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    bool isFirstRun = false;
    cg::GuardSettings settings = cg::settings_store::LoadSettings(isFirstRun);
    if (isFirstRun) {
        cg::startup_manager::SetAutoStart(true);
    }
    auto history = cg::settings_store::LoadHistory();

    app.icons = std::make_unique<cg::TrayIconSet>(hInst);
    app.engine = std::make_unique<cg::ClipboardGuardEngine>(std::move(settings), std::move(history));
    app.mainWindow = std::make_unique<cg::MainWindow>(hInst, *app.engine, *app.icons, [&app]() {
        // 窗口销毁退回托盘后延时修剪物理工作集，内存立即回落至 KB 级
        app.ScheduleMemoryTrim(150);
    });

    app.engine->onSnapshotUpdated = [&app](const cg::ClipboardSnapshot& snap) {
        app.UpdateTrayIcon(snap.state);
        app.mainWindow->NotifySnapshotUpdated();
    };
    app.engine->onHistoryChanged = [&app]() {
        app.mainWindow->NotifyHistoryChanged();
    };
    app.engine->onStatusChanged = [&app](const std::wstring&) {
        app.mainWindow->NotifySnapshotUpdated();
    };

    app.trayHwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kTrayHostClass,
        L"",
        WS_POPUP,
        0, 0, 0, 0,
        nullptr, nullptr, hInst, &app);

    if (!app.trayHwnd) {
        if (hWakeEvent) CloseHandle(hWakeEvent);
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }

    app.AddTrayIcon();
    app.engine->PollOnce();
    SetTimer(app.trayHwnd, kTimerPollId, 500, nullptr);

    HANDLE hWakeReg = nullptr;
    if (hWakeEvent) {
        RegisterWaitForSingleObject(&hWakeReg, hWakeEvent, WakeWaitCallback, app.trayHwnd, INFINITE, WT_EXECUTEDEFAULT);
    }

    if (!startSilent) {
        app.mainWindow->ShowOrActivate();
    } else {
        // 静默驻留托盘启动完成后立即回收初始化冷页
        app.ScheduleMemoryTrim(500);
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    KillTimer(app.trayHwnd, kTimerPollId);
    KillTimer(app.trayHwnd, kTimerTrimMemId);

    if (hWakeReg) {
        UnregisterWaitEx(hWakeReg, INVALID_HANDLE_VALUE);
    }
    if (hWakeEvent) CloseHandle(hWakeEvent);
    if (hMutex) CloseHandle(hMutex);

    return 0;
}
