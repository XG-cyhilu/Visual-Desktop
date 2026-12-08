// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/App.h"
#include "vd/Log.h"
#include "vd/Paths.h"
#include "vd/Process.h"
#include "vd/Resources.h"
#include "vd/SettingsWindow.h"
#include "vd/Shortcuts.h"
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

    // 开始菜单项维护
    if (HasArg(L"--install-shortcut")) {
        const bool a = vd::InstallStartMenuLaunchShortcut();
        const bool b = vd::InstallStartMenuShortcut();
        wprintf_s(L"%s\n", (a && b) ? L"快捷方式已安装（启动 + 设置）" : L"快捷方式安装失败");
        vd::FinishProcess();
        return (a && b) ? 0 : 1;
    }
    if (HasArg(L"--remove-shortcut")) {
        vd::RemoveStartMenuShortcut();
        vd::FinishProcess();
        return 0;
    }

    // --settings：打开设置窗口（开始菜单里那一项就指向这里）
    if (HasArg(L"--settings")) {
        vd::SettingsWindow win;
        if (!win.Create(inst)) {
            VD_LOGE(L"设置窗口启动失败");
            vd::FinishProcess();
            return 2;
        }
        const int rc = win.Run();
        vd::FinishProcess();
        return rc;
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

    const std::wstring cols = ArgValue(L"--cols");
    const std::wstring rows = ArgValue(L"--rows");
    if (!cols.empty() || !rows.empty())
        app.SetGridOverride(cols.empty() ? 0 : _wtoi(cols.c_str()),
                            rows.empty() ? 0 : _wtoi(rows.c_str()));

    const int rc = app.Run(inst, false);

    ReleaseMutex(mutex);
    CloseHandle(mutex);
    vd::FinishProcess();
    return rc;
}
