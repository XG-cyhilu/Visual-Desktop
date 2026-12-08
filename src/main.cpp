// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/App.h"
#include "vd/Log.h"
#include "vd/Paths.h"
#include "vd/Process.h"
#include "vd/Resources.h"
#include "vd/Version.h"

#include <windows.h>
#include <shellapi.h>

#include <string>

namespace {

bool HasArg(const wchar_t* want) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool found = false;
    for (int i = 1; argv && i < argc; ++i) {
        if (_wcsicmp(argv[i], want) == 0) {
            found = true;
            break;
        }
    }
    if (argv) LocalFree(argv);
    return found;
}

std::wstring ArgValue(const wchar_t* key) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring v;
    for (int i = 1; argv && i + 1 < argc; ++i) {
        if (_wcsicmp(argv[i], key) == 0) {
            v = argv[i + 1];
            break;
        }
    }
    if (argv) LocalFree(argv);
    return v;
}

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int) {
    if (!vd::PrepareProcess()) return 1;

    wchar_t version[64] = {};
    vd::FormatVersion(vd::kVersion, version, 64);
    VD_LOGI(L"%s %s 启动", vd::kProductFullName, version);

    // --probe：只探测桌面宿主结构，不创建任何窗口，不改图标可见性
    if (HasArg(L"--probe")) {
        vd::DesktopHost::Probe();
        vd::FinishProcess();
        return 0;
    }

    // --restore：只把原生桌面图标放回去，然后退出（不创建桌面层）
    if (HasArg(L"--restore")) {
        vd::RestoreNativeIcons();
        vd::FinishProcess();
        return 0;
    }

    HANDLE mutex = CreateMutexW(nullptr, TRUE, vd::SingleInstanceMutexName());
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        VD_LOGW(L"已有实例在运行，本次启动退出");
        if (mutex) CloseHandle(mutex);
        vd::FinishProcess();
        return 0;
    }

    vd::App app;
    const std::wstring oneshot = ArgValue(L"--oneshot");
    if (!oneshot.empty()) app.SetOneShot((float)_wtof(oneshot.c_str()));
    const int rc = app.Run(inst, false);

    ReleaseMutex(mutex);
    CloseHandle(mutex);
    vd::FinishProcess();
    return rc;
}
