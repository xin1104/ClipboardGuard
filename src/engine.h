#pragma once

#include "common.h"
#include "settings.h"
#include <atomic>
#include <functional>
#include <memory>

namespace cg {

enum class GuardVisualState {
    Normal,
    Occupied,
    TransferGrace,
    Paused
};

struct ClipboardSnapshot {
    GuardVisualState state = GuardVisualState::Normal;
    HWND lockHwnd = nullptr;
    DWORD lockPid = 0;
    DWORD lockTid = 0;
    std::wstring lockProcessName = L"无";
    std::wstring lockProcessPath;
    double heldSeconds = 0.0;
    bool isLockHung = false;

    HWND ownerHwnd = nullptr;
    DWORD ownerPid = 0;
    DWORD ownerTid = 0;
    std::wstring ownerProcessName = L"无";
    DWORD sequenceNumber = 0;
    bool ownerTransferActive = false;
};

struct ManualReleaseResult {
    bool released = false;
    std::wstring message;
};

class ClipboardGuardEngine {
public:
    ClipboardGuardEngine(GuardSettings settings, std::vector<RecoveryRecord> history);
    ~ClipboardGuardEngine();

    void PollOnce();

    void SetGuardEnabled(bool enabled);
    void SetUniversalGuardEnabled(bool enabled);
    void UpdateTimeouts(int baseTimeoutSeconds, int maxGraceSeconds);
    void UpdateCustomRules(std::vector<ProcessRuleItem> rules);
    void ClearHistory();
    ManualReleaseResult TryManualRelease(HWND ownerWindow);

    const GuardSettings& Settings() const { return settings_; }
    const std::vector<RecoveryRecord>& History() const { return history_; }
    const ClipboardSnapshot& CurrentSnapshot() const { return snapshot_; }
    const std::wstring& LatestStatusMessage() const { return latestStatus_; }

    std::function<void(const ClipboardSnapshot&)> onSnapshotUpdated;
    std::function<void()> onHistoryChanged;
    std::function<void(const std::wstring&)> onStatusChanged;

private:
    bool UpdateOwnerTransferActivity(ULONGLONG nowMs, DWORD ownerPid, DWORD ownerTid, DWORD lockPid);
    bool ReleaseManagedProcess(DWORD pid, const std::wstring& procName, const std::wstring& exePath, double heldSeconds, DWORD seq, bool isAuto);
    void ScheduleBackgroundServiceRestart(const std::wstring& procName, const std::wstring& exePath, const std::wstring& args, DWORD poisonSeq, bool deferForPoison);
    static std::wstring ResolveRestartArguments(const std::wstring& procName, const std::wstring& exePath, const std::wstring& capturedArgs);
    static bool TerminateProcessAndVerify(DWORD pid);
    void AppendRecoveryRecord(const std::wstring& procName, double heldSeconds, const std::wstring& result);
    void EmitStatus(const std::wstring& msg);
    void ResetLockTracking();
    void ResetOwnerTransferTracking();

    GuardSettings settings_;
    std::vector<RecoveryRecord> history_;
    ClipboardSnapshot snapshot_;
    std::wstring latestStatus_;

    HWND trackedLockHwnd_ = nullptr;
    DWORD trackedLockPid_ = 0;
    ULONGLONG lockStartMs_ = 0;

    DWORD trackedOwnerPid_ = 0;
    DWORD trackedOwnerTid_ = 0;
    uint64_t lastOwnerIoBytes_ = 0;
    uint64_t lastOwnerThreadTicks_ = 0;
    ULONGLONG lastOwnerSampleMs_ = 0;
    ULONGLONG lastTransferActiveMs_ = 0;

    DWORD lastPoisonSeq_ = 0;
    int lastPoisonCount_ = 0;
    ULONGLONG lastPoisonMs_ = 0;

    std::shared_ptr<std::atomic<uint64_t>> restartGeneration_;
};

} // namespace cg
