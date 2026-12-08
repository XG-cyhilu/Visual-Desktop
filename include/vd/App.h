// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "vd/DesktopHost.h"
#include "vd/DesktopView.h"
#include "vd/Md3Theme.h"
#include "vd/Settings.h"
#include "vd/Tray.h"
#include "vd/Wallpaper.h"

#include "xgui/DrawList.h"
#include "xgui/Renderer.h"

#include <memory>
#include <string>

namespace vd {

class App {
public:
    // restoreMode：--restore，只把原生图标恢复回去然后退出
    int Run(HINSTANCE inst, bool restoreMode);

    // --oneshot N：跑 N 秒后自动退出（真机验证用，避免把桌面留在被接管状态）
    void SetOneShot(float seconds) { oneShot_ = seconds; }

    // --cols N --rows N：临时覆盖 settings.json 里的网格（调试用）
    void SetGridOverride(int cols, int rows) {
        gridOverride_ = true;
        overrideCols_ = cols;
        overrideRows_ = rows;
    }

private:
    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);

    bool Boot();
    void Shutdown();

    void EnsureWindow();
    void RebuildView();
    void RefreshWallpaper(bool forceThemeRebuild);
    void ApplyTheme();
    void Render();
    void ReloadSettings();
    void RefreshDesktopItems();
    void OpenSettingsWindow();
    void Quit();

    void OnDisplayChange();
    void OnSettingChange();

    int ClientW() const;
    int ClientH() const;
    float Scale() const;

    HINSTANCE inst_ = nullptr;
    DesktopHost host_;
    std::unique_ptr<xgui::Renderer> r_;
    WallpaperService wall_;
    Md3Theme theme_;
    DesktopView view_;
    xgui::DrawList dl_;

    UINT msgTaskbarCreated_ = 0;

    bool running_ = true;
    bool viewReady_ = false;
    bool needRender_ = true;

    // 拖动状态
    bool dragging_ = false;
    float lastMouseX_ = 0.f;
    float lastMouseY_ = 0.f;
    DWORD lastMoveTick_ = 0;

    // 主题设置（settings.json）
    std::string themeMode_ = "auto";   // auto / custom
    uint32_t customSeed_ = 0xFF6750A4;

    AppSettings settings_{};
    bool gridOverride_ = false;
    int overrideCols_ = 12;
    int overrideRows_ = 6;

    Tray tray_;

    DWORD lastEnsureTick_ = 0;
    float oneShot_ = 0.f;
    float elapsed_ = 0.f;

    // settings.json 写入监视：设置窗是另一个进程，靠文件 mtime 触发热重载
    FILETIME settingsStamp_{};
    bool settingsStampValid_ = false;
    DWORD lastSettingsTick_ = 0;
    void CheckSettingsChanged();

    static App* instance_;
};

} // namespace vd
