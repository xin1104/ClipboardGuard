# ClipboardGuard（剪贴板守护）

一款面向 Windows 10 / 11 的轻量级剪贴板防死锁托盘守护工具，用于自动检测并解除后台进程长时间独占剪贴板导致的“无法复制 / `Ctrl+C` 失灵”问题。

## 解决什么问题

在 Windows 中，全局剪贴板同一时刻只允许一个窗口打开并持有锁。日常同时开启**跨设备剪贴板**与**远程控制剪贴板同步**时，经常会出现以下冲突：

1. 远程控制软件（如 UU 远程、Windows 远程桌面、ToDesk、向日葵等）为了节省带宽，同步图片或跨端数据时通常采用“延迟渲染”占位，等有程序读取时才跨网从远端拉取数据。
2. 输入法或跨屏工具的后台剪贴板服务（如搜狗输入法、微信输入法、豆包输入法等）一旦监测到剪贴板变化，会立刻锁定全局剪贴板并请求读取数据。
3. 当遇到远端网络慢、远端连接已断开但占位符仍残留，或后台云服务长期运行后长连接异常时，监听进程会持续占着剪贴板锁等待超时（往往长达 30 秒，甚至直接无响应挂死）。在此期间，全系统所有程序的复制操作都会失效。

ClipboardGuard 的思路是不关掉任何一边的同步功能：平时毫秒级正常复制同步完全不干预；只有确认后台监听进程陷入异常超时占锁时，才自动解锁并静默恢复原后台服务。

## 主要功能

- **纯只读监测，不碰隐私内容**
  轮询期间只查询剪贴板锁句柄、所有者进程及序列号，程序本身不打开、不读取、不修改剪贴板数据，既不接触用户隐私内容，也不会成为新的剪贴板锁竞争源。
- **远控大图传输自动宽限**
  实时追踪剪贴板所有者进程的吞吐与剪贴板线程活跃度。如果检测到远控软件正在跨网回传高清大图，会自动将超时上限从基础阈值（默认 `5 秒`）延长至传输宽限上限（默认 `15 秒`），避免误打断正常传图；若确认是无数据传输的空等或假死，则在基础阈值到期后立即解锁。
- **三层安全识别与通用守护**
  - **内置适配**：搜狗输入法、微信输入法、豆包输入法（含跨端互传及后台辅助进程）、百度 / 讯飞 / QQ 输入法、Windows 远程桌面（`rdpclip.exe`）与跨设备服务、VMware / VirtualBox 剪贴板代理，以及 Ditto / CopyQ / EcoPaste / KDE Connect 等常见工具。
  - **通用后台守护**（默认开启，可随时开关）：自动识别不在内置列表中的纯后台无主窗口剪贴板监听进程，超时死锁后自动解锁恢复。
  - **防误杀保护**：始终保护 Windows 核心系统进程与系统服务会话；默认保护带有可见主窗口的办公文档、代码编辑器、浏览器、即时通讯及远控画面主进程，防止丢失未保存文档或中断远控画面。
  - **自定义规则**：支持在界面中从当前运行进程选择或手动输入进程名，灵活设为“自动解锁”或“排除保护”。
- **原参数静默恢复与防震荡**
  解除受管后台进程前，自动记录其原始启动命令行与工作目录；释放剪贴板后若输入法框架未自动拉起该进程，则按原启动参数在后台静默恢复。若同一个失效占位符在短时间内连续引发卡死，自动延迟拉起并等待新复制覆盖，避免循环重启。
- **轻量单文件与静默托盘常驻**
  基于 `.NET 9` 原生 WinForms 构建，框架依赖单文件约 `240 KB`。支持开机以 `--silent` 参数静默启动到系统托盘（不实例化主窗体，独占内存约 `11~14 MB`）；关闭主窗体即释放界面资源回托盘；重复运行会自动唤醒已有实例，不产生多开进程。

## 使用说明

### 运行环境

- **操作系统**：Windows 10 / Windows 11（x64）
- **运行时**：
  - 使用框架依赖单文件版（约 `240 KB`）：需已安装 [.NET 9 Desktop Runtime (x64)](https://dotnet.microsoft.com/download/dotnet/9.0)。
  - 若需分发给未安装 .NET 运行时的电脑，可按下方说明编译为自带运行时的独立单文件版。

### 启动方式

- **普通启动**：直接运行 `ClipboardGuard.exe`，打开主界面并驻留系统托盘。
- **静默启动**：运行 `ClipboardGuard.exe --silent`（或 `--minimized`），直接驻留右下角托盘，不弹出主窗口。在界面或托盘菜单中开启“开机自动启动”时，默认写入该静默参数。

### 配置文件位置

设置与最近 100 条恢复记录自动保存在当前用户本地应用数据目录中：

- 配置文件：`%LOCALAPPDATA%\ClipboardGuard\settings.json`
- 恢复记录：`%LOCALAPPDATA%\ClipboardGuard\history.json`

## 从源码构建

前置要求：已安装 [.NET 9 SDK](https://dotnet.microsoft.com/download/dotnet/9.0)。

1. **生成应用图标**（仓库已包含预生成的 `Assets/app.ico`，如需重新生成可运行）：

   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .\Assets\GenerateIcon.ps1
   ```

2. **编译框架依赖单文件版（推荐本机使用，约 240 KB）**：

   ```powershell
   dotnet publish .\ClipboardGuard.csproj -c Release -r win-x64 --self-contained false -p:PublishSingleFile=true -o .\dist
   ```

3. **编译自带运行时的独立单文件版（免安装 .NET 运行时，便于分发）**：

   ```powershell
   dotnet publish .\ClipboardGuard.csproj -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -o .\dist-standalone
   ```

## 项目结构

| 文件 / 目录 | 说明 |
| --- | --- |
| `Program.cs` | 程序入口、单实例互斥与唤醒事件处理 |
| `TrayApplicationContext.cs` | 无窗体托盘驻留上下文与右键菜单管理 |
| `ClipboardGuardEngine.cs` | 只读剪贴板轮询、传输宽限判定与自愈重启引擎 |
| `ProcessClassifier.cs` | 三层安全分类引擎与内置输入法/剪贴板工具特征库 |
| `NativeMethods.cs` | 只读 Win32 剪贴板状态、命令行快照与窗口查询封装 |
| `GuardSettings.cs` | 配置、恢复记录持久化及开机自启注册表管理 |
| `MainForm.cs` | 主状态展示与守护策略配置界面 |
| `ProcessRulesForm.cs` | 内置适配范围查看与自定义进程规则管理弹窗 |
| `ModernControls.cs` | 高 DPI 自绘卡片、开关、按钮与双缓冲列表控件 |
| `TrayIconGenerator.cs` | 三态系统托盘矢量图标预渲染与句柄复用 |
| `Assets/GenerateIcon.ps1` | 多尺寸应用图标 `.ico` 生成脚本 |

## 开源协议

本项目基于 [MIT License](LICENSE) 开源。
