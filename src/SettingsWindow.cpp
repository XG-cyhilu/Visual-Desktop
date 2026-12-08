// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/SettingsWindow.h"

#include "vd/Log.h"
#include "vd/Wallpaper.h"

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>

#include <cmath>

using xgui::Color;
using xgui::Rect;

namespace vd {

namespace {

const wchar_t* kClass = L"XG_VD_Settings";

const uint32_t kSeeds[6] = {
    0xFF6750A4, 0xFF006A6A, 0xFF8B5000,
    0xFF7D5260, 0xFF386A20, 0xFF3E5F90,
};

} // namespace

uint32_t SettingsWindow::Text(const std::wstring& s, float size, int weight, int align,
                              bool ellipsis, float maxW) {
    if (!r_) return 0xFFFFFFFFu;
    xgui::TextSpec spec;
    spec.size = size;
    spec.weight = weight;
    spec.align = align;
    spec.ellipsis = ellipsis;
    return r_->AddText(s, spec, maxW);
}

bool SettingsWindow::Create(HINSTANCE inst) {
    inst_ = inst;
    s_ = LoadSettings();
    ApplyTheme();

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &SettingsWindow::WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;

    if (!RegisterClassExW(&wc)) {
        VD_LOGE(L"设置窗口注册失败 %lu", GetLastError());
        return false;
    }

    const int sw = GetSystemMetrics(SM_CXSCREEN);
    const int sh = GetSystemMetrics(SM_CYSCREEN);

    hwnd_ = CreateWindowExW(WS_EX_APPWINDOW, kClass, L"Visual Desktop 设置", WS_POPUP,
                            (sw - (int)w_) / 2, (sh - (int)h_) / 2, (int)w_, (int)h_,
                            nullptr, nullptr, inst, this);
    if (!hwnd_) {
        VD_LOGE(L"设置窗口创建失败 %lu", GetLastError());
        return false;
    }

    r_ = std::make_unique<xgui::Renderer>();
    if (!r_->InitWindow(hwnd_, true)) {
        VD_LOGE(L"设置窗口渲染器初始化失败");
        return false;
    }
    dpi_ = r_->Dpi();

    DWORD corner = 2;   // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd_, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &corner, sizeof(corner));

    Layout();
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);

    // 从开始菜单点开时也要抢到前台（QQ 之类常驻前台的窗口会挡住）
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetWindowPos(hwnd_, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    SetForegroundWindow(hwnd_);

    VD_LOGI(L"设置窗口已显示 %dx%d dpi=%.1f", (int)w_, (int)h_, dpi_);
    return true;
}

int SettingsWindow::Run() {
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

LRESULT CALLBACK SettingsWindow::WndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_NCCREATE) {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        SettingsWindow* self = (SettingsWindow*)cs->lpCreateParams;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)self);
        if (self) self->hwnd_ = h;
        return DefWindowProcW(h, m, wp, lp);
    }
    SettingsWindow* self = (SettingsWindow*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (!self) return DefWindowProcW(h, m, wp, lp);
    return self->Handle(h, m, wp, lp);
}

void SettingsWindow::ApplyTheme() {
    WallpaperService wall;
    wall.Refresh(nullptr, 0);
    const WallpaperImage& img = wall.ForMonitor(0);
    theme_.Build(SeedFromWallpaper(img), SystemUsesDarkTheme());
}

void SettingsWindow::Layout() {
    const float m = 32.f;
    w_ = 760.f;
    h_ = 620.f;

    close_ = {w_ - 56.f, 10.f, 40.f, 40.f};

    cardGrid_ = {m, 72.f, w_ - m * 2.f, 262.f};
    cardTheme_ = {m, cardGrid_.y + cardGrid_.h + 16.f, w_ - m * 2.f, 176.f};

    const float rowH = 56.f;
    const float firstY = cardGrid_.y + 56.f;
    const float btn = 34.f;
    const float right = cardGrid_.x + cardGrid_.w - 28.f;

    colPlus_ = {right - btn, firstY + (rowH - btn) * 0.5f, btn, btn};
    colMinus_ = {colPlus_.x - 52.f - btn, colPlus_.y, btn, btn};

    rowPlus_ = {right - btn, firstY + rowH + (rowH - btn) * 0.5f, btn, btn};
    rowMinus_ = {rowPlus_.x - 52.f - btn, rowPlus_.y, btn, btn};

    const float segW = 132.f, segH = 36.f;
    fillRow_ = {right - segW, firstY + rowH * 2.f + (rowH - segH) * 0.5f, segW, segH};
    fillColumn_ = {fillRow_.x - segW, fillRow_.y, segW, segH};

    const float ty = cardTheme_.y + 56.f;
    themeCustom_ = {right - segW, ty, segW, segH};
    themeAuto_ = {themeCustom_.x - segW - 4.f, ty, segW, segH};

    const float sw = 40.f;
    const float sy = ty + 52.f;
    for (int i = 0; i < 6; ++i)
        seed_[i] = {right - (float)(6 - i) * (sw + 12.f) + 12.f, sy, sw, sw};

    const float bw = 108.f, bh = 40.f;
    save_ = {w_ - m - bw, h_ - 24.f - bh, bw, bh};
    cancel_ = {save_.x - bw - 12.f, save_.y, bw, bh};
}

void SettingsWindow::Render() {
    if (!r_) return;

    const Rect cr = r_->ClientRect();
    dl_.Reset();
    const Md3Colors& c = theme_.colors;

    dl_.FillRect(Rect(0.f, 0.f, cr.w, cr.h), c.surface);

    // 顶部
    dl_.Text(Text(L"Visual Desktop 设置", 14.f, 500),
             Rect(32.f, 18.f, 400.f, 28.f), c.onSurface);
    dl_.FillRound(close_, 8.f, c.surfaceContainerHigh);
    dl_.Text(Text(L"\u2715", 13.f, 400, 1, false, 40.f), close_, c.onSurfaceVariant);

    // ---- 卡片 1：桌面网格 ----
    dl_.FillRound(cardGrid_, 20.f, c.surfaceContainerLow);
    dl_.Text(Text(L"桌面网格", 15.f, 600),
             Rect(cardGrid_.x + 28.f, cardGrid_.y + 18.f, 300.f, 26.f), c.onSurface);

    const float rowH = 56.f;
    const float firstY = cardGrid_.y + 56.f;
    const float labelY0 = firstY + rowH * 0.5f - 9.f;

    // 列数
    dl_.Text(Text(L"每页列数", 13.f, 400),
             Rect(cardGrid_.x + 28.f, labelY0, 200.f, 22.f), c.onSurfaceVariant);
    dl_.FillRound(colMinus_, 17.f, c.surfaceContainerHigh);
    dl_.Text(Text(L"\u2212", 14.f, 400, 1, false, 34.f), colMinus_, c.onSurface);
    dl_.FillRound(colPlus_, 17.f, c.surfaceContainerHigh);
    dl_.Text(Text(L"+", 14.f, 400, 1, false, 34.f), colPlus_, c.onSurface);
    {
        wchar_t buf[16];
        swprintf_s(buf, 16, L"%d", s_.gridCols);
        dl_.Text(Text(buf, 15.f, 500, 1, false, 44.f),
                 Rect(colMinus_.x + colMinus_.w + 4.f, colMinus_.y, 44.f, colMinus_.h), c.onSurface);
    }

    // 行数
    dl_.Text(Text(L"每页行数", 13.f, 400),
             Rect(cardGrid_.x + 28.f, labelY0 + rowH, 200.f, 22.f), c.onSurfaceVariant);
    dl_.FillRound(rowMinus_, 17.f, c.surfaceContainerHigh);
    dl_.Text(Text(L"\u2212", 14.f, 400, 1, false, 34.f), rowMinus_, c.onSurface);
    dl_.FillRound(rowPlus_, 17.f, c.surfaceContainerHigh);
    dl_.Text(Text(L"+", 14.f, 400, 1, false, 34.f), rowPlus_, c.onSurface);
    {
        wchar_t buf[16];
        swprintf_s(buf, 16, L"%d", s_.gridRows);
        dl_.Text(Text(buf, 15.f, 500, 1, false, 44.f),
                 Rect(rowMinus_.x + rowMinus_.w + 4.f, rowMinus_.y, 44.f, rowMinus_.h), c.onSurface);
    }

    // 填充方向
    dl_.Text(Text(L"填充方向", 13.f, 400),
             Rect(cardGrid_.x + 28.f, labelY0 + rowH * 2.f, 200.f, 22.f), c.onSurfaceVariant);
    {
        dl_.FillRound(Rect(fillColumn_.x - 4.f, fillRow_.y - 4.f,
                           fillRow_.x + fillRow_.w - fillColumn_.x + 8.f, fillRow_.h + 8.f),
                      12.f, c.surfaceContainerHigh);
        if (s_.columnMajor) dl_.FillRound(fillColumn_, 10.f, c.primaryContainer);
        dl_.Text(Text(L"列优先", 12.f, 500, 1, false, fillColumn_.w), fillColumn_,
                 s_.columnMajor ? c.onPrimaryContainer : c.onSurfaceVariant);
        if (!s_.columnMajor) dl_.FillRound(fillRow_, 10.f, c.primaryContainer);
        dl_.Text(Text(L"行优先", 12.f, 500, 1, false, fillRow_.w), fillRow_,
                 s_.columnMajor ? c.onSurfaceVariant : c.onPrimaryContainer);
    }

    // ---- 卡片 2：主题 ----
    dl_.FillRound(cardTheme_, 20.f, c.surfaceContainerLow);
    dl_.Text(Text(L"主题", 15.f, 600),
             Rect(cardTheme_.x + 28.f, cardTheme_.y + 18.f, 300.f, 26.f), c.onSurface);

    const float ty = cardTheme_.y + 56.f;
    dl_.Text(Text(L"主色来源", 13.f, 400),
             Rect(cardTheme_.x + 28.f, ty + themeAuto_.h * 0.5f - 9.f, 200.f, 22.f),
             c.onSurfaceVariant);
    {
        dl_.FillRound(Rect(themeAuto_.x - 4.f, themeAuto_.y - 4.f,
                           themeCustom_.x + themeCustom_.w - themeAuto_.x + 8.f, themeAuto_.h + 8.f),
                      12.f, c.surfaceContainerHigh);
        const bool custom = s_.themeMode == "custom";
        if (!custom) dl_.FillRound(themeAuto_, 10.f, c.primaryContainer);
        dl_.Text(Text(L"自动", 12.f, 500, 1, false, themeAuto_.w), themeAuto_,
                 custom ? c.onSurfaceVariant : c.onPrimaryContainer);
        if (custom) dl_.FillRound(themeCustom_, 10.f, c.primaryContainer);
        dl_.Text(Text(L"自定义", 12.f, 500, 1, false, themeCustom_.w), themeCustom_,
                 custom ? c.onPrimaryContainer : c.onSurfaceVariant);
    }

    // 色板
    for (int i = 0; i < 6; ++i) {
        const Color sc = Color::Hex(kSeeds[i]);
        const bool on = s_.themeMode == "custom" &&
                        (s_.themeSeed & 0x00FFFFFFu) == (kSeeds[i] & 0x00FFFFFFu);
        dl_.FillRound(seed_[i], 20.f, sc);
        if (on) {
            dl_.FillRound(Rect(seed_[i].x - 4.f, seed_[i].y - 4.f, seed_[i].w + 8.f, seed_[i].h + 8.f),
                          24.f, c.primary);
            dl_.FillRound(seed_[i], 20.f, sc);
        }
    }

    dl_.Text(Text(s_.themeMode == "custom" ? L"选一个主色，整套色彩角色由它推导"
                                          : L"跟随壁纸自动提取", 12.f, 400),
             Rect(cardTheme_.x + 28.f, seed_[0].y + 56.f, 420.f, 20.f), c.onSurfaceVariant);

    // ---- 底部 ----
    dl_.FillRound(cancel_, 20.f, c.surfaceContainerHigh);
    dl_.Text(Text(L"取消", 13.f, 500, 1, false, cancel_.w), cancel_, c.onSurface);
    dl_.FillRound(save_, 20.f, c.primary);
    dl_.Text(Text(L"保存", 13.f, 600, 1, false, save_.w), save_, c.onPrimary);

    r_->Draw(dl_, cr);
    r_->Present();
    dirty_ = false;
}

void SettingsWindow::Save() {
    if (!SaveSettings(s_)) {
        VD_LOGW(L"设置保存失败");
        return;
    }
    VD_LOGI(L"设置已保存：网格 %dx%d，%s填充，主题 %hs", s_.gridCols, s_.gridRows,
            s_.columnMajor ? L"列优先" : L"行优先", s_.themeMode.c_str());

    HWND mainWnd = FindWindowW(L"XG_VD_Desktop", nullptr);
    if (mainWnd) {
        PostMessageW(mainWnd, WM_APP + 3, 0, 0);
        VD_LOGI(L"已通知主实例重载设置");
    }

    DestroyWindow(hwnd_);
}

SettingsWindow::Hit SettingsWindow::HitTest(float x, float y) const {
    if (close_.Has(x, y)) return kClose;
    if (colMinus_.Has(x, y)) return kColMinus;
    if (colPlus_.Has(x, y)) return kColPlus;
    if (rowMinus_.Has(x, y)) return kRowMinus;
    if (rowPlus_.Has(x, y)) return kRowPlus;
    if (fillColumn_.Has(x, y)) return kFillColumn;
    if (fillRow_.Has(x, y)) return kFillRow;
    if (themeAuto_.Has(x, y)) return kThemeAuto;
    if (themeCustom_.Has(x, y)) return kThemeCustom;
    for (int i = 0; i < 6; ++i)
        if (seed_[i].Has(x, y)) return (Hit)((int)kSeed0 + i);
    if (cancel_.Has(x, y)) return kCancel;
    if (save_.Has(x, y)) return kSave;
    return kNone;
}

void SettingsWindow::OnClick(Hit h) {
    switch (h) {
    case kClose:
    case kCancel:
        DestroyWindow(hwnd_);
        return;
    case kSave:
        Save();
        return;
    case kColMinus: s_.gridCols = (std::max)(1, s_.gridCols - 1); break;
    case kColPlus:  s_.gridCols = (std::min)(16, s_.gridCols + 1); break;
    case kRowMinus: s_.gridRows = (std::max)(1, s_.gridRows - 1); break;
    case kRowPlus:  s_.gridRows = (std::min)(10, s_.gridRows + 1); break;
    case kFillColumn: s_.columnMajor = true; break;
    case kFillRow:    s_.columnMajor = false; break;
    case kThemeAuto:  s_.themeMode = "auto"; break;
    case kThemeCustom:
        s_.themeMode = "custom";
        break;
    default:
        if ((int)h >= (int)kSeed0 && (int)h < (int)kSeed0 + 6) {
            s_.themeMode = "custom";
            s_.themeSeed = kSeeds[(int)h - (int)kSeed0];
        }
        break;
    }
    dirty_ = true;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

LRESULT SettingsWindow::Handle(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        Render();
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN: {
        const float sc = r_ ? r_->Scale() : 1.f;
        const float x = (float)GET_X_LPARAM(lp) / sc;
        const float y = (float)GET_Y_LPARAM(lp) / sc;
        OnClick(HitTest(x, y));
        return 0;
    }
    case WM_NCHITTEST: {
        const LRESULT base = DefWindowProcW(h, m, wp, lp);
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(h, &pt);
        if (pt.y < 56 && base == HTCLIENT && !close_.Has((float)pt.x, (float)pt.y)) return HTCAPTION;
        return base;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            DestroyWindow(h);
            return 0;
        }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

} // namespace vd
