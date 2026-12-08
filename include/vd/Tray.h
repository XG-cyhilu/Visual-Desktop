// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 托盘图标与右键菜单。桌面层没有可见的窗口可以关，退出入口就靠这里。

#pragma once

#include <windows.h>

namespace vd {

class Tray {
public:
    // callback 是托盘事件的消息号（WM_APP+1）
    bool Create(HWND owner, UINT callback);
    void Destroy();

    // explorer 重启（TaskbarCreated）后重新挂上
    void ReAdd();

    // 在光标处弹菜单；结果用 WM_APP+2 回传，wParam = 命令号
    void ShowMenu();

private:
    HWND owner_ = nullptr;
    UINT callback_ = 0;
    bool added_ = false;
};

} // namespace vd
