#pragma once

#include "common.h"

namespace cg::native {

bool IsCurrentUserSession(DWORD pid);
bool HasVisibleTopLevelAppWindow(DWORD pid);
std::wstring GetCurrentExePath();
std::wstring TryGetProcessPath(DWORD pid);
std::wstring TryGetProcessDisplayName(DWORD pid, std::wstring& outFullPath);
std::wstring TryGetProcessCommandLine(DWORD pid);
std::wstring ExtractArgumentsFromCommandLine(const std::wstring& rawCmdLine, const std::wstring& exePath);
bool TryGetProcessIoTotalBytes(DWORD pid, uint64_t& outTotalBytes);
bool TryGetThreadCpuTicks(DWORD tid, uint64_t& outTotalTicks);
bool IsProcessNameRunning(const std::wstring& baseName);
std::vector<std::wstring> EnumerateCurrentSessionProcesses();
void EnableRoundedCorners(HWND hwnd);
void TrimProcessWorkingSet();

} // namespace cg::native
