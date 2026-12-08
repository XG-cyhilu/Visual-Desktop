// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/DesktopHost.h"

#include "vd/Log.h"

#include <vector>

namespace vd {

namespace {

constexpr DWORD kMsgSpawnWorkerW = 0x052C;   // Progman 的私有消息：造壁纸层

struct FindDefViewCtx {
    HWND defView = nullptr;
};

BOOL CALLBACK EnumForDefView(HWND top, LPARAM lp) {
    HWND dv = FindWindowExW(top, nullptr, L"SHELLDLL_DefView", nullptr);
    if (dv) {
        reinterpret_cast<FindDefViewCtx*>(lp)->defView = dv;
        return FALSE;   // 找到就停
    }
    return TRUE;
}

std::wstring ClassOf(HWND h) {
    wchar_t buf[256] = {};
    if (h) GetClassNameW(h, buf, 255);
    return buf;
}

} // namespace

HWND DesktopHost::FindProgman() {
    return FindWindowW(L"Progman", nullptr);
}

HWND DesktopHost::FindWallpaperWorkerW(HWND* outDefView) {
    FindDefViewCtx ctx;
    EnumWindows(EnumForDefView, reinterpret_cast<LPARAM>(&ctx));

    if (!ctx.defView) return nullptr;
    if (outDefView) *outDefView = ctx.defView;

    HWND parent = GetParent(ctx.defView);

    // 标准布局：SHELLDLL_DefView 在 Progman 下，壁纸层是排在 Progman 之后的下一个顶层 WorkerW
    HWND worker = FindWindowExW(nullptr, parent, L"WorkerW", nullptr);
    if (worker && !IsWindowVisible(worker)) {
        // 不可见的 WorkerW 往往是给别的用途留的，继续往后找
        HWND next = worker;
        while ((next = FindWindowExW(nullptr, next, L"WorkerW", nullptr)) != nullptr) {
            if (IsWindowVisible(next)) { worker = next; break; }
        }
    }
    if (worker) return worker;

    // 变体：defView 的父本身就是 WorkerW
    if (ClassOf(parent).find(L"WorkerW") != std::wstring::npos) return parent;

    return nullptr;
}

void DesktopHost::Probe() {
    HWND progman = FindProgman();
    VD_LOGI(L"[probe] Progman = %p (%s)", (void*)progman, ClassOf(progman).c_str());

    // 先记录触发 0x052C 之前的结构，作为对照
    HWND dv0 = nullptr;
    HWND w0 = FindWallpaperWorkerW(&dv0);
    VD_LOGI(L"[probe] 触发前: DefView=%p parent=%s, WorkerW=%p", (void*)dv0,
            ClassOf(GetParent(dv0)).c_str(), (void*)w0);

    if (progman) {
        DWORD_PTR unused = 0;
        SendMessageTimeoutW(progman, kMsgSpawnWorkerW, 0, 0, SMTO_NORMAL, 2000, &unused);
        Sleep(150);
    }

    HWND dv = nullptr;
    HWND worker = FindWallpaperWorkerW(&dv);
    VD_LOGI(L"[probe] SHELLDLL_DefView = %p (%s), parent=%p (%s)", (void*)dv, ClassOf(dv).c_str(),
            (void*)GetParent(dv), ClassOf(GetParent(dv)).c_str());
    VD_LOGI(L"[probe] WorkerW(壁纸层) = %p (%s), visible=%d", (void*)worker, ClassOf(worker).c_str(),
            worker && IsWindowVisible(worker) ? 1 : 0);

    HWND lv = dv ? FindWindowExW(dv, nullptr, L"SysListView32", nullptr) : nullptr;
    VD_LOGI(L"[probe] SysListView32 = %p, visible=%d", (void*)lv,
            lv && IsWindowVisible(lv) ? 1 : 0);

    if (worker) {
        RECT rc{};
        GetClientRect(worker, &rc);
        VD_LOGI(L"[probe] WorkerW 客户区 = %ldx%ld", rc.right - rc.left, rc.bottom - rc.top);
    }

    // 列出所有顶层 WorkerW，连同子窗口，便于判断哪一个才是壁纸层
    int idx = 0;
    HWND w = FindWindowExW(nullptr, nullptr, L"WorkerW", nullptr);
    while (w) {
        RECT rc{};
        GetWindowRect(w, &rc);

        std::wstring children;
        HWND c = GetWindow(w, GW_CHILD);
        while (c) {
            if (!children.empty()) children += L",";
            children += ClassOf(c);
            c = GetWindow(c, GW_HWNDNEXT);
        }

        VD_LOGI(L"[probe]   WorkerW[%d] = %p visible=%d rect=%ld,%ld,%ld,%ld children=[%s]", idx,
                (void*)w, IsWindowVisible(w) ? 1 : 0, rc.left, rc.top, rc.right, rc.bottom,
                children.c_str());
        ++idx;
        w = FindWindowExW(nullptr, w, L"WorkerW", nullptr);
    }

    // Progman 的子窗口顺序（图标层 WorkerW 在前，壁纸层 WorkerW 紧随其后）
    if (progman) {
        HWND c = GetWindow(progman, GW_CHILD);
        int i = 0;
        while (c) {
            RECT rc{};
            GetClientRect(c, &rc);
            VD_LOGI(L"[probe]   progman.child[%d] %-20s %p visible=%d %ldx%ld", i,
                    ClassOf(c).c_str(), (void*)c, IsWindowVisible(c) ? 1 : 0, rc.right, rc.bottom);
            ++i;
            c = GetWindow(c, GW_HWNDNEXT);
        }
    }

    // 顶层 z-order（EnumWindows 从上到下），看 Progman 与 WorkerW 谁在谁之上
    struct TopCtx {
        int n = 0;
    } top;
    EnumWindows(
        [](HWND t, LPARAM lp) -> BOOL {
            TopCtx* c = reinterpret_cast<TopCtx*>(lp);
            if (c->n < 20) {
                RECT rc{};
                GetWindowRect(t, &rc);
                VD_LOGI(L"[probe]   z[%d] %-24s %p visible=%d %ld,%ld,%ld,%ld", c->n,
                        ClassOf(t).c_str(), (void*)t, IsWindowVisible(t) ? 1 : 0, rc.left, rc.top,
                        rc.right, rc.bottom);
            }
            ++c->n;
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&top));
}

void DesktopHost::HideNativeIcons(bool hide) {
    if (!defView_ || !IsWindow(defView_)) {
        // defView 可能跟着 explorer 重建了，重新找一次
        HWND dv = nullptr;
        FindWallpaperWorkerW(&dv);
        defView_ = dv;
    }
    if (!defView_) return;

    if (!listview_ || !IsWindow(listview_))
        listview_ = FindWindowExW(defView_, nullptr, L"SysListView32", nullptr);

    if (listview_ && IsWindow(listview_)) {
        ShowWindow(listview_, hide ? SW_HIDE : SW_SHOWNOACTIVATE);
        iconsHidden_ = hide;
        VD_LOGI(L"原生桌面图标已%s", hide ? L"隐藏" : L"恢复");
    }
}

bool DesktopHost::Create(HINSTANCE inst, WNDPROC proc, const wchar_t* className) {
    inst_ = inst;
    proc_ = proc;
    className_ = className;

    progman_ = FindProgman();
    if (!progman_) {
        VD_LOGE(L"找不到 Progman，explorer 可能没在跑");
        return false;
    }

    // 让 Progman 建出壁纸层。没有这一步，SHELLDLL_DefView 直接挂在 Progman 上，
    // 我们挂进去会被图标列表盖住。
    DWORD_PTR unused = 0;
    SendMessageTimeoutW(progman_, kMsgSpawnWorkerW, 0, 0, SMTO_NORMAL, 2000, &unused);

    HWND dv = nullptr;
    workerw_ = FindWallpaperWorkerW(&dv);
    defView_ = dv;

    HWND parent = workerw_;
    if (!parent) {
        // 拿不到壁纸层就什么都不做。绝降级成顶层全屏窗口——
        // 那样一旦出错就是一整块盖住桌面的无响应区域，只能进任务管理器。
        VD_LOGE(L"没找到 WorkerW 壁纸层，放弃挂载");
        return false;
    }

    DWORD style = WS_CHILD | WS_VISIBLE;
    // NOREDIRECTIONBITMAP：让 DirectComposition 交换链直接合成（per-pixel alpha），
    // 否则子窗口会被 DWM 的红色重定向表面盖住。
    DWORD exStyle = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP;

    RECT rc{};
    GetClientRect(parent, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) {
        w = GetSystemMetrics(SM_CXSCREEN);
        h = GetSystemMetrics(SM_CYSCREEN);
    }

    wnd_ = CreateWindowExW(exStyle, className_, L"", style, 0, 0, w, h, parent, nullptr, inst,
                           nullptr);
    if (!wnd_) {
        VD_LOGE(L"桌面层窗口创建失败 err=%lu", GetLastError());
        return false;
    }

    if (workerw_) {
        SetWindowPos(wnd_, HWND_BOTTOM, 0, 0, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }

    HideNativeIcons(true);
    lastEnsureTick_ = GetTickCount();
    VD_LOGI(L"桌面层挂载完成 workerw=%p defview=%p size=%dx%d", (void*)workerw_, (void*)defView_, w,
            h);
    return true;
}

void DesktopHost::Destroy() {
    if (iconsHidden_) HideNativeIcons(false);
    if (wnd_ && IsWindow(wnd_)) DestroyWindow(wnd_);
    wnd_ = nullptr;
}

bool DesktopHost::IsAttached() const {
    return wnd_ && IsWindow(wnd_) && workerw_ && IsWindow(workerw_) && GetParent(wnd_) == workerw_;
}

SIZE DesktopHost::ClientSize() const {
    SIZE s{0, 0};
    if (!wnd_ || !IsWindow(wnd_)) return s;
    RECT rc{};
    GetClientRect(wnd_, &rc);
    s.cx = rc.right - rc.left;
    s.cy = rc.bottom - rc.top;
    return s;
}

bool DesktopHost::AttachNow() {
    if (!wnd_ || !IsWindow(wnd_)) return false;

    HWND dv = nullptr;
    HWND worker = FindWallpaperWorkerW(&dv);
    if (!worker) {
        VD_LOGW(L"重挂失败：仍然找不到 WorkerW");
        return false;
    }

    defView_ = dv;
    workerw_ = worker;

    SetParent(wnd_, worker);
    SetWindowLongPtrW(wnd_, GWL_STYLE, WS_CHILD | WS_VISIBLE);
    SetWindowLongPtrW(wnd_, GWL_EXSTYLE, WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP);

    RECT rc{};
    GetClientRect(worker, &rc);
    SetWindowPos(wnd_, HWND_BOTTOM, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED);

    HideNativeIcons(true);
    VD_LOGI(L"桌面层已重新挂回 workerw=%p", (void*)worker);
    return true;
}

HostState DesktopHost::Ensure() {
    const DWORD now = GetTickCount();
    if (now - lastEnsureTick_ < 1500) {
        return IsAttached() ? HostState::Attached : HostState::Failed;
    }
    lastEnsureTick_ = now;

    if (!wnd_ || !IsWindow(wnd_)) {
        VD_LOGW(L"桌面层窗口已不存在（多半是 explorer 重启带走了父窗口）");
        return HostState::NeedRebuild;
    }

    if (!workerw_ || !IsWindow(workerw_) || GetParent(wnd_) != workerw_) {
        return AttachNow() ? HostState::Reattached : HostState::NeedRebuild;
    }

    // 图标列表可能被 explorer 重建，期间会短暂可见
    if (defView_ && IsWindow(defView_)) {
        HWND lv = FindWindowExW(defView_, nullptr, L"SysListView32", nullptr);
        if (lv && IsWindowVisible(lv)) {
            listview_ = lv;
            ShowWindow(lv, SW_HIDE);
            iconsHidden_ = true;
            VD_LOGI(L"重新隐藏了原生桌面图标");
        }
    }

    return HostState::Attached;
}

} // namespace vd
