#include "native_utils.h"

#include <dwmapi.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <set>

namespace cg::native {

namespace {

constexpr int kProcessCommandLineInformation = 60;
constexpr DWORD kDwmwaWindowCornerPreference = 33;
constexpr int kDwmwcpRound = 2;

struct UnicodeString {
    USHORT Length;
    USHORT MaximumLength;
    PWSTR Buffer;
};

using NtQueryInformationProcessFn = LONG(NTAPI*)(
    HANDLE ProcessHandle,
    int ProcessInformationClass,
    PVOID ProcessInformation,
    ULONG ProcessInformationLength,
    PULONG ReturnLength);

DWORD ResolveCurrentSessionId() {
    DWORD sid = 1;
    ProcessIdToSessionId(GetCurrentProcessId(), &sid);
    return sid;
}

DWORD CurrentSessionId() {
    static const DWORD sid = ResolveCurrentSessionId();
    return sid;
}

struct EnumWinContext {
    DWORD targetPid = 0;
    bool foundVisible = false;
};

BOOL CALLBACK EnumVisibleWindowProc(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<EnumWinContext*>(lParam);
    if (!IsWindowVisible(hwnd)) {
        return TRUE;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != ctx->targetPid) {
        return TRUE;
    }

    if (GetWindowTextLengthW(hwnd) > 0) {
        ctx->foundVisible = true;
        return FALSE;
    }

    return TRUE;
}

} // namespace

bool IsCurrentUserSession(DWORD pid) {
    if (pid == 0) return false;
    DWORD sid = 0;
    if (!ProcessIdToSessionId(pid, &sid)) {
        return false;
    }
    return sid != 0 && sid == CurrentSessionId();
}

bool HasVisibleTopLevelAppWindow(DWORD pid) {
    if (pid == 0) return false;
    EnumWinContext ctx{pid, false};
    EnumWindows(EnumVisibleWindowProc, reinterpret_cast<LPARAM>(&ctx));
    return ctx.foundVisible;
}

std::wstring GetCurrentExePath() {
    wchar_t buf[1024]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return (len > 0 && len < std::size(buf)) ? std::wstring(buf, len) : std::wstring{};
}

std::wstring TryGetProcessPath(DWORD pid) {
    if (pid == 0) return {};
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return {};

    wchar_t buf[1024]{};
    DWORD size = static_cast<DWORD>(std::size(buf));
    std::wstring result;
    if (QueryFullProcessImageNameW(hProc, 0, buf, &size) && size > 0) {
        result.assign(buf, size);
    }
    CloseHandle(hProc);
    return result;
}

std::wstring TryGetProcessDisplayName(DWORD pid, std::wstring& outFullPath) {
    outFullPath = TryGetProcessPath(pid);
    if (!outFullPath.empty()) {
        return GetFileNameFromPath(outFullPath);
    }

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe)) {
            do {
                if (pe.th32ProcessID == pid) {
                    CloseHandle(snap);
                    return pe.szExeFile;
                }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }

    return L"进程 " + std::to_wstring(pid);
}

std::wstring TryGetProcessCommandLine(DWORD pid) {
    if (pid == 0) return {};
    static const auto pNtQuery = reinterpret_cast<NtQueryInformationProcessFn>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess"));
    if (!pNtQuery) return {};

    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return {};

    std::wstring result;
    ULONG needed = 0;
    pNtQuery(hProc, kProcessCommandLineInformation, nullptr, 0, &needed);
    if (needed > 0 && needed <= 65536) {
        std::vector<uint8_t> buf(needed);
        if (pNtQuery(hProc, kProcessCommandLineInformation, buf.data(), needed, &needed) == 0) {
            const auto* us = reinterpret_cast<const UnicodeString*>(buf.data());
            if (us->Buffer && us->Length > 0) {
                result.assign(us->Buffer, us->Length / sizeof(wchar_t));
            }
        }
    }

    CloseHandle(hProc);
    return result;
}

std::wstring ExtractArgumentsFromCommandLine(const std::wstring& rawCmdLine, const std::wstring& exePath) {
    std::wstring trimmed = TrimWide(rawCmdLine);
    if (trimmed.empty()) return {};

    if (trimmed.front() == L'"') {
        size_t closeQuote = trimmed.find(L'"', 1);
        if (closeQuote != std::wstring::npos && closeQuote + 1 < trimmed.size()) {
            return TrimWide(trimmed.substr(closeQuote + 1));
        }
        return {};
    }

    if (!exePath.empty() && StartsWithIgnoreCase(trimmed, exePath)) {
        return TrimWide(trimmed.substr(exePath.size()));
    }

    size_t firstSpace = trimmed.find_first_of(L" \t");
    if (firstSpace == std::wstring::npos) {
        return EndsWithIgnoreCase(trimmed, L".exe") ? L"" : trimmed;
    }

    std::wstring firstToken = trimmed.substr(0, firstSpace);
    if (EndsWithIgnoreCase(firstToken, L".exe")) {
        return TrimWide(trimmed.substr(firstSpace + 1));
    }

    return trimmed;
}

bool TryGetProcessIoTotalBytes(DWORD pid, uint64_t& outTotalBytes) {
    outTotalBytes = 0;
    if (pid == 0) return false;
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return false;

    IO_COUNTERS io{};
    bool ok = GetProcessIoCounters(hProc, &io) != FALSE;
    CloseHandle(hProc);
    if (ok) {
        outTotalBytes = io.ReadTransferCount + io.WriteTransferCount + io.OtherTransferCount;
    }
    return ok;
}

bool TryGetThreadCpuTicks(DWORD tid, uint64_t& outTotalTicks) {
    outTotalTicks = 0;
    if (tid == 0) return false;
    HANDLE hThread = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid);
    if (!hThread) return false;

    FILETIME creation{}, exitT{}, kernel{}, user{};
    bool ok = GetThreadTimes(hThread, &creation, &exitT, &kernel, &user) != FALSE;
    CloseHandle(hThread);
    if (ok) {
        ULARGE_INTEGER k{}, u{};
        k.LowPart = kernel.dwLowDateTime;
        k.HighPart = kernel.dwHighDateTime;
        u.LowPart = user.dwLowDateTime;
        u.HighPart = user.dwHighDateTime;
        outTotalTicks = k.QuadPart + u.QuadPart;
    }
    return ok;
}

bool IsProcessNameRunning(const std::wstring& baseName) {
    if (baseName.empty()) return false;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;

    bool found = false;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (EqualsIgnoreCase(StripExeExtension(pe.szExeFile), baseName) &&
                IsCurrentUserSession(pe.th32ProcessID)) {
                found = true;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

std::vector<std::wstring> EnumerateCurrentSessionProcesses() {
    struct CaseInsensitiveLess {
        bool operator()(const std::wstring& a, const std::wstring& b) const {
            return _wcsicmp(a.c_str(), b.c_str()) < 0;
        }
    };
    std::set<std::wstring, CaseInsensitiveLess> uniqueNames;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe)) {
            do {
                if (IsCurrentUserSession(pe.th32ProcessID)) {
                    uniqueNames.insert(pe.szExeFile);
                }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }

    return {uniqueNames.begin(), uniqueNames.end()};
}

void EnableRoundedCorners(HWND hwnd) {
    if (!hwnd) return;
    int pref = kDwmwcpRound;
    DwmSetWindowAttribute(hwnd, kDwmwaWindowCornerPreference, &pref, sizeof(pref));
}

void TrimProcessWorkingSet() {
    SetProcessWorkingSetSizeEx(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1), 0);
    K32EmptyWorkingSet(GetCurrentProcess());
}

} // namespace cg::native
