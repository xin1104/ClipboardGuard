#pragma once

#include "common.h"
#include "settings.h"

namespace cg {

enum class ProcessGuardPolicy {
    SystemProtected,
    UserExcluded,
    ManagedAutoRecover,
    ForegroundProtected
};

namespace classifier {

const std::vector<std::wstring>& BuiltInSupportedGroups();

ProcessGuardPolicy Evaluate(
    DWORD pid,
    const std::wstring& processName,
    const std::wstring& exePath,
    HWND openHwnd,
    const GuardSettings& settings);

bool IsSystemCritical(const std::wstring& processName);

} // namespace classifier

} // namespace cg
