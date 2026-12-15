#include "engine.h"
#include "classifier.h"
#include "native_utils.h"

#include <cmath>
#include <cstdio>

namespace cg {

namespace {

constexpr double kTransferIoRateThresholdBytesPerSec = 204800.0; // 200 KB/s
constexpr ULONGLONG kTransferGraceHoldWindowMs = 1500;
constexpr ULONGLONG kPoisonCooldownMs = 60000;
constexpr ULONGLONG kPoisonDeferRestartMs = 30000;

struct RestartTaskParam {
    std::wstring procName;
    std::wstring exePath;
    std::wstring args;
    DWORD poisonSeq = 0;
    bool deferForPoison = false;
    uint64_t expectedGeneration = 0;
    std::shared_ptr<std::atomic<uint64_t>> generation;
};

DWORD WINAPI RestartWorkerProc(LPVOID param) {
    std::unique_ptr<RestartTaskParam> task(static_cast<RestartTaskParam*>(param));
    auto isCancelled = [&]() {
        return task->generation->load(std::memory_order_acquire) != task->expectedGeneration;
    };

    if (task->deferForPoison) {
        ULONGLONG deadline = GetTickCount64() + kPoisonDeferRestartMs;
        while (GetTickCount64() < deadline && !isCancelled()) {
            Sleep(500);
            if (GetClipboardSequenceNumber() != task->poisonSeq) {
                Sleep(600);
                break;
            }
        }
    } else {
        for (int i = 0; i < 6 && !isCancelled(); ++i) {
            Sleep(200);
        }
    }

    if (isCancelled()) return 0;

    std::wstring baseName = StripExeExtension(task->procName);
    if (native::IsProcessNameRunning(baseName)) {
        return 0;
    }

    std::wstring cmdLine = L"\"" + task->exePath + L"\"";
    if (!task->args.empty()) {
        cmdLine += L" ";
        cmdLine += task->args;
    }
    std::wstring workDir = GetDirectoryFromPath(task->exePath);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};

    if (CreateProcessW(
            task->exePath.c_str(),
            cmdLine.data(),
            nullptr,
            nullptr,
            FALSE,
            CREATE_NO_WINDOW,
            nullptr,
            workDir.empty() ? nullptr : workDir.c_str(),
            &si,
            &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }

    return 0;
}

} // namespace

ClipboardGuardEngine::ClipboardGuardEngine(GuardSettings settings, std::vector<RecoveryRecord> history)
    : settings_(std::move(settings)),
      history_(std::move(history)),
      restartGeneration_(std::make_shared<std::atomic<uint64_t>>(0)) {
    settings_.Normalize();
    latestStatus_ = settings_.guardEnabled ? L"守护运行中" : L"守护已暂停";
    snapshot_.state = settings_.guardEnabled ? GuardVisualState::Normal : GuardVisualState::Paused;
    snapshot_.sequenceNumber = GetClipboardSequenceNumber();
}

ClipboardGuardEngine::~ClipboardGuardEngine() {
    restartGeneration_->fetch_add(1, std::memory_order_acq_rel);
}

void ClipboardGuardEngine::EmitStatus(const std::wstring& msg) {
    latestStatus_ = msg;
    if (onStatusChanged) {
        onStatusChanged(msg);
    }
}

void ClipboardGuardEngine::SetGuardEnabled(bool enabled) {
    if (settings_.guardEnabled == enabled) return;
    settings_.guardEnabled = enabled;
    settings_store::SaveSettings(settings_);
    EmitStatus(enabled ? L"守护运行中" : L"守护已暂停");
    PollOnce();
}

void ClipboardGuardEngine::SetUniversalGuardEnabled(bool enabled) {
    if (settings_.universalBackgroundGuard == enabled) return;
    settings_.universalBackgroundGuard = enabled;
    settings_store::SaveSettings(settings_);
    EmitStatus(enabled ? L"已开启通用后台守护" : L"已切换为仅受管名单守护");
    PollOnce();
}

void ClipboardGuardEngine::UpdateTimeouts(int baseTimeoutSeconds, int maxGraceSeconds) {
    settings_.baseTimeoutSeconds = baseTimeoutSeconds;
    settings_.maxGraceSeconds = maxGraceSeconds;
    settings_.Normalize();
    settings_store::SaveSettings(settings_);
    EmitStatus(L"设置已保存");
}

void ClipboardGuardEngine::UpdateCustomRules(std::vector<ProcessRuleItem> rules) {
    settings_.customRules = std::move(rules);
    settings_.Normalize();
    settings_store::SaveSettings(settings_);
    EmitStatus(L"进程规则已更新");
}

void ClipboardGuardEngine::ClearHistory() {
    history_.clear();
    settings_store::SaveHistory(history_);
    if (onHistoryChanged) onHistoryChanged();
    EmitStatus(L"已清空恢复记录");
}

ManualReleaseResult ClipboardGuardEngine::TryManualRelease(HWND ownerWindow) {
    HWND openHwnd = GetOpenClipboardWindow();
    if (!openHwnd) {
        EmitStatus(L"当前无进程占用剪贴板");
        return {false, L"当前无进程占用剪贴板"};
    }

    DWORD lockPid = 0;
    GetWindowThreadProcessId(openHwnd, &lockPid);
    std::wstring exePath;
    std::wstring procName = native::TryGetProcessDisplayName(lockPid, exePath);
    DWORD seq = GetClipboardSequenceNumber();
    double heldSec = (trackedLockHwnd_ == openHwnd && trackedLockPid_ == lockPid && lockStartMs_ > 0)
        ? std::max(0.0, static_cast<double>(GetTickCount64() - lockStartMs_) / 1000.0)
        : 0.0;

    ProcessGuardPolicy policy = classifier::Evaluate(lockPid, procName, exePath, openHwnd, settings_);
    if (policy == ProcessGuardPolicy::SystemProtected) {
        EmitStatus(L"系统核心进程受保护，无法结束");
        return {false, L"系统核心进程受保护，无法结束"};
    }

    if (policy == ProcessGuardPolicy::ManagedAutoRecover) {
        bool ok = ReleaseManagedProcess(lockPid, procName, exePath, heldSec, seq, false);
        std::wstring msg = ok ? L"已释放剪贴板占用并恢复后台服务" : L"释放占用失败，请检查权限";
        EmitStatus(msg);
        PollOnce();
        return {ok, msg};
    }

    std::wstring prompt = L"当前占用剪贴板的进程为 " + procName + L"，强制结束可能导致未保存的数据丢失。是否结束该进程以释放剪贴板？";
    int choice = MessageBoxW(ownerWindow, prompt.c_str(), L"剪贴板守护", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
    if (choice != IDYES) {
        return {false, L"已取消操作"};
    }

    if (TerminateProcessAndVerify(lockPid)) {
        AppendRecoveryRecord(procName, heldSec, L"已结束释放");
        ResetLockTracking();
        std::wstring msg = L"已结束 " + procName + L" 并释放占用";
        EmitStatus(msg);
        PollOnce();
        return {true, msg};
    }

    std::wstring err = L"无法结束 " + procName;
    EmitStatus(err);
    return {false, err};
}

void ClipboardGuardEngine::PollOnce() {
    ULONGLONG nowMs = GetTickCount64();
    HWND openHwnd = GetOpenClipboardWindow();
    HWND ownerHwnd = GetClipboardOwner();
    DWORD seq = GetClipboardSequenceNumber();

    DWORD ownerPid = 0;
    DWORD ownerTid = 0;
    std::wstring ownerName = L"无";
    if (ownerHwnd) {
        ownerTid = GetWindowThreadProcessId(ownerHwnd, &ownerPid);
        if (ownerPid != 0) {
            std::wstring dummyPath;
            ownerName = native::TryGetProcessDisplayName(ownerPid, dummyPath);
        }
    }

    if (!openHwnd) {
        ResetLockTracking();
        ResetOwnerTransferTracking();

        snapshot_ = ClipboardSnapshot{};
        snapshot_.state = settings_.guardEnabled ? GuardVisualState::Normal : GuardVisualState::Paused;
        snapshot_.ownerHwnd = ownerHwnd;
        snapshot_.ownerPid = ownerPid;
        snapshot_.ownerTid = ownerTid;
        snapshot_.ownerProcessName = ownerName;
        snapshot_.sequenceNumber = seq;

        if (onSnapshotUpdated) onSnapshotUpdated(snapshot_);
        return;
    }

    DWORD lockPid = 0;
    DWORD lockTid = GetWindowThreadProcessId(openHwnd, &lockPid);
    std::wstring lockPath;
    std::wstring lockName = native::TryGetProcessDisplayName(lockPid, lockPath);
    bool isHung = IsHungAppWindow(openHwnd) != FALSE;

    if (trackedLockHwnd_ != openHwnd || trackedLockPid_ != lockPid) {
        trackedLockHwnd_ = openHwnd;
        trackedLockPid_ = lockPid;
        lockStartMs_ = nowMs;
        ResetOwnerTransferTracking();
    }

    double heldSeconds = std::max(0.0, static_cast<double>(nowMs - lockStartMs_) / 1000.0);
    bool transferActive = UpdateOwnerTransferActivity(nowMs, ownerPid, ownerTid, lockPid);

    GuardVisualState visualState = GuardVisualState::Occupied;
    if (!settings_.guardEnabled) {
        visualState = GuardVisualState::Paused;
    } else if (transferActive && heldSeconds >= settings_.baseTimeoutSeconds * 0.6) {
        visualState = GuardVisualState::TransferGrace;
    }

    snapshot_.state = visualState;
    snapshot_.lockHwnd = openHwnd;
    snapshot_.lockPid = lockPid;
    snapshot_.lockTid = lockTid;
    snapshot_.lockProcessName = lockName;
    snapshot_.lockProcessPath = lockPath;
    snapshot_.heldSeconds = heldSeconds;
    snapshot_.isLockHung = isHung;
    snapshot_.ownerHwnd = ownerHwnd;
    snapshot_.ownerPid = ownerPid;
    snapshot_.ownerTid = ownerTid;
    snapshot_.ownerProcessName = ownerName;
    snapshot_.sequenceNumber = seq;
    snapshot_.ownerTransferActive = transferActive;

    if (onSnapshotUpdated) onSnapshotUpdated(snapshot_);

    if (!settings_.guardEnabled) return;

    double effectiveTimeout = transferActive
        ? static_cast<double>(settings_.maxGraceSeconds)
        : static_cast<double>(settings_.baseTimeoutSeconds);

    if (heldSeconds < effectiveTimeout) return;

    ProcessGuardPolicy policy = classifier::Evaluate(lockPid, lockName, lockPath, openHwnd, settings_);
    if (policy != ProcessGuardPolicy::ManagedAutoRecover) return;

    if (ReleaseManagedProcess(lockPid, lockName, lockPath, heldSeconds, seq, true)) {
        EmitStatus(L"已自动恢复 " + lockName + L" 占用的剪贴板");
    }
}

bool ClipboardGuardEngine::UpdateOwnerTransferActivity(ULONGLONG nowMs, DWORD ownerPid, DWORD ownerTid, DWORD lockPid) {
    if (ownerPid == 0 || ownerPid == lockPid) {
        ResetOwnerTransferTracking();
        return false;
    }

    uint64_t ioBytes = 0;
    uint64_t threadTicks = 0;
    bool hasIo = native::TryGetProcessIoTotalBytes(ownerPid, ioBytes);
    bool hasCpu = native::TryGetThreadCpuTicks(ownerTid, threadTicks);

    if (trackedOwnerPid_ != ownerPid || trackedOwnerTid_ != ownerTid || lastOwnerSampleMs_ == 0) {
        trackedOwnerPid_ = ownerPid;
        trackedOwnerTid_ = ownerTid;
        lastOwnerIoBytes_ = ioBytes;
        lastOwnerThreadTicks_ = threadTicks;
        lastOwnerSampleMs_ = nowMs;
        return false;
    }

    if (nowMs >= lastOwnerSampleMs_ + 250) {
        double elapsedSec = static_cast<double>(nowMs - lastOwnerSampleMs_) / 1000.0;
        bool activeThisTick = false;

        if (hasCpu && threadTicks > lastOwnerThreadTicks_) {
            activeThisTick = true;
        }
        if (hasIo && ioBytes >= lastOwnerIoBytes_ && elapsedSec > 0.0) {
            double rate = static_cast<double>(ioBytes - lastOwnerIoBytes_) / elapsedSec;
            if (rate > kTransferIoRateThresholdBytesPerSec) {
                activeThisTick = true;
            }
        }

        lastOwnerIoBytes_ = ioBytes;
        lastOwnerThreadTicks_ = threadTicks;
        lastOwnerSampleMs_ = nowMs;

        if (activeThisTick) {
            lastTransferActiveMs_ = nowMs;
        }
    }

    return lastTransferActiveMs_ > 0 && (nowMs - lastTransferActiveMs_) <= kTransferGraceHoldWindowMs;
}

bool ClipboardGuardEngine::ReleaseManagedProcess(
    DWORD pid,
    const std::wstring& procName,
    const std::wstring& exePath,
    double heldSeconds,
    DWORD seq,
    bool isAuto) {
    std::wstring rawCmd = native::TryGetProcessCommandLine(pid);
    std::wstring capturedArgs = native::ExtractArgumentsFromCommandLine(rawCmd, exePath);

    if (!TerminateProcessAndVerify(pid)) {
        return false;
    }

    AppendRecoveryRecord(procName, heldSeconds, isAuto ? L"已重启释放" : L"已手动释放");
    ResetLockTracking();
    ResetOwnerTransferTracking();

    ULONGLONG nowMs = GetTickCount64();
    bool isRepeatedPoison = false;
    if (seq == lastPoisonSeq_ && lastPoisonMs_ > 0 && (nowMs - lastPoisonMs_) <= kPoisonCooldownMs) {
        ++lastPoisonCount_;
        isRepeatedPoison = (lastPoisonCount_ >= 2);
    } else {
        lastPoisonSeq_ = seq;
        lastPoisonCount_ = 1;
    }
    lastPoisonMs_ = nowMs;

    if (!exePath.empty() && GetFileAttributesW(exePath.c_str()) != INVALID_FILE_ATTRIBUTES) {
        std::wstring resolvedArgs = ResolveRestartArguments(procName, exePath, capturedArgs);
        ScheduleBackgroundServiceRestart(procName, exePath, resolvedArgs, seq, isRepeatedPoison);
    }

    return true;
}

std::wstring ClipboardGuardEngine::ResolveRestartArguments(
    const std::wstring& procName,
    const std::wstring& exePath,
    const std::wstring& capturedArgs) {
    if (!capturedArgs.empty()) {
        return capturedArgs;
    }
    if (EqualsIgnoreCase(StripExeExtension(procName), L"SogouCloud")) {
        return L"-daemon";
    }
    return startup_manager::TryGetRegisteredStartupArguments(exePath);
}

void ClipboardGuardEngine::ScheduleBackgroundServiceRestart(
    const std::wstring& procName,
    const std::wstring& exePath,
    const std::wstring& args,
    DWORD poisonSeq,
    bool deferForPoison) {
    uint64_t nextGen = restartGeneration_->fetch_add(1, std::memory_order_acq_rel) + 1;
    auto* param = new RestartTaskParam{
        procName,
        exePath,
        args,
        poisonSeq,
        deferForPoison,
        nextGen,
        restartGeneration_
    };

    HANDLE hThread = CreateThread(nullptr, 0, RestartWorkerProc, param, 0, nullptr);
    if (hThread) {
        CloseHandle(hThread);
    } else {
        delete param;
    }
}

bool ClipboardGuardEngine::TerminateProcessAndVerify(DWORD pid) {
    HANDLE hProc = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
    if (hProc) {
        BOOL ok = TerminateProcess(hProc, 1);
        if (ok) {
            WaitForSingleObject(hProc, 1000);
        }
        CloseHandle(hProc);
        if (!ok) {
            return GetOpenClipboardWindow() == nullptr;
        }
    }

    for (int i = 0; i < 8; ++i) {
        if (GetOpenClipboardWindow() == nullptr) {
            return true;
        }
        Sleep(50);
    }

    return GetOpenClipboardWindow() == nullptr;
}

void ClipboardGuardEngine::AppendRecoveryRecord(const std::wstring& procName, double heldSeconds, const std::wstring& result) {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t timeBuf[32];
    std::swprintf(timeBuf, std::size(timeBuf), L"%02u-%02u %02u:%02u:%02u", st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    RecoveryRecord rec;
    rec.timestamp = timeBuf;
    rec.processName = procName;
    rec.heldSeconds = std::round(heldSeconds * 10.0) / 10.0;
    rec.result = result;

    history_.insert(history_.begin(), std::move(rec));
    if (history_.size() > 100) {
        history_.resize(100);
    }

    ++settings_.totalRecoveredCount;
    settings_store::SaveSettings(settings_);
    settings_store::SaveHistory(history_);
    if (onHistoryChanged) onHistoryChanged();
}

void ClipboardGuardEngine::ResetLockTracking() {
    trackedLockHwnd_ = nullptr;
    trackedLockPid_ = 0;
    lockStartMs_ = 0;
}

void ClipboardGuardEngine::ResetOwnerTransferTracking() {
    trackedOwnerPid_ = 0;
    trackedOwnerTid_ = 0;
    lastOwnerIoBytes_ = 0;
    lastOwnerThreadTicks_ = 0;
    lastOwnerSampleMs_ = 0;
    lastTransferActiveMs_ = 0;
}

} // namespace cg
