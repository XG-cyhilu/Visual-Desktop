// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 日志薄封装：XGLOG 只吃 char* 的 printf 格式串，而本项目里到处是宽字符路径，
// 所以这里统一收口成宽字符入口，内部格式化后转 UTF-8 交给 XGLOG。

#pragma once

#include "xglog/xglog.h"

namespace vd {

// 初始化（数据目录已就绪后调用）。重复调用无害。
void InitLog();

void LogfW(xglog::Level lv, const char* file, int line, const wchar_t* fmt, ...);

} // namespace vd

#define VD_LOGT(...) ::vd::LogfW(::xglog::Level::Trace, __FILE__, __LINE__, __VA_ARGS__)
#define VD_LOGD(...) ::vd::LogfW(::xglog::Level::Debug, __FILE__, __LINE__, __VA_ARGS__)
#define VD_LOGI(...) ::vd::LogfW(::xglog::Level::Info,  __FILE__, __LINE__, __VA_ARGS__)
#define VD_LOGW(...) ::vd::LogfW(::xglog::Level::Warn,  __FILE__, __LINE__, __VA_ARGS__)
#define VD_LOGE(...) ::vd::LogfW(::xglog::Level::Error, __FILE__, __LINE__, __VA_ARGS__)
#define VD_LOGF(...) ::vd::LogfW(::xglog::Level::Fatal, __FILE__, __LINE__, __VA_ARGS__)
