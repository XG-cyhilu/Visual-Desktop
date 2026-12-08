// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 桌面图标枚举与提取。
// 决策记录 §12：图标提取优先 IShellItemImageFactory（质量与性能都比 SHGetFileInfo 好）。
// 一期只枚举用户桌面 + 公共桌面的文件/快捷方式；自建位置数据库是后续的事。

#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace vd {

struct DesktopItem {
    std::wstring path;         // 完整路径
    std::wstring displayName;  // 资源管理器里显示的名字（快捷方式不带 .lnk）
    bool isFolder = false;
    std::vector<uint8_t> iconBgra;   // 预乘 BGRA，边长可能小于请求值（图标本身没那么大）
    int iconW = 0;
    int iconH = 0;
};

// 枚举两张桌面目录（用户 + 公共），按 文件夹优先 / then 名字 排序
std::vector<DesktopItem> EnumerateDesktopItems(int iconPx);

// 单个文件/文件夹的图标
bool ExtractIconBgra(const std::wstring& path, int px, std::vector<uint8_t>* bgra, int* w, int* h);

// HBITMAP -> 预乘 BGRA（alpha 全 0 时按不透明处理）。图标以外的位图转换也复用它。
bool HBITMAPToBgra(HBITMAP bmp, std::vector<uint8_t>* bgra, int* w, int* h);

// 用系统默认程序打开
bool OpenItem(const std::wstring& path);

} // namespace vd
