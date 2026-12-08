// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// MD3 主题：从壁纸提 seed → 生成六条 tonal palette → 映射成 MD3 色彩角色。
//
// 色彩空间用 OKLCH（Björn Ottosson 的 OKLab 极坐标）而不是 Material Color Utilities 的
// HCT/CAM16：两者在 tone 语义上高度接近，但 OKLab 的公式是一组多项式，没有 CAM16 的
// 迭代求解，代码量和出错面都小一个数量级。色相/彩度的组织方式沿用 MD3 的约定：
//   primary          seed hue，高彩度
//   secondary        seed hue，低彩度
//   tertiary         seed hue + 60°，中彩度
//   neutral          seed hue，极低彩度（背景用）
//   neutralVariant   seed hue，低彩度（描边、次级容器）
//   error            固定 hue 25°，高彩度
//
// 种子色来源二选一（决策记录已定）：自动从壁纸提取，或用户指定一个主色。

#pragma once

#include "xgui/Types.h"
#include "vd/Wallpaper.h"

#include <cstdint>

namespace vd {

using xgui::Color;

struct Md3Colors {
    Color primary{};
    Color onPrimary{};
    Color primaryContainer{};
    Color onPrimaryContainer{};
    Color secondary{};
    Color onSecondary{};
    Color secondaryContainer{};
    Color onSecondaryContainer{};
    Color tertiary{};
    Color onTertiary{};
    Color tertiaryContainer{};
    Color onTertiaryContainer{};
    Color error{};
    Color onError{};
    Color errorContainer{};
    Color onErrorContainer{};

    Color surface{};
    Color onSurface{};
    Color surfaceVariant{};
    Color onSurfaceVariant{};
    Color surfaceContainerLowest{};
    Color surfaceContainerLow{};
    Color surfaceContainer{};
    Color surfaceContainerHigh{};
    Color surfaceContainerHighest{};

    Color outline{};
    Color outlineVariant{};
    Color scrim{};
    Color inverseSurface{};
    Color inverseOnSurface{};
    Color inversePrimary{};
};

// OKLCH，L/C 归一化到 0..1（C 的实际上限约 0.37），H 为 0..360
struct Oklch {
    float L = 0.f;
    float C = 0.f;
    float H = 0.f;
};

Oklch ToOklch(Color c);
Color FromOklch(Oklch v);   // 超 sRGB 色域时自动降 C 到边界内

// 一条 tonal palette：固定 hue 与"目标彩度上限"，按 tone(0..100) 取色。
// 实际彩度按 MD3 的观感在两端收窄（tone 越接近 0/100，能容纳的彩度越小）。
Color Tone(float hueDeg, float chromaMax, float tone);

// 从壁纸提取种子色（量化直方图 + 排除低彩度/过暗/过亮）。
Color SeedFromWallpaper(const WallpaperImage& img);

// 系统主题（浅色/深色）
bool SystemUsesDarkTheme();

struct Md3Theme {
    bool dark = false;
    Color seed{};
    Md3Colors colors{};

    // seed 与 dark 决定整套角色；重复调用是幂等的
    void Build(Color seedRgb, bool darkMode);
};

} // namespace vd
