using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

namespace ClipboardGuard;

/// <summary>
/// 封装只读剪贴板状态探测与进程/线程指标查询的原生 Win32 API。
/// 全程不调用 OpenClipboard / GetClipboardData / EmptyClipboard，避免干扰剪贴板。
/// </summary>
internal static class NativeMethods
{
    private const uint ProcessQueryLimitedInformation = 0x1000;
    private const uint ThreadQueryLimitedInformation = 0x0800;
    private const int DwmwaWindowCornerPreference = 33;
    private const int DwmwcpRound = 2;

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
