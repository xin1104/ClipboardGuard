# ClipboardGuard

[中文](./README.md) | English

ClipboardGuard is a lightweight Windows system tray utility that automatically recovers the clipboard when background processes leave it locked and break `Ctrl+C`.

Running cross-device clipboard sync tools (such as Sogou IME, WeType, or Doubao IME) alongside remote desktop software (such as UU Remote, Windows RDP, ToDesk, or Sunlogin) often leads to clipboard lockups. Remote clients commonly use delayed rendering for images or files, while clipboard sync services immediately open and lock the global clipboard on every change to fetch the full payload. When the remote link stalls, disconnects with a stale placeholder, or a sync daemon hangs, the clipboard can stay locked for 30 seconds or indefinitely, blocking copy operations across the entire system.

ClipboardGuard sits quietly in the tray. When a background sync process holds the clipboard lock past the timeout, it releases the lock and silently restarts the background service with its original startup arguments so both features stay usable.

## Features

- **Automatic Unlock & Service Recovery**: Built-in support for Sogou IME, WeType, Doubao IME, Baidu / iFlytek / QQ IME, `rdpclip.exe` (Windows RDP), VM clipboard agents, and popular clipboard/sync utilities. Recovered services are restarted silently using their original command-line arguments.
- **Smart Grace Period for Remote Image Transfers**: Detects active transfer activity from the clipboard owner (such as pulling a large screenshot over remote desktop) and automatically extends the timeout before intervening.
- **Universal Background Guard & Custom Rules**: Handles unknown headless background clipboard listeners in addition to built-in profiles. System processes and foreground apps with visible windows (documents, editors, browsers, remote desktop viewers) are protected by default, and custom auto-unlock or exclude rules can be configured in the UI.
- **Zero-Dependency Native Binary & KB-Level Footprint**: Built in native Win32 C++ with static CRT linking—no .NET or VC++ redistributable required. Only inspects clipboard window ownership and never reads your clipboard contents. Ships as a single ~336 KB executable and idles silently in the tray under 1 MB (~200–500 KB private working set), automatically trimming memory back to KB levels after closing the window.

## Usage

Supports Windows 10 / Windows 11 (x64). Download `ClipboardGuard.exe` and run it directly with no runtime dependencies.

Launch `ClipboardGuard.exe` to open the status and settings window while staying in the system tray. Pass `--silent` to start directly into the tray with no window (used automatically when "Start on boot" is enabled).

From the main window or tray menu, you can:

- Inspect which process currently holds the clipboard lock and release it manually
- Toggle automatic unlocking, universal background guard, and start on boot
- Customize the base timeout (default 3s) and transfer grace limit (default 10s)
- Manage custom process rules and review recent recovery history

Settings and recovery logs are stored under `%LOCALAPPDATA%\ClipboardGuard\`.

## Build from Source

Requires Visual Studio (or Build Tools) with the "Desktop development with C++" workload and the Windows 10 / 11 SDK.

Run the build script from the repository root to produce the standalone single executable at `dist\ClipboardGuard.exe`:

```powershell
.\build.ps1
```

## License

[MIT](./LICENSE)
