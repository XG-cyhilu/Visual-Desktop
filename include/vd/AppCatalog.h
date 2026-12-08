// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 应用抽屉的数据源：枚举 FOLDERID_AppsFolder，拿 AUMID + 显示名 + 图标。
// 决策记录 §12：应用抽屉走 AppsFolder + AUMID，不用遍历开始菜单快捷方式。
//
// 这里只管数据与激活，不含任何界面。

#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace vd {

struct AppEntry {
    std::wstring aumid;         // 形如 "Microsoft.WindowsCalculator_8wekyb3d8bbwe!App"
    std::wstring displayName;   // 系统给的名字
    std::vector<uint8_t> iconBgra;  // 预乘 BGRA
    int iconW = 0;
    int iconH = 0;
};

// 枚举所有能在 AppsFolder 里看到的项，按显示名排序。
// 拿不到图标或没有 AUMID 的项会被跳过。
std::vector<AppEntry> EnumerateShellApps(int iconPx);

// 激活一个应用：优先 IApplicationActivationManager，失败回退 shell:AppsFolder\<aumid>。
bool LaunchApp(const AppEntry& app);

} // namespace vd
