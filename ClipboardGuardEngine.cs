using System.Diagnostics;

namespace ClipboardGuard;

internal enum GuardVisualState
{
    Normal,
    Occupied,
    TransferGrace,
    Paused
}

internal sealed record ClipboardSnapshot(
    GuardVisualState State,
    IntPtr LockHwnd,
    uint LockPid,
    uint LockTid,
    string LockProcessName,
    string? LockProcessPath,
    double HeldSeconds,
    bool IsLockHung,
    IntPtr OwnerHwnd,
    uint OwnerPid,
    uint OwnerTid,
    string OwnerProcessName,
    uint SequenceNumber,
    bool OwnerTransferActive);

/// <summary>
/// 后台只读剪贴板监控与通用防死锁自愈引擎。
/// </summary>
internal sealed class ClipboardGuardEngine : IDisposable
{
    private const int PollIntervalMs = 500;
    private const double TransferIoRateThresholdBytesPerSec = 204_800.0; // 200 KB/s，高于远控空闲基线
    private const double TransferGraceHoldWindowSeconds = 1.5;
    private const int PoisonCooldownSeconds = 60;
    private const int PoisonDeferRestartSeconds = 30;

    private readonly System.Windows.Forms.Timer _pollTimer;
    private readonly List<RecoveryRecord> _history;
    private bool _disposed;

    // 当前持锁追踪状态
    private IntPtr _trackedLockHwnd;
    private uint _trackedLockPid;
    private DateTime _lockStartUtc;

    // 所有者传输活跃度追踪
    private uint _trackedOwnerPid;
    private uint _trackedOwnerTid;
    private ulong _lastOwnerIoBytes;
    private long _lastOwnerThreadTicks;
    private DateTime _lastOwnerSampleUtc;
    private DateTime _lastTransferActiveUtc;

    // 同序列号毒丸占位符防震荡保护
    private uint _lastPoisonSeq;
    private int _lastPoisonCount;
    private DateTime _lastPoisonUtc;

    // 重启任务取消控制，防止重复并发拉起
    private CancellationTokenSource? _pendingRestartCts;

    internal GuardSettings Settings { get; }
    internal IReadOnlyList<RecoveryRecord> History => _history;
    internal ClipboardSnapshot CurrentSnapshot { get; private set; }

    internal event Action<ClipboardSnapshot>? SnapshotUpdated;
    internal event Action? HistoryChanged;
    internal event Action<string>? StatusMessageChanged;

    internal ClipboardGuardEngine(GuardSettings settings, List<RecoveryRecord> history)
    {
        Settings = settings;
        _history = history;

        CurrentSnapshot = new ClipboardSnapshot(
            settings.GuardEnabled ? GuardVisualState.Normal : GuardVisualState.Paused,
            IntPtr.Zero,
            0,
            0,
            "无",
            null,
            0,
            false,
            IntPtr.Zero,
            0,
            0,
            "无",
            NativeMethods.GetClipboardSequenceNumber(),
            false);

        _pollTimer = new System.Windows.Forms.Timer
        {
            Interval = PollIntervalMs
        };
        _pollTimer.Tick += OnPollTick;
    }

    internal void Start()
    {
        PollOnce();
        _pollTimer.Start();
    }

    internal void SetGuardEnabled(bool enabled)
    {
        if (Settings.GuardEnabled == enabled)
        {
            return;
        }

        Settings.GuardEnabled = enabled;
        SettingsStore.SaveSettings(Settings);
        StatusMessageChanged?.Invoke(enabled ? "守护运行中" : "守护已暂停");
        PollOnce();
    }

    internal void SetUniversalGuardEnabled(bool enabled)
    {
        if (Settings.UniversalBackgroundGuard == enabled)
        {
            return;
        }

        Settings.UniversalBackgroundGuard = enabled;
        SettingsStore.SaveSettings(Settings);
        StatusMessageChanged?.Invoke(enabled ? "已开启通用后台守护" : "已切换为仅受管名单守护");
        PollOnce();
    }

    internal void UpdateTimeouts(int baseTimeoutSeconds, int maxGraceSeconds)
    {
        Settings.BaseTimeoutSeconds = baseTimeoutSeconds;
        Settings.MaxGraceSeconds = maxGraceSeconds;
        Settings.Normalize();
        SettingsStore.SaveSettings(Settings);
        StatusMessageChanged?.Invoke("设置已保存");
    }

    internal void UpdateCustomRules(List<ProcessRuleItem> rules)
    {
        Settings.CustomRules = rules;
        Settings.Normalize();
        SettingsStore.SaveSettings(Settings);
        StatusMessageChanged?.Invoke("进程规则已更新");
    }

    internal void ClearHistory()
    {
        _history.Clear();
        SettingsStore.SaveHistory(_history);
        HistoryChanged?.Invoke();
        StatusMessageChanged?.Invoke("已清空恢复记录");
    }

    internal (bool Released, string Message) TryManualRelease(IWin32Window? ownerWindow)
    {
        IntPtr openHwnd = NativeMethods.GetOpenClipboardWindow();
        if (openHwnd == IntPtr.Zero)
        {
            StatusMessageChanged?.Invoke("当前无进程占用剪贴板");
            return (false, "当前无进程占用剪贴板");
        }

        _ = NativeMethods.GetWindowThreadProcessId(openHwnd, out uint lockPid);
        string procName = NativeMethods.TryGetProcessDisplayName(lockPid, out string? exePath);
        uint seq = NativeMethods.GetClipboardSequenceNumber();
        double heldSeconds = (_trackedLockHwnd == openHwnd && _trackedLockPid == lockPid)
            ? Math.Max(0, (DateTime.UtcNow - _lockStartUtc).TotalSeconds)
            : 0;

        ProcessGuardPolicy policy = ProcessClassifier.Evaluate(lockPid, procName, exePath, openHwnd, Settings);

        if (policy == ProcessGuardPolicy.SystemProtected)
        {
            string protectedMsg = "系统核心进程受保护，无法结束";
            StatusMessageChanged?.Invoke(protectedMsg);
            return (false, protectedMsg);
        }

        if (policy == ProcessGuardPolicy.ManagedAutoRecover)
        {
            bool ok = ReleaseManagedProcess(lockPid, procName, exePath, heldSeconds, seq, isAuto: false);
            string msg = ok ? "已释放剪贴板占用并恢复后台服务" : "释放占用失败，请检查权限";
            StatusMessageChanged?.Invoke(msg);
            PollOnce();
            return (ok, msg);
        }

        DialogResult confirm = MessageBox.Show(
            ownerWindow,
            $"当前占用剪贴板的进程为 {procName}，强制结束可能导致未保存的数据丢失。是否结束该进程以释放剪贴板？",
            "剪贴板守护",
            MessageBoxButtons.YesNo,
            MessageBoxIcon.Warning,
            MessageBoxDefaultButton.Button2);

        if (confirm != DialogResult.Yes)
        {
            return (false, "已取消操作");
        }

        bool killed = TerminateProcessAndVerify(lockPid);
        if (killed)
        {
            AppendRecoveryRecord(procName, heldSeconds, "已结束释放");
            ResetLockTracking();
            StatusMessageChanged?.Invoke($"已结束 {procName} 并释放占用");
            PollOnce();
            return (true, $"已结束 {procName} 并释放占用");
        }

        StatusMessageChanged?.Invoke($"无法结束 {procName}");
        return (false, $"无法结束 {procName}");
    }

    private void OnPollTick(object? sender, EventArgs e)
    {
        PollOnce();
    }

    private void PollOnce()
    {
        DateTime now = DateTime.UtcNow;
        IntPtr openHwnd = NativeMethods.GetOpenClipboardWindow();
        IntPtr ownerHwnd = NativeMethods.GetClipboardOwner();
        uint seq = NativeMethods.GetClipboardSequenceNumber();

        uint ownerPid = 0;
        uint ownerTid = 0;
        string ownerName = "无";
        if (ownerHwnd != IntPtr.Zero)
        {
            ownerTid = NativeMethods.GetWindowThreadProcessId(ownerHwnd, out ownerPid);
            if (ownerPid != 0)
            {
                ownerName = NativeMethods.TryGetProcessDisplayName(ownerPid, out _);
            }
        }

        if (openHwnd == IntPtr.Zero)
        {
            ResetLockTracking();
            ResetOwnerTransferTracking();

            var idleState = Settings.GuardEnabled ? GuardVisualState.Normal : GuardVisualState.Paused;
            CurrentSnapshot = new ClipboardSnapshot(
                idleState,
                IntPtr.Zero,
                0,
                0,
                "无",
                null,
                0,
                false,
                ownerHwnd,
                ownerPid,
                ownerTid,
                ownerName,
                seq,
                false);

            SnapshotUpdated?.Invoke(CurrentSnapshot);
            return;
        }

        uint lockTid = NativeMethods.GetWindowThreadProcessId(openHwnd, out uint lockPid);
        string lockName = NativeMethods.TryGetProcessDisplayName(lockPid, out string? lockPath);
        bool isHung = NativeMethods.IsHungAppWindow(openHwnd);

        if (_trackedLockHwnd != openHwnd || _trackedLockPid != lockPid)
        {
            _trackedLockHwnd = openHwnd;
            _trackedLockPid = lockPid;
            _lockStartUtc = now;
            ResetOwnerTransferTracking();
        }

        double heldSeconds = Math.Max(0, (now - _lockStartUtc).TotalSeconds);
        bool transferActive = UpdateOwnerTransferActivity(now, ownerPid, ownerTid, lockPid);

        GuardVisualState visualState;
        if (!Settings.GuardEnabled)
        {
            visualState = GuardVisualState.Paused;
        }
        else if (transferActive && heldSeconds >= Settings.BaseTimeoutSeconds * 0.6)
        {
            visualState = GuardVisualState.TransferGrace;
        }
        else
        {
            visualState = GuardVisualState.Occupied;
        }

        CurrentSnapshot = new ClipboardSnapshot(
            visualState,
            openHwnd,
            lockPid,
            lockTid,
            lockName,
            lockPath,
            heldSeconds,
            isHung,
            ownerHwnd,
            ownerPid,
            ownerTid,
            ownerName,
            seq,
            transferActive);

        SnapshotUpdated?.Invoke(CurrentSnapshot);

        if (!Settings.GuardEnabled)
        {
            return;
        }

        double effectiveTimeout = transferActive ? Settings.MaxGraceSeconds : Settings.BaseTimeoutSeconds;
        if (heldSeconds < effectiveTimeout)
        {
            return;
        }

        ProcessGuardPolicy policy = ProcessClassifier.Evaluate(lockPid, lockName, lockPath, openHwnd, Settings);
        if (policy != ProcessGuardPolicy.ManagedAutoRecover)
        {
            return;
        }

        bool released = ReleaseManagedProcess(lockPid, lockName, lockPath, heldSeconds, seq, isAuto: true);
        if (released)
        {
            StatusMessageChanged?.Invoke($"已自动恢复 {lockName} 占用的剪贴板");
        }
    }

    private bool UpdateOwnerTransferActivity(DateTime now, uint ownerPid, uint ownerTid, uint lockPid)
    {
        if (ownerPid == 0 || ownerPid == lockPid)
        {
            ResetOwnerTransferTracking();
            return false;
        }

        bool hasIo = NativeMethods.TryGetProcessIoTotalBytes(ownerPid, out ulong ioBytes);
        bool hasCpu = NativeMethods.TryGetThreadCpuTicks(ownerTid, out long threadTicks);

        if (_trackedOwnerPid != ownerPid || _trackedOwnerTid != ownerTid || _lastOwnerSampleUtc == DateTime.MinValue)
        {
            _trackedOwnerPid = ownerPid;
            _trackedOwnerTid = ownerTid;
            _lastOwnerIoBytes = ioBytes;
            _lastOwnerThreadTicks = threadTicks;
            _lastOwnerSampleUtc = now;
            return false;
        }

        double elapsedSeconds = (now - _lastOwnerSampleUtc).TotalSeconds;
        if (elapsedSeconds >= 0.25)
        {
            bool activeThisTick = false;

            if (hasCpu && threadTicks > _lastOwnerThreadTicks)
            {
                activeThisTick = true;
            }

            if (hasIo && ioBytes >= _lastOwnerIoBytes)
            {
                double ioRate = (ioBytes - _lastOwnerIoBytes) / elapsedSeconds;
                if (ioRate > TransferIoRateThresholdBytesPerSec)
                {
                    activeThisTick = true;
                }
            }

            _lastOwnerIoBytes = ioBytes;
            _lastOwnerThreadTicks = threadTicks;
            _lastOwnerSampleUtc = now;

            if (activeThisTick)
            {
                _lastTransferActiveUtc = now;
            }
        }

        return _lastTransferActiveUtc != DateTime.MinValue &&
               (now - _lastTransferActiveUtc).TotalSeconds <= TransferGraceHoldWindowSeconds;
    }

    private bool ReleaseManagedProcess(uint pid, string procName, string? exePath, double heldSeconds, uint seq, bool isAuto)
    {
        // 终止前先快照原始启动参数，用于无感原样恢复
        string? rawCmd = NativeMethods.TryGetProcessCommandLine(pid);
        string capturedArgs = NativeMethods.ExtractArgumentsFromCommandLine(rawCmd, exePath);

        bool killed = TerminateProcessAndVerify(pid);
        if (!killed)
        {
            return false;
        }

        AppendRecoveryRecord(procName, heldSeconds, isAuto ? "已重启释放" : "已手动释放");
        ResetLockTracking();
        ResetOwnerTransferTracking();

        DateTime now = DateTime.UtcNow;
        bool isRepeatedPoison = false;
        if (seq == _lastPoisonSeq && (now - _lastPoisonUtc).TotalSeconds <= PoisonCooldownSeconds)
        {
            _lastPoisonCount++;
            isRepeatedPoison = _lastPoisonCount >= 2;
        }
        else
        {
            _lastPoisonSeq = seq;
            _lastPoisonCount = 1;
        }
        _lastPoisonUtc = now;

        if (!string.IsNullOrEmpty(exePath) && File.Exists(exePath))
        {
            string resolvedArgs = ResolveRestartArguments(procName, exePath, capturedArgs);
            ScheduleBackgroundServiceRestart(procName, exePath, resolvedArgs, seq, isRepeatedPoison);
        }

        return true;
    }

    private static string ResolveRestartArguments(string procName, string exePath, string capturedArgs)
    {
        if (!string.IsNullOrWhiteSpace(capturedArgs))
        {
            return capturedArgs;
        }

        string baseName = Path.GetFileNameWithoutExtension(procName);
        if (baseName.Equals("SogouCloud", StringComparison.OrdinalIgnoreCase))
        {
            return "-daemon";
        }

        return StartupManager.TryGetRegisteredStartupArguments(exePath);
    }

    private void ScheduleBackgroundServiceRestart(
        string procName,
        string exePath,
        string resolvedArgs,
        uint poisonSeq,
        bool deferForPoison)
    {
        _pendingRestartCts?.Cancel();
        _pendingRestartCts?.Dispose();
        var cts = new CancellationTokenSource();
        _pendingRestartCts = cts;
        CancellationToken ct = cts.Token;

        _ = Task.Run(async () =>
        {
            try
            {
                if (deferForPoison)
                {
                    // 同一失效占位符反复引发卡死时，等待新复制覆盖或满冷却期后再恢复服务
                    DateTime deadline = DateTime.UtcNow.AddSeconds(PoisonDeferRestartSeconds);
                    while (DateTime.UtcNow < deadline && !ct.IsCancellationRequested)
                    {
                        await Task.Delay(500, ct).ConfigureAwait(false);
                        if (NativeMethods.GetClipboardSequenceNumber() != poisonSeq)
                        {
                            await Task.Delay(600, ct).ConfigureAwait(false);
                            break;
                        }
                    }
                }
                else
                {
                    await Task.Delay(1200, ct).ConfigureAwait(false);
                }

                if (ct.IsCancellationRequested)
                {
                    return;
                }

                string baseName = Path.GetFileNameWithoutExtension(procName);
                // 若输入法主框架或系统已自动拉起该后台进程，避免重复启动
                if (Process.GetProcessesByName(baseName).Length > 0)
                {
                    return;
                }

                var startInfo = new ProcessStartInfo
                {
                    FileName = exePath,
                    Arguments = resolvedArgs,
                    WorkingDirectory = Path.GetDirectoryName(exePath) ?? string.Empty,
                    UseShellExecute = false,
                    CreateNoWindow = true,
                    WindowStyle = ProcessWindowStyle.Hidden
                };

                Process.Start(startInfo);
            }
            catch
            {
                // 静默兜底，避免后台任务未观察异常
            }
        }, ct);
    }

    private static bool TerminateProcessAndVerify(uint pid)
    {
        try
        {
            using var proc = Process.GetProcessById((int)pid);
            proc.Kill(entireProcessTree: false);
            proc.WaitForExit(1000);
        }
        catch (ArgumentException)
        {
            // 进程已退出
        }
        catch
        {
            return false;
        }

        // 等待最多 400ms 确认内核回收剪贴板锁
        for (int i = 0; i < 8; i++)
        {
            if (NativeMethods.GetOpenClipboardWindow() == IntPtr.Zero)
            {
                return true;
            }
            Thread.Sleep(50);
        }

        return NativeMethods.GetOpenClipboardWindow() == IntPtr.Zero;
    }

    private void AppendRecoveryRecord(string procName, double heldSeconds, string result)
    {
        var record = new RecoveryRecord
        {
            Timestamp = DateTime.Now.ToString("MM-dd HH:mm:ss"),
            ProcessName = procName,
            HeldSeconds = Math.Round(heldSeconds, 1),
            Result = result
        };

        _history.Insert(0, record);
        if (_history.Count > 100)
        {
            _history.RemoveRange(100, _history.Count - 100);
        }

        Settings.TotalRecoveredCount++;
        SettingsStore.SaveSettings(Settings);
        SettingsStore.SaveHistory(_history);
        HistoryChanged?.Invoke();
    }

    private void ResetLockTracking()
    {
        _trackedLockHwnd = IntPtr.Zero;
        _trackedLockPid = 0;
        _lockStartUtc = DateTime.MinValue;
    }

    private void ResetOwnerTransferTracking()
    {
        _trackedOwnerPid = 0;
        _trackedOwnerTid = 0;
        _lastOwnerIoBytes = 0;
        _lastOwnerThreadTicks = 0;
        _lastOwnerSampleUtc = DateTime.MinValue;
        _lastTransferActiveUtc = DateTime.MinValue;
    }

    public void Dispose()
    {
        if (_disposed)
        {
            return;
        }

        _disposed = true;
        _pollTimer.Stop();
        _pollTimer.Dispose();
        _pendingRestartCts?.Cancel();
        _pendingRestartCts?.Dispose();
    }
}
