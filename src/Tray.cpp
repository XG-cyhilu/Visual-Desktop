// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/Tray.h"

#include "vd/Log.h"

#include <windows.h>
#include <shellapi.h>

namespace vd {

namespace {

const UINT kIconId = 1;

NOTIFYICONDATAW MakeNid(HWND owner, UINT cb) {
    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = owner;
    nid.uID = kIconId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = cb;
    nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    lstrcpynW(nid.szTip, L"Visual Desktop", (int)(sizeof(nid.szTip) / sizeof(wchar_t)));
    return nid;
}

} // namespace

bool Tray::Create(HWND owner, UINT callback) {
    if (!owner) return false;
    owner_ = owner;
    callback_ = callback;

    NOTIFYICONDATAW nid = MakeNid(owner_, callback_);
    added_ = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
    if (!added_) VD_LOGW(L"托盘图标添加失败");
    else VD_LOGI(L"托盘图标已添加");
    return added_;
}

void Tray::Destroy() {
    if (!added_) return;
    NOTIFYICONDATAW nid = MakeNid(owner_, callback_);
    Shell_NotifyIconW(NIM_DELETE, &nid);
    added_ = false;
}

void Tray::ReAdd() {
    NOTIFYICONDATAW nid = MakeNid(owner_, callback_);
    Shell_NotifyIconW(NIM_ADD, &nid);
    added_ = true;
    VD_LOGI(L"托盘图标已重新挂上");
}

void Tray::ShowMenu() {
    if (!owner_) return;

    SetForegroundWindow(owner_);

    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, 1, L"打开设置…");
    AppendMenuW(menu, MF_STRING, 2, L"刷新桌面图标");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 3, L"退出 Visual Desktop");

    POINT pt = {};
    GetCursorPos(&pt);
    const int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, owner_,
                                   nullptr);
    DestroyMenu(menu);

    // 菜单关掉后要补一条空消息，否则下一次点托盘不会弹菜单
    PostMessageW(owner_, WM_NULL, 0, 0);

    if (cmd > 0) PostMessageW(owner_, WM_APP + 2, (WPARAM)cmd, 0);
}

} // namespace vd
