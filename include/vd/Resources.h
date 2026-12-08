// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 品牌与命名常量。显示名与标识符分离（决策记录 §4）：
//   显示用 "XG STUDIO" / "Visual Desktop"，进路径/注册表/对象名一律 XGSTUDIO / VisualDesktop。

#pragma once

namespace vd {

#ifdef VD_PRODUCT_NAME
inline constexpr const wchar_t* kProductName = VD_PRODUCT_NAME;
#else
inline constexpr const wchar_t* kProductName = L"Visual Desktop";
#endif

inline constexpr const wchar_t* kStudioName = L"XG STUDIO";
inline constexpr const wchar_t* kProductFullName = L"XG STUDIO Visual Desktop";
inline constexpr const wchar_t* kCopyrightLine =
    L"Visual Desktop \u00b7 Copyright (C) 2026 XG STUDIO.";

} // namespace vd
