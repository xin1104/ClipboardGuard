#pragma once

#include "common.h"

namespace cg {

enum class CustomRuleKind : int {
    AutoRecover = 0,
    Exclude = 1
};

struct ProcessRuleItem {
    std::wstring processName;
    CustomRuleKind kind = CustomRuleKind::AutoRecover;
};

struct GuardSettings {
    bool guardEnabled = true;
    bool universalBackgroundGuard = true;
    int baseTimeoutSeconds = 3;
    int maxGraceSeconds = 10;
    int totalRecoveredCount = 0;
    std::vector<ProcessRuleItem> customRules;

    void Normalize();
    static std::wstring NormalizeProcessName(const std::wstring& raw);
};

struct RecoveryRecord {
    std::wstring timestamp;
    std::wstring processName;
    double heldSeconds = 0.0;
    std::wstring result;
};

namespace settings_store {

GuardSettings LoadSettings(bool& outIsFirstRun);
void SaveSettings(const GuardSettings& settings);
std::vector<RecoveryRecord> LoadHistory();
void SaveHistory(const std::vector<RecoveryRecord>& records);

} // namespace settings_store

namespace startup_manager {

bool IsAutoStartEnabled();
bool SetAutoStart(bool enable);
std::wstring TryGetRegisteredStartupArguments(const std::wstring& exePath);

} // namespace startup_manager

} // namespace cg
