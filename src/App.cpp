// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/App.h"

#include "vd/Log.h"
#include "vd/Paths.h"
#include "vd/ShellIcons.h"

#include "xgcfg/xgcfg.h"

#include <windows.h>
#include <windowsx.h>

#include <chrono>
#include <cmath>

using xgui::Rect;

namespace vd {

App* App::instance_ = nullptr;

namespace {

const wchar_t* kClassName = L"XG_VD_Desktop";

uint32_t ParseHexColor(const std::string& s, uint32_t fallback) {
    std::string v = s;
    if (!v.empty() && v[0] == '#') v.erase(0, 1);
    if (v.size() != 6 && v.size() != 8) return fallback;
    uint32_t out = 0;
    for (char c : v) {
        out <<= 4;
        if (c >= '0' && c <= '9') out |= (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') out |= (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') out |= (uint32_t)(c - 'A' + 10);
        else return fallback;
    }
    if (v.size() == 6) out |= 0xFF000000u;
    return out;
}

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

    // settings.json：主题模式与自定义种子色
    {
        xgcfg::Config cfg;
        if (cfg.Load(SettingsPath())) {
            themeMode_ = cfg.GetString("theme.mode", "auto");
            customSeed_ = ParseHexColor(cfg.GetString("theme.seed", "#6750A4"), 0xFF6750A4);
        } else {
            cfg.Set("theme.mode", xgcfg::Value("auto"));
            cfg.Set("theme.seed", xgcfg::Value("#6750A4"));
            cfg.SaveAs(SettingsPath());
        }
    }

    msgTaskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");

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
    view_.Resize(cr.w, cr.h, r_->Dpi());

    const WallpaperImage& w = wall_.ForMonitor(0);
    if (!w.bgra.empty() && w.w > 0 && w.h > 0) {
        const uint32_t handle = r_->AddImagePixels(w.bgra.data(), w.w, w.h);
        view_.SetWallpaper(handle, w.w, w.h, w.bgra.data());
    }

    const int iconPx = (int)(56.f * r_->Scale() + 0.5f);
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
        return 0;
    }

    switch (msg) {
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
    if (r_) r_.reset();
    host_.Destroy();
    viewReady_ = false;
    VD_LOGI(L"Visual Desktop 退出");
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
