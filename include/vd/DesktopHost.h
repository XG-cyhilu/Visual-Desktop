// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 桌面层宿主：把自己的窗口挂到壁纸层（WorkerW），并隐藏原生桌面图标。
//
// 决策记录 §3 / §6：
//   * 寄生 explorer，不替换 Winlogon 的 Shell 注册项；
//   * 隐藏 SHELLDLL_DefView 下的 SysListView32（原图标列表）；
//   * 隐藏之后，WorkerW 里的子窗口才能稳定收到鼠标与 OLE 拖放。
//
// 挂载路径：
//   Progman --(0x052C 消息)--> 创建 WorkerW
//   找到 SHELLDLL_DefView 所在顶层窗口之后的下一个顶层 WorkerW（壁纸层）
//   SetParent(ourWnd, workerW) + 尺寸对齐
//
// 已知风险（决策记录 §14.7 第 1 条 spike）：
//   WorkerW 随 explorer 重启销毁时，作为子窗口的我们会被连带销毁。
//   所以 Ensure() 会区分"能重挂"和"窗口已经没了，必须重建"。

#pragma once

#include <windows.h>

namespace vd {

enum class HostState {
    Attached,      // 已挂在壁纸层上，图标已隐藏
    Reattached,    // 这一轮重新挂上了
    NeedRebuild,   // 我们的窗口已经不存在，必须重建
    Failed,        // 找不到 Progman / WorkerW
};

class DesktopHost {
public:
    // windowCreate 由本类负责：创建后立刻挂载，避免窗口先闪一下再消失
    enum class Style { Overlay };

    bool Create(HINSTANCE inst, WNDPROC proc, const wchar_t* className);

    // 每 2 秒调一次；explorer 重启后由它把窗口重新挂回去
    HostState Ensure();

    void Destroy();

    HWND Window() const { return wnd_; }
    HWND WorkerW() const { return workerw_; }
    bool IsAttached() const;

    // 当前挂载区域的像素尺寸（WorkerW 客户区）
    SIZE ClientSize() const;

    // 只探测不挂载：打印 Progman / WorkerW / SHELLDLL_DefView / SysListView32 的实际情况
    static void Probe();

    // 隐藏 / 恢复原生桌面图标
    void HideNativeIcons(bool hide);
    bool IconsHidden() const { return iconsHidden_; }
    void EnsureOnTop();

private:
    bool AttachNow();
    static HWND FindWallpaperWorkerW(HWND* outDefView);
    static HWND FindProgman();

    HWND wnd_ = nullptr;
    HWND workerw_ = nullptr;
    HWND progman_ = nullptr;
    HWND defView_ = nullptr;
    HWND listview_ = nullptr;

    HINSTANCE inst_ = nullptr;
    WNDPROC proc_ = nullptr;
    const wchar_t* className_ = nullptr;

    bool iconsHidden_ = false;
    DWORD lastEnsureTick_ = 0;
};

} // namespace vd
