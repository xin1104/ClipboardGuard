#include "classifier.h"
#include "native_utils.h"

namespace cg::classifier {

namespace {

bool InIgnoreCaseList(const std::wstring& baseName, const wchar_t* const* list, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (_wcsicmp(baseName.c_str(), list[i]) == 0) {
            return true;
        }
    }
    return false;
}

constexpr const wchar_t* kSystemCritical[] = {
    L"System", L"Idle", L"smss", L"csrss", L"wininit", L"services", L"lsass", L"svchost",
    L"fontdrvhost", L"dwm", L"winlogon", L"explorer", L"sihost", L"taskhostw", L"ctfmon",
    L"TextInputHost", L"ChsIME", L"ShellExperienceHost", L"StartMenuExperienceHost",
    L"SearchHost", L"RuntimeBroker", L"ApplicationFrameHost", L"UserOOBEBroker",
    L"AggregatorHost", L"DataExchangeHost", L"DllHost", L"conhost", L"OpenConsole",
    L"Taskmgr", L"msiexec", L"TrustedInstaller", L"TiWorker", L"audiodg", L"spoolsv",
    L"WmiPrvSE", L"ClipboardGuard"
};

constexpr const wchar_t* kBuiltInManagedExact[] = {
    // 搜狗输入法
    L"SogouCloud", L"SGTool", L"SogouImeBroker",
    // 微信输入法
    L"WeType", L"WeTypeService", L"WeTypeServer", L"WeTypeHelper", L"WeTypeDaemon", L"WeTypeClipboard",
    // 豆包输入法
    L"DoubaoIme", L"DoubaoImeService", L"DoubaoImeDaemon", L"DoubaoImeHelper", L"DoubaoClipboard",
    // 百度 / 讯飞 / QQ 输入法
    L"BaiduPinyinService", L"BdImeDaemon", L"ime_cloud",
    L"iFlyImeService", L"iFlyCloud", L"iFlyInputDaemon",
    L"QQPYCloud", L"QQPYDaemon",
    // 远程桌面 / 虚拟机 / 跨设备与剪贴板工具
    L"rdpclip", L"CrossDeviceService", L"CrossDeviceResume",
    L"VBoxTray", L"vmtoolsd", L"kdeconnectd",
    L"barrierc", L"barriers", L"synergyc", L"synergys",
    L"deskflow-client", L"deskflow-server", L"deskflow-core",
    L"MouseWithoutBorders", L"MouseWithoutBordersHelper",
    L"Ditto", L"copyq", L"EcoPaste", L"1Clipboard", L"PasteEx", L"ClipX", L"ArsClip"
};

constexpr const wchar_t* kBuiltInManagedPrefixes[] = {
    L"wetype_", L"wxime", L"doubao_ime", L"doubaoime", L"dbinput"
};

constexpr const wchar_t* kBuiltInManagedPathSegments[] = {
    L"\\Tencent\\WeType\\",
    L"\\DoubaoIme\\",
    L"\\SogouInput\\",
    L"\\Baidu\\BaiduPinyin\\",
    L"\\iFlytek\\iFlyIME\\",
    L"\\Tencent\\QQPinyin\\"
};

constexpr const wchar_t* kInstallerKeywords[] = {
    L"setup", L"install", L"uninst", L"updater", L"update"
};

constexpr const wchar_t* kForegroundProtected[] = {
    L"WINWORD", L"EXCEL", L"POWERPNT", L"OUTLOOK", L"ONENOTE",
    L"wps", L"et", L"wpp",
    L"Code", L"Cursor", L"Antigravity", L"windsurf", L"devenv", L"rider64",
    L"idea64", L"pycharm64", L"webstorm64", L"goland64", L"clion64", L"studio64", L"eclipse",
    L"notepad", L"notepad++", L"sublime_text", L"obsidian", L"Typora",
    L"msedge", L"chrome", L"firefox", L"brave", L"arc", L"opera", L"vivaldi",
    L"photoshop", L"illustrator", L"premiere", L"afterfx", L"blender", L"acad",
    L"Weixin", L"WeChat", L"WXWork", L"DingTalk", L"Feishu", L"Lark", L"QQ", L"TIM",
    L"Telegram", L"Slack", L"Discord",
    L"GameViewer", L"mstsc", L"ToDesk", L"SunloginClient", L"AweSun",
    L"TeamViewer", L"AnyDesk", L"RustDesk", L"Parsec",
    L"vmware", L"VirtualBoxVM",
    L"cmd", L"powershell", L"pwsh", L"WindowsTerminal", L"Xshell", L"XshellCore", L"SecureCRT", L"MobaXterm"
};

bool IsInstallerOrUpdater(const std::wstring& baseName) {
    for (const wchar_t* kw : kInstallerKeywords) {
        if (ContainsIgnoreCase(baseName, kw)) return true;
    }
    return false;
}

bool IsBuiltInManaged(DWORD pid, const std::wstring& baseName, const std::wstring& exePath) {
    if (InIgnoreCaseList(baseName, kBuiltInManagedExact, std::size(kBuiltInManagedExact))) {
        return true;
    }

    for (const wchar_t* prefix : kBuiltInManagedPrefixes) {
        if (StartsWithIgnoreCase(baseName, prefix)) {
            return true;
        }
    }

    if (EqualsIgnoreCase(baseName, L"Doubao") && !native::HasVisibleTopLevelAppWindow(pid)) {
        return true;
    }

    if (!exePath.empty()) {
        for (const wchar_t* seg : kBuiltInManagedPathSegments) {
            if (ContainsIgnoreCase(exePath, seg) && !native::HasVisibleTopLevelAppWindow(pid)) {
                return true;
            }
        }
    }

    return false;
}

} // namespace

const std::vector<std::wstring>& BuiltInSupportedGroups() {
    static const std::vector<std::wstring> groups = {
        L"搜狗输入法",
        L"微信输入法",
        L"豆包输入法",
        L"百度 / 讯飞 / QQ 输入法",
        L"远程桌面与虚拟机剪贴板",
        L"跨设备与剪贴板工具"
    };
    return groups;
}

bool IsSystemCritical(const std::wstring& processName) {
    std::wstring base = StripExeExtension(processName);
    if (base.empty()) return true;
    return InIgnoreCaseList(base, kSystemCritical, std::size(kSystemCritical));
}

ProcessGuardPolicy Evaluate(
    DWORD pid,
    const std::wstring& processName,
    const std::wstring& exePath,
    HWND openHwnd,
    const GuardSettings& settings) {
    if (pid == 0 || pid == GetCurrentProcessId() || !native::IsCurrentUserSession(pid)) {
        return ProcessGuardPolicy::SystemProtected;
    }

    std::wstring base = StripExeExtension(processName);
    if (base.empty() || InIgnoreCaseList(base, kSystemCritical, std::size(kSystemCritical))) {
        return ProcessGuardPolicy::SystemProtected;
    }

    for (const auto& rule : settings.customRules) {
        if (EqualsIgnoreCase(StripExeExtension(rule.processName), base)) {
            return rule.kind == CustomRuleKind::Exclude
                ? ProcessGuardPolicy::UserExcluded
                : ProcessGuardPolicy::ManagedAutoRecover;
        }
    }

    if (IsInstallerOrUpdater(base)) {
        return ProcessGuardPolicy::ForegroundProtected;
    }

    if (IsBuiltInManaged(pid, base, exePath)) {
        return ProcessGuardPolicy::ManagedAutoRecover;
    }

    if (InIgnoreCaseList(base, kForegroundProtected, std::size(kForegroundProtected))) {
        return ProcessGuardPolicy::ForegroundProtected;
    }

    if (settings.universalBackgroundGuard &&
        !IsWindowVisible(openHwnd) &&
        !native::HasVisibleTopLevelAppWindow(pid)) {
        return ProcessGuardPolicy::ManagedAutoRecover;
    }

    return ProcessGuardPolicy::ForegroundProtected;
}

} // namespace cg::classifier
