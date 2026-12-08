// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// main.cpp 与 vd_check 共用的进程级初始化。

#pragma once

#include <windows.h>

namespace vd {

// PerMonitorV2 + COM + 数据目录 + 日志。返回 false 表示环境不可用。
bool PrepareProcess();

// 进程退出前收尾
void FinishProcess();

// --restore：把原生桌面图标恢复出来（不改注册表，只是 ShowWindow）
bool RestoreNativeIcons();

} // namespace vd
