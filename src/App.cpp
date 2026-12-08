// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/App.h"

#include "vd/Log.h"
#include "vd/Paths.h"
#include "vd/Process.h"
#include "vd/Settings.h"
#include "vd/ShellIcons.h"
#include "vd/Shortcuts.h"

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>

#include <chrono>
#include <cmath>

using xgui::Rect;

namespace vd {

App* App::instance_ = nullptr;

namespace {

const wchar_t* kClassName = L"XG_VD_Desktop";

} // namespace

int App::ClientW() const {
    if (!r_) return 0;
    return (int)r_->PixelSize().w;
}

int App::ClientH() const {
    if (!r_) return 0;
    return (int)r_->PixelSize().h;
}

float App::Scale() const { return r_ ? r_->Scale() : 1.f; }

bool App::Boot() {
    EnsureDataDirs();
    InitLog();
    VD_LOGI(L"Visual Desktop 启动");

    // settings.json：网格 / 主题
    settings_ = LoadSettings();
    if (gridOverride_) {
        if (overrideCols_ > 0) settings_.gridCols = overrideCols_;
        if (overrideRows_ > 0) settings_.gridRows = overrideRows_;
    }
    themeMode_ = settings_.themeMode;
    customSeed_ = settings_.themeSeed;

    msgTaskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");

    // 开始菜单里的两项（启动 + 设置）：没有就补上
    {
        const std::wstring lnk = StartMenuLaunchShortcutPath();
        if (!lnk.empty() && GetFileAttributesW(lnk.c_str()) == INVALID_FILE_ATTRIBUTES)
            InstallStartMenuLaunchShortcut();

        const std::wstring setLnk = StartMenuShortcutPath();
        if (!setLnk.empty() && GetFileAttributesW(setLnk.c_str()) == INVALID_FILE_ATTRIBUTES)
            InstallStartMenuShortcut();
    }

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &App::WndProc;
    wc.hInstance = inst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    if (!RegisterClassExW(&wc)) {
        VD_LOGE(L"RegisterClassEx 失败 err=%lu", GetLastError());
        return false;
    }

    if (!host_.Create(inst_, &App::WndProc, kClassName)) return false;

    EnsureWindow();
    if (!r_) return false;

    RefreshWallpaper(true);

    tray_.Create(host_.Window(), WM_APP + 1);

    // 记录当前 settings.json 的时间戳，之后有变化才重载
    CheckSettingsChanged();
    return true;
}

void App::EnsureWindow() {
    if (!host_.Window() || !IsWindow(host_.Window())) {
        VD_LOGW(L"窗口不存在，重建");
        r_.reset();
        viewReady_ = false;
        host_.Create(inst_, &App::WndProc, kClassName);
        if (!host_.Window()) return;
    }

    if (!r_) {
        r_ = std::make_unique<xgui::Renderer>();
        if (!r_->InitWindow(host_.Window(), true)) {
            VD_LOGE(L"渲染器初始化失败");
            r_.reset();
            return;
        }
        viewReady_ = false;
    }

    const SIZE sz = host_.ClientSize();
    if (sz.cx > 0 && sz.cy > 0) {
        r_->Resize(sz.cx, sz.cy, r_->Dpi());
    }

    if (!viewReady_) RebuildView();
}

void App::RebuildView() {
    if (!r_ || !r_->Ready()) return;

    const Rect cr = r_->ClientRect();
    view_.Init(r_.get(), &theme_);
    view_.SetGrid(settings_.gridCols, settings_.gridRows);
    view_.SetColumnMajor(settings_.columnMajor);
    view_.Resize(cr.w, cr.h, r_->Dpi());

    const WallpaperImage& w = wall_.ForMonitor(0);
    if (!w.bgra.empty() && w.w > 0 && w.h > 0) {
        const uint32_t handle = r_->AddImagePixels(w.bgra.data(), w.w, w.h);
        view_.SetWallpaper(handle, w.w, w.h, w.bgra.data());
    }

    // 源图取 96：渲染最大 80，缩下来才不糊
    const int iconPx = (int)(96.f * r_->Scale() + 0.5f);
    view_.SetItems(EnumerateDesktopItems(iconPx));

    viewReady_ = true;
    needRender_ = true;
    VD_LOGI(L"视图就绪 %dx%d dpi=%.1f", (int)cr.w, (int)cr.h, r_->Dpi());
}

void App::RefreshWallpaper(bool forceThemeRebuild) {
    if (!r_) return;

    HWND hide[1] = {host_.Window()};
    wall_.Refresh(hide, 1);

    const WallpaperImage& w = wall_.ForMonitor(0);
    if (!w.bgra.empty() && w.w > 0 && w.h > 0) {
        const uint32_t handle = r_->AddImagePixels(w.bgra.data(), w.w, w.h);
        view_.SetWallpaper(handle, w.w, w.h, w.bgra.data());
    }

    if (forceThemeRebuild) ApplyTheme();
    needRender_ = true;
}

void App::ApplyTheme() {
    const bool dark = SystemUsesDarkTheme();

    Color seed = Color::Hex(0xFF6750A4);
    if (themeMode_ == "custom") {
        seed = Color::Hex(customSeed_);
    } else {
        seed = SeedFromWallpaper(wall_.ForMonitor(0));
    }

    theme_.Build(seed, dark);
    view_.SetTheme(theme_);

    // 阴影配方跟明暗绑定，重建视图资源
    if (r_ && r_->Ready()) {
        view_.Init(r_.get(), &theme_);
    }
    needRender_ = true;

    VD_LOGI(L"主题应用完成 mode=%s dark=%d", themeMode_ == "custom" ? L"custom" : L"auto",
            dark ? 1 : 0);
}

void App::ReloadSettings() {
    settings_ = LoadSettings();
    themeMode_ = settings_.themeMode;
    customSeed_ = settings_.themeSeed;

    ApplyTheme();

    view_.SetGrid(settings_.gridCols, settings_.gridRows);
    view_.SetColumnMajor(settings_.columnMajor);
    view_.InvalidateLayout();
    needRender_ = true;

    VD_LOGI(L"设置已热重载：网格 %dx%d，%s填充", settings_.gridCols, settings_.gridRows,
            settings_.columnMajor ? L"列优先" : L"行优先");
}

void App::CheckSettingsChanged() {
    const DWORD now = GetTickCount();
    if (now - lastSettingsTick_ < 1000) return;
    lastSettingsTick_ = now;

    const std::wstring path = SettingsPath();
    if (path.empty()) return;

    WIN32_FILE_ATTRIBUTE_DATA fad = {};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
        VD_LOGW(L"[settings] 读不到时间戳 err=%lu", GetLastError());
        return;
    }

    const bool changed =
        !settingsStampValid_ ||
        CompareFileTime(&fad.ftLastWriteTime, &settingsStamp_) != 0;

    if (!changed) return;

    const bool first = !settingsStampValid_;
    settingsStamp_ = fad.ftLastWriteTime;
    settingsStampValid_ = true;
    if (first) {
        VD_LOGI(L"[settings] 记录时间戳 %08lX%08lX", fad.ftLastWriteTime.dwHighDateTime,
                fad.ftLastWriteTime.dwLowDateTime);
        return;
    }
    VD_LOGI(L"[settings] 检测到 settings.json 变更，热重载");
    ReloadSettings();
}

void App::Render() {
    if (!r_ || !r_->Ready() || !viewReady_) return;

    const Rect cr = r_->ClientRect();
    dl_.Reset();
    view_.Draw(dl_, cr);
    r_->InvalidateAll();
    r_->Draw(dl_, cr);
    r_->Present();
    needRender_ = false;
}

void App::OnDisplayChange() {
    if (!r_) return;
    const SIZE sz = host_.ClientSize();
    if (sz.cx > 0 && sz.cy > 0) {
        r_->Resize(sz.cx, sz.cy, r_->Dpi());
        const Rect cr = r_->ClientRect();
        view_.Resize(cr.w, cr.h, r_->Dpi());
    }
    RefreshWallpaper(true);
    needRender_ = true;
}

void App::OnSettingChange() {
    RefreshWallpaper(true);
    needRender_ = true;
}

LRESULT CALLBACK App::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    App* self = instance_;

    if (self && msg == self->msgTaskbarCreated_ && msg != 0) {
        VD_LOGW(L"收到 TaskbarCreated：explorer 重启了");
        self->lastEnsureTick_ = 0;
        self->tray_.ReAdd();
        return 0;
    }

    switch (msg) {
    case WM_APP + 1: {   // 托盘事件
        if (!self) return 0;
        const UINT ev = (UINT)LOWORD(lp);
        if (ev == WM_LBUTTONDBLCLK) {
            self->OpenSettingsWindow();
        } else if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU) {
            self->tray_.ShowMenu();
        }
        return 0;
    }

    case WM_APP + 2: {   // 托盘菜单命令
        if (!self) return 0;
        const int cmd = (int)wp;
        if (cmd == 1) self->OpenSettingsWindow();
        else if (cmd == 2) self->RefreshDesktopItems();
        else if (cmd == 3) self->Quit();
        return 0;
    }

    case WM_APP + 3:   // 设置窗口保存后通知重载
        if (self) self->ReloadSettings();
        return 0;

    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;

    case WM_LBUTTONDOWN: {
        if (!self) break;
        const float s = self->Scale();
        const float x = (float)GET_X_LPARAM(lp) / s;
        const float y = (float)GET_Y_LPARAM(lp) / s;
        self->lastMouseX_ = x;
        self->lastMouseY_ = y;
        self->lastMoveTick_ = GetTickCount();
        VD_LOGI(L"鼠标按下 %.0f,%.0f", x, y);
        self->dragging_ = self->view_.PointerDown(x, y);
        if (self->dragging_) SetCapture(hwnd);
        const int hit = self->view_.HitTestItem(x, y);
        if (hit >= 0) {
            const DesktopItem* it = self->view_.ItemAt(hit);
            if (it) {
                VD_LOGI(L"点击图标：%s", it->path.c_str());
                OpenItem(it->path);
            }
        }
        return 0;
    }

    case WM_MOUSEMOVE: {
        if (!self || !self->dragging_) break;
        const float s = self->Scale();
        const float x = (float)GET_X_LPARAM(lp) / s;
        const float y = (float)GET_Y_LPARAM(lp) / s;
        const DWORD now = GetTickCount();
        const float dt = (float)(now - self->lastMoveTick_) / 1000.f;
        self->lastMoveTick_ = now;
        self->view_.PointerMove(x, y, dt);
        self->lastMouseX_ = x;
        self->lastMouseY_ = y;
        self->needRender_ = true;
        return 0;
    }

    case WM_LBUTTONUP: {
        if (!self) break;
        if (self->dragging_) {
            const float s = self->Scale();
            self->view_.PointerUp((float)GET_X_LPARAM(lp) / s, (float)GET_Y_LPARAM(lp) / s);
            self->dragging_ = false;
            ReleaseCapture();
            self->needRender_ = true;
        }
        return 0;
    }

    case WM_SETTINGCHANGE:
        if (self) self->OnSettingChange();
        return 0;

    case WM_DISPLAYCHANGE:
        if (self) self->OnDisplayChange();
        return 0;

    case WM_TIMECHANGE:
    case WM_PAINT: {
        if (self) self->needRender_ = true;
        PAINTSTRUCT ps{};
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;

    case WM_ERASEBKGND:
        return 1;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void App::Shutdown() {
    tray_.Destroy();

    // 退出前把原生图标放回去，别把桌面留在空的
    RestoreNativeIcons();

    if (r_) r_.reset();
    host_.Destroy();
    viewReady_ = false;
    VD_LOGI(L"Visual Desktop 退出");
}

void App::RefreshDesktopItems() {
    if (!r_) return;
    const int iconPx = (int)(96.f * r_->Scale() + 0.5f);
    view_.SetItems(EnumerateDesktopItems(iconPx));
    needRender_ = true;
    VD_LOGI(L"桌面图标已刷新");
}

void App::OpenSettingsWindow() {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    const HINSTANCE r = ShellExecuteW(nullptr, L"open", path, L"--settings", nullptr, SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32) VD_LOGW(L"打开设置窗口失败 %ld", (long)(INT_PTR)r);
}

void App::Quit() {
    VD_LOGI(L"收到退出请求");
    running_ = false;
    if (host_.Window()) PostMessageW(host_.Window(), WM_QUIT, 0, 0);
    PostQuitMessage(0);
}

int App::Run(HINSTANCE inst, bool restoreMode) {
    (void)restoreMode;
    inst_ = inst;
    instance_ = this;

    if (!Boot()) {
        Shutdown();
        return 1;
    }

    auto last = std::chrono::steady_clock::now();
    DWORD lastEnsure = GetTickCount();

    while (running_) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running_ = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running_) break;

        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        if (dt > 0.1f) dt = 0.1f;   // 断点/卡顿后不要一次跳很远

        view_.Step(dt);

        // 设置窗保存后靠文件时间戳通知主实例（另一个进程，直接 PostMessage 到子窗口很难送达）
        CheckSettingsChanged();

        // 每 1.5 秒确认一次挂载状态（explorer 重启后自动重挂）
        const DWORD tick = GetTickCount();
        if (tick - lastEnsure > 1500) {
            lastEnsure = tick;
            const HostState st = host_.Ensure();
            if (st == HostState::NeedRebuild) {
                EnsureWindow();
            } else if (st == HostState::Reattached) {
                const SIZE sz = host_.ClientSize();
                if (r_ && sz.cx > 0) {
                    r_->Resize(sz.cx, sz.cy, r_->Dpi());
                    const Rect cr = r_->ClientRect();
                    view_.Resize(cr.w, cr.h, r_->Dpi());
                }
                needRender_ = true;
            } else {
                // WorkerW 尺寸可能变了（改分辨率/缩放）
                const SIZE sz = host_.ClientSize();
                if (r_ && sz.cx > 0 && ((int)r_->PixelSize().w != sz.cx || (int)r_->PixelSize().h != sz.cy)) {
                    r_->Resize(sz.cx, sz.cy, r_->Dpi());
                    const Rect cr = r_->ClientRect();
                    view_.Resize(cr.w, cr.h, r_->Dpi());
                    needRender_ = true;
                }
            }
        }

        if (needRender_ || view_.Animating()) Render();

        elapsed_ += dt;
        if (oneShot_ > 0.f && elapsed_ >= oneShot_) {
            VD_LOGW(L"--oneshot %.1fs 到点，自动退出", oneShot_);
            running_ = false;
        }

        MsgWaitForMultipleObjects(0, nullptr, FALSE, view_.Animating() ? 8 : 24, QS_ALLINPUT);
    }

    Shutdown();
    return 0;
}

} // namespace vd
