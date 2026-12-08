// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 开始菜单项：在「所有应用」里挂一个「Visual Desktop 设置」，
// 指向 visualdesktop.exe --settings。
//
// 只动 %APPDATA%\Microsoft\Windows\Start Menu\Programs 下的一个 .lnk，
// 不写注册表、不碰 shell 注册项。

#pragma once

#include <string>

namespace vd {

// 返回快捷方式完整路径；失败返回空
std::wstring StartMenuShortcutPath();
std::wstring StartMenuLaunchShortcutPath();

// 创建/覆盖快捷方式（幂等）。成功返回 true
bool InstallStartMenuShortcut();        // 「Visual Desktop 设置」→ --settings
bool InstallStartMenuLaunchShortcut();  // 「Visual Desktop」→ 直接启动

// 删除快捷方式
bool RemoveStartMenuShortcut();

} // namespace vd
