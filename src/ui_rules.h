#pragma once

#include "common.h"
#include "engine.h"
#include "icons.h"

namespace cg {

void ShowProcessRulesDialog(HINSTANCE hInst, HWND ownerHwnd, ClipboardGuardEngine& engine, const TrayIconSet& icons);

} // namespace cg
