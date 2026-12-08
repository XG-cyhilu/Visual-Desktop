// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 路径约定（见决策记录 §4）：
//   %LOCALAPPDATA%\XGSTUDIO\VisualDesktop\
//     logs\ cache\ Inbox\ settings.json
// 不用 Roaming（布局与分辨率绑定，漫游过去必然错乱）；不用 Global\ 命名空间。

#pragma once

#include <string>

namespace vd {

// %LOCALAPPDATA%\XGSTUDIO\VisualDesktop（末尾不带反斜杠）
const std::wstring& DataDir();

std::wstring LogsDir();
std::wstring CacheDir();
std::wstring InboxDir();
std::wstring SettingsPath();
std::wstring LogFilePath();

// 建目录（失败返回 false，不抛）
bool EnsureDataDirs();

// 单实例互斥量名：Local\XGSTUDIO.VisualDesktop
const wchar_t* SingleInstanceMutexName();

} // namespace vd
