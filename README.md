# ClipboardGuard

中文 | [English](./README_EN.md)

ClipboardGuard 是一个轻量的 Windows 系统托盘小工具，用来自动处理后台程序卡死剪贴板导致的 `Ctrl+C` 复制失灵问题。

在 Windows 上同时开着输入法跨设备剪贴板（比如搜狗、微信输入法、豆包输入法）和远程控制软件（比如 UU 远程、Windows 远程桌面、ToDesk、向日葵）时，很容易碰上剪贴板互锁：远控软件同步图片或文件时通常会先在剪贴板放一个延迟拉取占位，输入法的跨屏服务一察觉变动就会锁住全局剪贴板去读数据。一旦遇到远端网速慢、远控已断开但占位还在，或者后台云同步进程长期挂起，剪贴板就会被锁住几十秒甚至彻底无响应，期间任何程序都无法复制。

ClipboardGuard 常驻在系统托盘里，发现后台同步服务把剪贴板锁死超时后，会自动释放占用并按原启动参数重新拉起对应服务，两边的功能都可以继续保留。

## 功能特点

- **自动解锁并恢复后台服务**：内置适配搜狗输入法、微信输入法、豆包输入法、百度 / 讯飞 / QQ 输入法、`rdpclip.exe`（Windows 远程桌面）以及常见的跨设备同步和剪贴板工具。解除卡死后会在后台按原启动方式静默恢复服务。
- **远控传大图自动放宽等待**：在远端电脑复制高清大图往回传时，检测到传输流量会自动延长等待时间，避免中途打断正常传图。
- **通用后台守护与自定义名单**：除内置适配的软件外，也能自动处理其他无窗口后台监听进程造成的剪贴板死锁；带有可见窗口的办公文档、编辑器、浏览器和远控主界面默认受保护，也可以在界面里手动添加自动解锁或排除规则。
- **只查窗口状态、轻量常驻**：只查询系统剪贴板的占用窗口状态，不读取剪贴板里的文字或图片内容。单文件约 340 KB，开机静默驻留托盘时内存占用约 11～14 MB。

## 运行与使用

支持 Windows 10 / Windows 11（x64）。

直接运行 `ClipboardGuard.exe` 会打开主界面并驻留右下角托盘；传入 `--silent` 参数则会直接静默进入托盘（在界面中开启“开机自动启动”时默认使用静默模式）。

通过主界面或托盘右键菜单可以：

- 查看当前是哪个进程占用剪贴板，或一键手动释放占用
- 开关自动解锁、通用后台守护与开机自启
- 调整基础超时时间（默认 3 秒）与传图宽限时间（默认 10 秒）
- 管理自定义进程规则，查看最近的自动恢复记录

配置与恢复记录保存在 `%LOCALAPPDATA%\ClipboardGuard\` 目录下。

## 从源码编译

需要 [.NET 9 SDK](https://dotnet.microsoft.com/download/dotnet/9.0)。

编译轻量单文件版（约 340 KB，需本机已装 [.NET 9 Desktop Runtime](https://dotnet.microsoft.com/download/dotnet/9.0)）：

```powershell
dotnet publish .\ClipboardGuard.csproj -c Release -r win-x64 --self-contained false -p:PublishSingleFile=true -o .\dist
```

如果需要发给未安装 .NET 运行时的电脑使用，可以编译自带运行时的独立单文件版：

```powershell
dotnet publish .\ClipboardGuard.csproj -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -o .\dist-standalone
```

## License

[MIT](./LICENSE)
