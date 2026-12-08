// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/Log.h"

#include "vd/Paths.h"

#include <windows.h>

#include <cstdarg>
#include <string>

namespace vd {

namespace {

std::string WidenToUtf8(const wchar_t* s) {
    if (!s || !*s) return std::string();
    int need = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
    if (need <= 0) return std::string();
    std::string out((size_t)need - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s, -1, out.data(), need, nullptr, nullptr);
    return out;
}

} // namespace

void InitLog() {
    xglog::Config cfg;
    cfg.level = xglog::Level::Debug;
    cfg.fileLevel = xglog::Level::Trace;
    cfg.console = false;          // GUI 子系统没有控制台，开了也没用
    cfg.debugger = IsDebuggerPresent() != FALSE;
    cfg.file = true;
    cfg.dir = LogsDir();
    cfg.baseName = L"visualdesktop";
    cfg.maxFileBytes = 4ull << 20;
    cfg.maxFiles = 6;
    xglog::Init(cfg);
}

void LogfW(xglog::Level lv, const char* file, int line, const wchar_t* fmt, ...) {
    if (!fmt) return;

    wchar_t buf[2048];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(buf, _TRUNCATE, fmt, ap);
    va_end(ap);

    const std::string utf8 = WidenToUtf8(buf);
    xglog::Logf(lv, file, line, "%s", utf8.c_str());
}

} // namespace vd
