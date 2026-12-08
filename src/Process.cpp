// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/Process.h"

#include "vd/Log.h"
#include "vd/Paths.h"

#include "xglog/xglog.h"

#include <objbase.h>
#include <shellapi.h>

namespace vd {

namespace {

struct FindDefViewCtx {
    HWND defView = nullptr;
};

BOOL CALLBACK EnumForDefView(HWND top, LPARAM lp) {
    HWND dv = FindWindowExW(top, nullptr, L"SHELLDLL_DefView", nullptr);
    if (dv) {
        reinterpret_cast<FindDefViewCtx*>(lp)->defView = dv;
        return FALSE;
    }
    return TRUE;
}

} // namespace

bool PrepareProcess() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) return false;

    EnsureDataDirs();
    InitLog();
    return true;
}

void FinishProcess() {
    xglog::Flush();
    xglog::Shutdown();
    CoUninitialize();
}

bool RestoreNativeIcons() {
    FindDefViewCtx ctx;
    EnumWindows(EnumForDefView, reinterpret_cast<LPARAM>(&ctx));
    if (!ctx.defView) {
        VD_LOGW(L"恢复图标：找不到 SHELLDLL_DefView");
        return false;
    }

    HWND lv = FindWindowExW(ctx.defView, nullptr, L"SysListView32", nullptr);
    if (!lv) {
        VD_LOGW(L"恢复图标：找不到 SysListView32");
        return false;
    }

    ShowWindow(lv, SW_SHOWNOACTIVATE);
    VD_LOGI(L"原生桌面图标已恢复");
    return true;
}

} // namespace vd
