// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 离屏自检：不创建任何窗口，按给定分辨率画一帧桌面层并输出 PNG。
// 用法：
//   vd_check.exe [--size 1920x1080] [--dark] [--out <path>]
//
// 这台机器上不允许弹可见 GUI 验证，所以一切视觉确认都走这里。

#include "vd/AppCatalog.h"
#include "vd/DesktopView.h"
#include "vd/Log.h"
#include "vd/Md3Theme.h"
#include "vd/Paths.h"
#include "vd/Process.h"
#include "vd/ShellIcons.h"
#include "vd/Wallpaper.h"

#include "xgui/Renderer.h"

#include <windows.h>
#include <shellapi.h>

#include <string>

namespace {

int g_w = 1920;
int g_h = 1080;
bool g_dark = false;
bool g_apps = false;
bool g_rowmajor = false;
int g_cols = 0;   // 0 = 用默认 12
int g_rows = 0;   // 0 = 用默认 6
std::wstring g_out;

void ParseArgs() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return;

    for (int i = 1; i < argc; ++i) {
        if (_wcsicmp(argv[i], L"--dark") == 0) {
            g_dark = true;
        } else if (_wcsicmp(argv[i], L"--light") == 0) {
            g_dark = false;
        } else if (_wcsicmp(argv[i], L"--apps") == 0) {
            g_apps = true;
        } else if (_wcsicmp(argv[i], L"--rowmajor") == 0) {
            g_rowmajor = true;
        } else if (_wcsicmp(argv[i], L"--cols") == 0 && i + 1 < argc) {
            g_cols = _wtoi(argv[i + 1]);
            ++i;
        } else if (_wcsicmp(argv[i], L"--rows") == 0 && i + 1 < argc) {
            g_rows = _wtoi(argv[i + 1]);
            ++i;
        } else if (_wcsicmp(argv[i], L"--size") == 0 && i + 1 < argc) {
            swscanf_s(argv[i + 1], L"%dx%d", &g_w, &g_h);
            ++i;
        } else if (_wcsicmp(argv[i], L"--out") == 0 && i + 1 < argc) {
            g_out = argv[i + 1];
            ++i;
        }
    }

    LocalFree(argv);

    if (g_w < 320) g_w = 320;
    if (g_h < 240) g_h = 240;
}

} // namespace

int wmain() {
    ParseArgs();

    if (!vd::PrepareProcess()) return 2;

    // --apps：只验应用枚举，不渲染
    if (g_apps) {
        auto apps = vd::EnumerateShellApps(48);
        wprintf(L"共 %zu 个应用\n", apps.size());
        for (size_t i = 0; i < apps.size() && i < 40; ++i)
            wprintf(L"[%zu] %s  <%s>  %dx%d\n", i, apps[i].displayName.c_str(),
                    apps[i].aumid.c_str(), apps[i].iconW, apps[i].iconH);
        vd::FinishProcess();
        return 0;
    }

    xgui::Renderer r;
    if (!r.InitOffscreen(g_w, g_h, 96.f)) {
        VD_LOGE(L"离屏渲染器初始化失败");
        vd::FinishProcess();
        return 3;
    }

    vd::WallpaperService wall;
    wall.Refresh(nullptr, 0);

    const vd::WallpaperImage& w = wall.ForMonitor(0);
    uint32_t wallHandle = 0;
    if (!w.bgra.empty() && w.w > 0 && w.h > 0)
        wallHandle = r.AddImagePixels(w.bgra.data(), w.w, w.h);

    vd::Md3Theme theme;
    theme.Build(vd::SeedFromWallpaper(w), g_dark);

    vd::DesktopView view;
    view.Init(&r, &theme);
    view.SetColumnMajor(!g_rowmajor);
    if (g_cols > 0 || g_rows > 0) view.SetGrid(g_cols > 0 ? g_cols : 12, g_rows > 0 ? g_rows : 6);
    view.Resize((float)g_w, (float)g_h, 96.f);
    view.SetWallpaper(wallHandle, w.w, w.h, w.bgra.data());

    auto items = vd::EnumerateDesktopItems(56);
    const size_t itemCount = items.size();
    view.SetItems(std::move(items));

    xgui::DrawList dl;
    xgui::Rect cr = r.ClientRect();

    // 画两遍：Acrylic 取的是"本帧之前"的画面，第一遍先把底铺出来
    view.Draw(dl, cr);
    r.Draw(dl, cr);

    dl.Reset();
    view.Draw(dl, cr);
    r.Draw(dl, cr);

    if (g_out.empty()) {
        const std::wstring dir = vd::CacheDir();
        CreateDirectoryW(dir.c_str(), nullptr);
        wchar_t name[64];
        swprintf_s(name, 64, L"%dx%d-%s.png", g_w, g_h, g_dark ? L"dark" : L"light");
        g_out = dir + L"\\" + name;
    }

    if (!r.SavePng(g_out.c_str())) {
        VD_LOGE(L"PNG 输出失败: %s", g_out.c_str());
        vd::FinishProcess();
        return 4;
    }

    VD_LOGI(L"离屏渲染完成: %s（%d 页，%zu 个图标）", g_out.c_str(), view.PageCount(), itemCount);

    // 输出路径打到 stdout，方便脚本抓
    wprintf(L"%s\n", g_out.c_str());

    vd::FinishProcess();
    return 0;
}
