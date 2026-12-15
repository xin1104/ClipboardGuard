using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

namespace ClipboardGuard;

/// <summary>
/// 封装只读剪贴板状态探测与进程/线程/窗口指标查询的原生 Win32 API。
/// 全程不调用 OpenClipboard / GetClipboardData / EmptyClipboard，避免干扰剪贴板。
/// </summary>
internal static class NativeMethods
{
    private const uint ProcessQueryLimitedInformation = 0x1000;
    private const uint ThreadQueryLimitedInformation = 0x0800;
    private const int ProcessCommandLineInformation = 60;
    private const int DwmwaWindowCornerPreference = 33;
    private const int DwmwcpRound = 2;

    private static readonly uint CurrentSessionId = ResolveCurrentSessionId();

    [StructLayout(LayoutKind.Sequential)]
    internal struct IoCounters
    {
        public ulong ReadOperationCount;
        public ulong WriteOperationCount;
        public ulong OtherOperationCount;
        public ulong ReadTransferCount;
        public ulong WriteTransferCount;
        public ulong OtherTransferCount;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct UnicodeString
    {
        public ushort Length;
        public ushort MaximumLength;
        public IntPtr Buffer;
    }

    private delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);

    [DllImport("user32.dll")]
    internal static extern IntPtr GetOpenClipboardWindow();

    [DllImport("user32.dll")]
    internal static extern IntPtr GetClipboardOwner();

    [DllImport("user32.dll")]
    internal static extern uint GetClipboardSequenceNumber();

    [DllImport("user32.dll")]
    internal static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint lpdwProcessId);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern int GetClassName(IntPtr hWnd, StringBuilder lpClassName, int nMaxCount);

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    internal static extern bool IsHungAppWindow(IntPtr hWnd);

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    internal static extern bool IsWindowVisible(IntPtr hWnd);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern int GetWindowTextLength(IntPtr hWnd);

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);

    [DllImport("user32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    internal static extern bool DestroyIcon(IntPtr hIcon);

    [DllImport("dwmapi.dll")]
    private static extern int DwmSetWindowAttribute(IntPtr hwnd, int dwAttribute, ref int pvAttribute, int cbAttribute);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr OpenProcess(uint dwDesiredAccess, [MarshalAs(UnmanagedType.Bool)] bool bInheritHandle, uint dwProcessId);

    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool QueryFullProcessImageName(IntPtr hProcess, uint dwFlags, StringBuilder lpExeName, ref uint lpdwSize);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool GetProcessIoCounters(IntPtr hProcess, out IoCounters lpIoCounters);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool ProcessIdToSessionId(uint dwProcessId, out uint pSessionId);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr OpenThread(uint dwDesiredAccess, [MarshalAs(UnmanagedType.Bool)] bool bInheritHandle, uint dwThreadId);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool GetThreadTimes(
        IntPtr hThread,
        out long lpCreationTime,
        out long lpExitTime,
        out long lpKernelTime,
        out long lpUserTime);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool CloseHandle(IntPtr hObject);

    [DllImport("ntdll.dll")]
    private static extern int NtQueryInformationProcess(
        IntPtr processHandle,
        int processInformationClass,
        IntPtr processInformation,
        uint processInformationLength,
        out uint returnLength);

    private static uint ResolveCurrentSessionId()
    {
        return ProcessIdToSessionId((uint)Environment.ProcessId, out uint sid) ? sid : 1;
    }

    internal static bool IsCurrentUserSession(uint pid)
    {
        if (pid == 0)
        {
            return false;
        }

        return ProcessIdToSessionId(pid, out uint sid) && sid == CurrentSessionId && sid != 0;
    }

    internal static bool HasVisibleTopLevelAppWindow(uint pid)
    {
        if (pid == 0)
        {
            return false;
        }

        bool found = false;
        EnumWindows((hWnd, lParam) =>
        {
            if (!IsWindowVisible(hWnd))
            {
                return true;
            }

            GetWindowThreadProcessId(hWnd, out uint winPid);
            if (winPid != pid)
            {
                return true;
            }

            if (GetWindowTextLength(hWnd) > 0)
            {
                found = true;
                return false;
            }

            return true;
        }, IntPtr.Zero);

        return found;
    }

    internal static string GetWindowClassName(IntPtr hWnd)
    {
        if (hWnd == IntPtr.Zero)
        {
            return string.Empty;
        }

        var sb = new StringBuilder(128);
        int len = GetClassName(hWnd, sb, sb.Capacity);
        return len > 0 ? sb.ToString() : string.Empty;
    }

    internal static string? TryGetProcessPath(uint pid)
    {
        if (pid == 0)
        {
            return null;
        }

        IntPtr hProc = OpenProcess(ProcessQueryLimitedInformation, false, pid);
        if (hProc == IntPtr.Zero)
        {
            return null;
        }

        try
        {
            var sb = new StringBuilder(1024);
            uint size = (uint)sb.Capacity;
            if (QueryFullProcessImageName(hProc, 0, sb, ref size) && size > 0)
            {
                return sb.ToString();
            }
        }
        finally
        {
            CloseHandle(hProc);
        }

        return null;
    }

    internal static string? TryGetProcessCommandLine(uint pid)
    {
        if (pid == 0)
        {
            return null;
        }

        IntPtr hProc = OpenProcess(ProcessQueryLimitedInformation, false, pid);
        if (hProc == IntPtr.Zero)
        {
            return null;
        }

        try
        {
            _ = NtQueryInformationProcess(hProc, ProcessCommandLineInformation, IntPtr.Zero, 0, out uint needed);
            if (needed == 0 || needed > 65536)
            {
                return null;
            }

            IntPtr buffer = Marshal.AllocHGlobal((int)needed);
            try
            {
                int status = NtQueryInformationProcess(hProc, ProcessCommandLineInformation, buffer, needed, out _);
                if (status != 0)
                {
                    return null;
                }

                UnicodeString us = Marshal.PtrToStructure<UnicodeString>(buffer);
                if (us.Buffer == IntPtr.Zero || us.Length == 0)
                {
                    return string.Empty;
                }

                return Marshal.PtrToStringUni(us.Buffer, us.Length / 2);
            }
            finally
            {
                Marshal.FreeHGlobal(buffer);
            }
        }
        catch
        {
            return null;
        }
        finally
        {
            CloseHandle(hProc);
        }
    }

    internal static string ExtractArgumentsFromCommandLine(string? rawCommandLine, string? exePath)
    {
        if (string.IsNullOrWhiteSpace(rawCommandLine))
        {
            return string.Empty;
        }

        string trimmed = rawCommandLine.Trim();
        if (trimmed.StartsWith('"'))
        {
            int closingQuote = trimmed.IndexOf('"', 1);
            if (closingQuote > 0 && closingQuote < trimmed.Length - 1)
            {
                return trimmed[(closingQuote + 1)..].Trim();
            }
            return string.Empty;
        }

        if (!string.IsNullOrWhiteSpace(exePath) &&
            trimmed.StartsWith(exePath, StringComparison.OrdinalIgnoreCase))
        {
            return trimmed[exePath.Length..].Trim();
        }

        int firstSpace = trimmed.IndexOfAny([' ', '\t']);
        if (firstSpace < 0)
        {
            return trimmed.EndsWith(".exe", StringComparison.OrdinalIgnoreCase) ? string.Empty : trimmed;
        }

        string firstToken = trimmed[..firstSpace];
        if (firstToken.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
        {
            return trimmed[(firstSpace + 1)..].Trim();
        }

        return trimmed;
    }

    internal static string TryGetProcessDisplayName(uint pid, out string? fullPath)
    {
        fullPath = TryGetProcessPath(pid);
        if (!string.IsNullOrEmpty(fullPath))
        {
            return Path.GetFileName(fullPath);
        }

        try
        {
            using var proc = Process.GetProcessById((int)pid);
            return proc.ProcessName + ".exe";
        }
        catch
        {
            return $"进程 {pid}";
        }
    }

    internal static bool TryGetProcessIoTotalBytes(uint pid, out ulong totalBytes)
    {
        totalBytes = 0;
        if (pid == 0)
        {
            return false;
        }

        IntPtr hProc = OpenProcess(ProcessQueryLimitedInformation, false, pid);
        if (hProc == IntPtr.Zero)
        {
            return false;
        }

        try
        {
            if (GetProcessIoCounters(hProc, out IoCounters io))
            {
                totalBytes = io.ReadTransferCount + io.WriteTransferCount + io.OtherTransferCount;
                return true;
            }
        }
        finally
        {
            CloseHandle(hProc);
        }

        return false;
    }

    internal static bool TryGetThreadCpuTicks(uint tid, out long totalTicks)
    {
        totalTicks = 0;
        if (tid == 0)
        {
            return false;
        }

        IntPtr hThread = OpenThread(ThreadQueryLimitedInformation, false, tid);
        if (hThread == IntPtr.Zero)
        {
            return false;
        }

        try
        {
            if (GetThreadTimes(hThread, out _, out _, out long kernelTime, out long userTime))
            {
                totalTicks = kernelTime + userTime;
                return true;
            }
        }
        finally
        {
            CloseHandle(hThread);
        }

        return false;
    }

    internal static void EnableRoundedCorners(IntPtr hwnd)
    {
        if (hwnd == IntPtr.Zero || !OperatingSystem.IsWindowsVersionAtLeast(10, 0, 22000))
        {
            return;
        }

        try
        {
            int pref = DwmwcpRound;
            _ = DwmSetWindowAttribute(hwnd, DwmwaWindowCornerPreference, ref pref, sizeof(int));
        }
        catch
        {
            // 非 Windows 11 环境安全忽略
        }
    }
}
