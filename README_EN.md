# ClipboardGuard

[中文](./README.md) | English

ClipboardGuard is a lightweight Windows system tray utility that automatically recovers the clipboard when background processes leave it locked and break `Ctrl+C`.

Running cross-device clipboard sync tools (such as Sogou IME, WeType, or Doubao IME) alongside remote desktop software (such as UU Remote, Windows RDP, ToDesk, or Sunlogin) often leads to clipboard lockups. Remote clients commonly use delayed rendering for images or files, while clipboard sync services immediately open and lock the global clipboard on every change to fetch the full payload. When the remote link stalls, disconnects with a stale placeholder, or a sync daemon hangs, the clipboard can stay locked for 30 seconds or indefinitely, blocking copy operations across the entire system.

ClipboardGuard sits quietly in the tray. When a background sync process holds the clipboard lock past the timeout, it releases the lock and silently restarts the background service with its original startup arguments so both features stay usable.

## Features

- **Automatic Unlock & Service Recovery**: Built-in support for Sogou IME, WeType, Doubao IME, Baidu / iFlytek / QQ IME, `rdpclip.exe` (Windows RDP), VM clipboard agents, and popular clipboard/sync utilities. Recovered services are restarted silently using their original command-line arguments.
- **Smart Grace Period for Remote Image Transfers**: Detects active transfer activity from the clipboard owner (such as pulling a large screenshot over remote desktop) and automatically extends the timeout before intervening.
- **Universal Background Guard & Custom Rules**: Handles unknown headless background clipboard listeners in addition to built-in profiles. System processes and foreground apps with visible windows (documents, editors, browsers, remote desktop viewers) are protected by default, and custom auto-unlock or exclude rules can be configured in the UI.
- **Privacy-Friendly & Lightweight**: Inspects clipboard lock ownership only and never reads or modifies your clipboard contents. Publishes to a ~340 KB single executable and uses ~11–14 MB of private memory while idling silently in the tray.

## Usage

Requires Windows 10 / Windows 11 (x64).

Launch `ClipboardGuard.exe` to open the status and settings window while staying in the system tray. Pass `--silent` to start directly into the tray with no window (used automatically when "Start on boot" is enabled).

From the main window or tray menu, you can:

- Inspect which process currently holds the clipboard lock and release it manually
- Toggle automatic unlocking, universal background guard, and start on boot
- Customize the base timeout (default 5s) and transfer grace limit (default 15s)
- Manage custom process rules and review recent recovery history

Settings and recovery logs are stored under `%LOCALAPPDATA%\ClipboardGuard\`.

## Build from Source

Requires the [.NET 9 SDK](https://dotnet.microsoft.com/download/dotnet/9.0).

Build the compact framework-dependent single executable (~340 KB, requires [.NET 9 Desktop Runtime](https://dotnet.microsoft.com/download/dotnet/9.0)):

```powershell
dotnet publish .\ClipboardGuard.csproj -c Release -r win-x64 --self-contained false -p:PublishSingleFile=true -o .\dist
```

Build a self-contained single executable with no runtime prerequisite:

```powershell
dotnet publish .\ClipboardGuard.csproj -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -o .\dist-standalone
```

## License

[MIT](./LICENSE)
