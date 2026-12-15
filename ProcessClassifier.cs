namespace ClipboardGuard;

internal enum ProcessGuardPolicy
{
    SystemProtected,
    UserExcluded,
    ManagedAutoRecover,
    ForegroundProtected
}

/// <summary>
/// 通用剪贴板占锁进程三层安全分类引擎。
/// </summary>
internal static class ProcessClassifier
{
    internal static readonly string[] BuiltInSupportedGroups =
    [
        "搜狗输入法",
        "微信输入法",
        "豆包输入法",
        "百度 / 讯飞 / QQ 输入法",
        "远程桌面与虚拟机剪贴板",
        "跨设备与剪贴板工具"
    ];

    private static readonly HashSet<string> SystemCriticalBaseNames = new(StringComparer.OrdinalIgnoreCase)
    {
        "System", "Idle", "smss", "csrss", "wininit", "services", "lsass", "svchost",
        "fontdrvhost", "dwm", "winlogon", "explorer", "sihost", "taskhostw", "ctfmon",
        "TextInputHost", "ChsIME", "ShellExperienceHost", "StartMenuExperienceHost",
        "SearchHost", "RuntimeBroker", "ApplicationFrameHost", "UserOOBEBroker",
        "AggregatorHost", "DataExchangeHost", "DllHost", "conhost", "OpenConsole",
        "Taskmgr", "msiexec", "TrustedInstaller", "TiWorker", "audiodg", "spoolsv",
        "WmiPrvSE", "ClipboardGuard"
    };

    private static readonly HashSet<string> BuiltInManagedExactNames = new(StringComparer.OrdinalIgnoreCase)
    {
        // 搜狗输入法
        "SogouCloud", "SGTool", "SogouImeBroker",
        // 微信输入法
        "WeType", "WeTypeService", "WeTypeServer", "WeTypeHelper", "WeTypeDaemon", "WeTypeClipboard",
        // 豆包输入法
        "DoubaoIme", "DoubaoImeService", "DoubaoImeDaemon", "DoubaoImeHelper", "DoubaoClipboard",
        // 百度 / 讯飞 / QQ 输入法
        "BaiduPinyinService", "BdImeDaemon", "ime_cloud",
        "iFlyImeService", "iFlyCloud", "iFlyInputDaemon",
        "QQPYCloud", "QQPYDaemon",
        // 远程桌面 / 虚拟机 / 跨设备与剪贴板工具
        "rdpclip", "CrossDeviceService", "CrossDeviceResume",
        "VBoxTray", "vmtoolsd", "kdeconnectd",
        "barrierc", "barriers", "synergyc", "synergys",
        "deskflow-client", "deskflow-server", "deskflow-core",
        "MouseWithoutBorders", "MouseWithoutBordersHelper",
        "Ditto", "copyq", "EcoPaste", "1Clipboard", "PasteEx", "ClipX", "ArsClip"
    };

    private static readonly string[] BuiltInManagedPrefixes =
    [
        "wetype_",
        "wxime",
        "doubao_ime",
        "doubaoime",
        "dbinput"
    ];

    private static readonly string[] BuiltInManagedPathSegments =
    [
        @"\Tencent\WeType\",
        @"\DoubaoIme\",
        @"\SogouInput\",
        @"\Baidu\BaiduPinyin\",
        @"\iFlytek\iFlyIME\",
        @"\Tencent\QQPinyin\"
    ];

    private static readonly string[] InstallerKeywords =
    [
        "setup",
        "install",
        "uninst",
        "updater",
        "update"
    ];

    private static readonly HashSet<string> ForegroundProtectedBaseNames = new(StringComparer.OrdinalIgnoreCase)
    {
        // 办公与文档编辑
        "WINWORD", "EXCEL", "POWERPNT", "OUTLOOK", "ONENOTE",
        "wps", "et", "wpp",
        // 开发工具与编辑器
        "Code", "Cursor", "Antigravity", "windsurf", "devenv", "rider64",
        "idea64", "pycharm64", "webstorm64", "goland64", "clion64", "studio64", "eclipse",
        "notepad", "notepad++", "sublime_text", "obsidian", "Typora",
        // 浏览器与创作软件
        "msedge", "chrome", "firefox", "brave", "arc", "opera", "vivaldi",
        "photoshop", "illustrator", "premiere", "afterfx", "blender", "acad",
        // 即时通讯
        "Weixin", "WeChat", "WXWork", "DingTalk", "Feishu", "Lark", "QQ", "TIM", "Telegram", "Slack", "Discord",
        // 远控主画面与虚拟机主窗口、终端
        "GameViewer", "mstsc", "ToDesk", "SunloginClient", "AweSun", "TeamViewer", "AnyDesk", "RustDesk", "Parsec",
        "vmware", "VirtualBoxVM",
        "cmd", "powershell", "pwsh", "WindowsTerminal", "Xshell", "XshellCore", "SecureCRT", "MobaXterm"
    };

    internal static ProcessGuardPolicy Evaluate(
        uint pid,
        string processName,
        string? exePath,
        IntPtr openHwnd,
        GuardSettings settings)
    {
        if (pid == 0 || pid == (uint)Environment.ProcessId || !NativeMethods.IsCurrentUserSession(pid))
        {
            return ProcessGuardPolicy.SystemProtected;
        }

        string baseName = Path.GetFileNameWithoutExtension(processName ?? string.Empty);
        if (string.IsNullOrWhiteSpace(baseName))
        {
            return ProcessGuardPolicy.SystemProtected;
        }

        if (SystemCriticalBaseNames.Contains(baseName))
        {
            return ProcessGuardPolicy.SystemProtected;
        }

        // 用户自定义规则优先于内置策略
        foreach (ProcessRuleItem rule in settings.CustomRules)
        {
            string ruleBase = Path.GetFileNameWithoutExtension(rule.ProcessName);
            if (ruleBase.Equals(baseName, StringComparison.OrdinalIgnoreCase))
            {
                return rule.Kind == CustomRuleKind.Exclude
                    ? ProcessGuardPolicy.UserExcluded
                    : ProcessGuardPolicy.ManagedAutoRecover;
            }
        }

        // 安装器 / 升级器不自动终止
        if (IsInstallerOrUpdater(baseName))
        {
            return ProcessGuardPolicy.ForegroundProtected;
        }

        // 内置跨设备剪贴板与输入法组件特征库
        if (IsBuiltInManaged(pid, baseName, exePath))
        {
            return ProcessGuardPolicy.ManagedAutoRecover;
        }

        // 文档编辑 / IDE / 浏览器 / 远控主画面保护
        if (ForegroundProtectedBaseNames.Contains(baseName))
        {
            return ProcessGuardPolicy.ForegroundProtected;
        }

        // 通用后台无窗口监听守护模式
        if (settings.UniversalBackgroundGuard &&
            !NativeMethods.IsWindowVisible(openHwnd) &&
            !NativeMethods.HasVisibleTopLevelAppWindow(pid))
        {
            return ProcessGuardPolicy.ManagedAutoRecover;
        }

        return ProcessGuardPolicy.ForegroundProtected;
    }

    internal static bool IsSystemCritical(string processName)
    {
        string baseName = Path.GetFileNameWithoutExtension(processName ?? string.Empty);
        return string.IsNullOrWhiteSpace(baseName) || SystemCriticalBaseNames.Contains(baseName);
    }

    private static bool IsInstallerOrUpdater(string baseName)
    {
        foreach (string kw in InstallerKeywords)
        {
            if (baseName.Contains(kw, StringComparison.OrdinalIgnoreCase))
            {
                return true;
            }
        }
        return false;
    }

    private static bool IsBuiltInManaged(uint pid, string baseName, string? exePath)
    {
        if (BuiltInManagedExactNames.Contains(baseName))
        {
            return true;
        }

        foreach (string prefix in BuiltInManagedPrefixes)
        {
            if (baseName.StartsWith(prefix, StringComparison.OrdinalIgnoreCase))
            {
                return true;
            }
        }

        // 豆包桌面端后台划词/剪贴板辅助子进程（不含可见聊天主窗口）
        if (baseName.Equals("Doubao", StringComparison.OrdinalIgnoreCase) &&
            !NativeMethods.HasVisibleTopLevelAppWindow(pid))
        {
            return true;
        }

        if (!string.IsNullOrWhiteSpace(exePath))
        {
            foreach (string seg in BuiltInManagedPathSegments)
            {
                if (exePath.Contains(seg, StringComparison.OrdinalIgnoreCase))
                {
                    // 安装目录下的主设置界面打开时不误杀，后台服务进程直接受管
                    if (!NativeMethods.HasVisibleTopLevelAppWindow(pid))
                    {
                        return true;
                    }
                }
            }
        }

        return false;
    }
}
