// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/Paths.h"

#include "vd/Log.h"

#include <windows.h>
#include <shlobj.h>

#include <string>

namespace vd {

namespace {

std::wstring Join(const std::wstring& a, const wchar_t* b) {
    std::wstring r = a;
    if (!r.empty() && r.back() != L'\\' && r.back() != L'/') r.push_back(L'\\');
    r += b;
    return r;
}

void EnsureTrailingTrim(std::wstring& s) {
    while (!s.empty() && (s.back() == L'\\' || s.back() == L'/')) s.pop_back();
}

} // namespace

const std::wstring& DataDir() {
    static std::wstring dir = [] {
        wchar_t* raw = nullptr;
        std::wstring base;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw)) && raw) {
            base = raw;
            CoTaskMemFree(raw);
        } else if (raw) {
            CoTaskMemFree(raw);
        }
        if (base.empty()) {
            wchar_t fallback[MAX_PATH] = {};
            if (GetEnvironmentVariableW(L"LOCALAPPDATA", fallback, MAX_PATH) && fallback[0])
                base = fallback;
        }
        EnsureTrailingTrim(base);
        if (base.empty()) base = L".";   // 极端情况下退到当前目录，至少不崩

        std::wstring r = Join(base, L"XGSTUDIO");
        r = Join(r, L"VisualDesktop");
        return r;
    }();
    return dir;
}

std::wstring LogsDir()    { return Join(DataDir(), L"logs"); }
std::wstring CacheDir()   { return Join(DataDir(), L"cache"); }
std::wstring InboxDir()   { return Join(DataDir(), L"Inbox"); }
std::wstring SettingsPath() { return Join(DataDir(), L"settings.json"); }
std::wstring LogFilePath()  { return Join(LogsDir(), L"visualdesktop.log"); }

bool EnsureDataDirs() {
    bool ok = true;
    for (const std::wstring& d : {DataDir(), LogsDir(), CacheDir(), InboxDir()}) {
        if (!CreateDirectoryW(d.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
            VD_LOGW(L"CreateDirectory 失败: %s (err=%lu)", d.c_str(), GetLastError());
            ok = false;
        }
    }
    return ok;
}

const wchar_t* SingleInstanceMutexName() { return L"Local\\XGSTUDIO.VisualDesktop"; }

} // namespace vd
