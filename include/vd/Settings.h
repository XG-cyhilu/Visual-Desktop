// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 用户设置：%LOCALAPPDATA%\XGSTUDIO\VisualDesktop\settings.json
//
// 现阶段只有桌面层的几个参数。文件不存在时会写一份带默认值的出来，
// 用户手改后重启生效（一期的"设置界面"就是这个文件本身）。

#pragma once

#include <cstdint>
#include <string>

namespace vd {

struct AppSettings {
    int gridCols = 12;       // 每页列数
    int gridRows = 6;        // 每页行数
    bool columnMajor = true; // 填充顺序：true 列优先

    // 主题：auto = 从壁纸提取，custom = 用 themeSeed
    std::string themeMode = "auto";
    uint32_t themeSeed = 0xFF6750A4;
};

// 读取设置；文件缺失/损坏时写默认值并返回默认值
AppSettings LoadSettings();

// 写回设置（拖拽重排后保存布局用）
bool SaveSettings(const AppSettings& s);

} // namespace vd
