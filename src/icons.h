#pragma once

#include "common.h"
#include "engine.h"

namespace cg {

/// 按需启停 GDI+ 引擎，仅在生成托盘图标或打开主界面期间持有 GDI+ 内部堆。
class GdiplusLifetime {
public:
    static void Acquire();
    static void Release();
};

class TrayIconSet {
public:
    explicit TrayIconSet(HINSTANCE hInst);
    ~TrayIconSet();

    TrayIconSet(const TrayIconSet&) = delete;
    TrayIconSet& operator=(const TrayIconSet&) = delete;

    HICON ForState(GuardVisualState state) const;
    HICON WindowIconBig() const { return windowIconBig_; }
    HICON WindowIconSmall() const { return windowIconSmall_; }

private:
    HICON normalIcon_ = nullptr;
    HICON occupiedIcon_ = nullptr;
    HICON pausedIcon_ = nullptr;
    HICON windowIconBig_ = nullptr;
    HICON windowIconSmall_ = nullptr;
};

} // namespace cg
