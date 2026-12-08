// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 设置窗口：Fluent 2 / Win11 设置页形态。
//   * 窗口底 = 壁纸缩略 → 模糊 → 与底色混合（自绘 Mica，不依赖 DWM）
//   * 分组卡片 8px 圆角，行高 56，主标题 14 / 说明 12
//   * 强调色跟壁纸走（对应的就是 Win11「从背景自动选取强调色」）

#include "vd/SettingsWindow.h"

#include "vd/Log.h"
#include "vd/Wallpaper.h"

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <vector>

using xgui::Color;
using xgui::Rect;

namespace vd {

namespace {

const wchar_t* kClass = L"XG_VD_Settings";

const uint32_t kSeeds[6] = {
    0xFF6750A4, 0xFF006A6A, 0xFF8B5000,
    0xFF7D5260, 0xFF386A20, 0xFF3E5F90,
};

// dl_.Text 是把文本顶对齐画在矩形里的，居中文本必须自己把行盒挪到垂直中间，
// 否则字会贴在控件上边缘（按钮里看起来就是“文字偏上”）。
Rect VCenter(const Rect& box, float fontSize, float lineFactor = 1.32f) {
    const float lh = fontSize * lineFactor;
    return Rect(box.x, box.y + (box.h - lh) * 0.5f, box.w, lh);
}

// 盒式模糊（缩略图很小，够用）
void BoxBlur(std::vector<uint8_t>& px, int w, int h, int r) {
    if (r < 1 || w < 2 || h < 2) return;
    std::vector<uint8_t> tmp(px.size(), 0);

    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                int sum[4] = {0, 0, 0, 0}, n = 0;
                for (int k = -r; k <= r; ++k) {
                    const int xx = (std::min)(w - 1, (std::max)(0, x + k));
                    const size_t i = ((size_t)y * w + xx) * 4;
                    for (int c = 0; c < 4; ++c) sum[c] += px[i + c];
                    ++n;
                }
                const size_t o = ((size_t)y * w + x) * 4;
                for (int c = 0; c < 4; ++c) tmp[o + c] = (uint8_t)(sum[c] / n);
            }
        }
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                int sum[4] = {0, 0, 0, 0}, n = 0;
                for (int k = -r; k <= r; ++k) {
                    const int yy = (std::min)(h - 1, (std::max)(0, y + k));
                    const size_t i = ((size_t)yy * w + x) * 4;
                    for (int c = 0; c < 4; ++c) sum[c] += tmp[i + c];
                    ++n;
                }
                const size_t o = ((size_t)y * w + x) * 4;
                for (int c = 0; c < 4; ++c) px[o + c] = (uint8_t)(sum[c] / n);
            }
        }
    }
}

} // namespace

uint32_t SettingsWindow::Text(const std::wstring& s, float size, int weight, int align,
                              bool ellipsis, float maxW) {
    if (!r_) return 0xFFFFFFFFu;
    xgui::TextSpec spec;
    spec.family = L"Segoe UI Variable Text";
    spec.size = size;
    spec.weight = weight;
    spec.align = align;
    spec.ellipsis = ellipsis;
    return r_->AddText(s, spec, maxW);
}

bool SettingsWindow::Create(HINSTANCE inst) {
    inst_ = inst;
    s_ = LoadSettings();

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

    ApplyTheme();
    Layout();
    BuildBackdrop();

    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);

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

    const bool dark = SystemUsesDarkTheme();
    theme_.Build(SeedFromWallpaper(img), dark);

    // Fluent 强调色：取壁纸种子色的 hue，重新定 L/C。浅色用 0.56，深色用 0.74。
    const Oklch o = ToOklch(theme_.seed);
    accent_ = FromOklch({dark ? 0.74f : 0.56f, 0.13f, o.H});
    accentText_ = dark ? Color::White(1.f) : Color::White(1.f);

    if (dark) {
        bg_ = Color::Hex(0xFF202020);
        card_ = Color::White(0.045f);
        cardBorder_ = Color::White(0.07f);
        text_ = Color::White(1.f);
        textSecondary_ = Color::White(0.60f);
        controlBg_ = Color::White(0.06f);
        controlBorder_ = Color::White(0.08f);
    } else {
        bg_ = Color::Hex(0xFFF3F3F3);
        card_ = Color::White(0.70f);
        cardBorder_ = Color::Black(0.06f);
        text_ = Color::Black(0.90f);
        textSecondary_ = Color::Black(0.60f);
        controlBg_ = Color::White(0.70f);
        controlBorder_ = Color::Black(0.06f);
    }
}

void SettingsWindow::BuildBackdrop() {
    if (!r_ || !r_->Ready()) return;

    WallpaperService wall;
    wall.Refresh(nullptr, 0);
    const WallpaperImage& img = wall.ForMonitor(0);
    if (img.bgra.empty() || img.w <= 0 || img.h <= 0) return;

    const int tw = 96;
    const int th = (std::max)(8, (int)((float)img.h * tw / (float)img.w));

    bgThumb_.assign((size_t)tw * th * 4, 0);
    for (int y = 0; y < th; ++y) {
        const int sy = (int)((float)y * img.h / th);
        for (int x = 0; x < tw; ++x) {
            const int sx = (int)((float)x * img.w / tw);
            const size_t di = ((size_t)y * tw + x) * 4;
            const size_t si = ((size_t)sy * img.w + sx) * 4;
            bgThumb_[di + 0] = img.bgra[si + 0];
            bgThumb_[di + 1] = img.bgra[si + 1];
            bgThumb_[di + 2] = img.bgra[si + 2];
            bgThumb_[di + 3] = 255;
        }
    }

    BoxBlur(bgThumb_, tw, th, 5);

    const bool dark = theme_.dark;
    const float k = 0.12f;
    const uint8_t base = dark ? 32 : 243;
    for (size_t i = 0; i < bgThumb_.size(); i += 4) {
        for (int c = 0; c < 3; ++c) {
            const float v = bgThumb_[i + c] * k + (float)base * (1.f - k);
            bgThumb_[i + c] = (uint8_t)(std::min)(255.f, (std::max)(0.f, v));
        }
        bgThumb_[i + 3] = 255;
    }

    bgW_ = tw;
    bgH_ = th;
    bgImage_ = r_->AddImagePixels(bgThumb_.data(), tw, th);
}

void SettingsWindow::Layout() {
    const float pad = 28.f;
    w_ = 760.f;
    h_ = 600.f;

    close_ = {w_ - pad - 32.f, 8.f, 32.f, 32.f};

    const float cw = w_ - pad * 2.f;
    cardGrid_ = {pad, 66.f, cw, 224.f};
    cardTheme_ = {pad, cardGrid_.y + cardGrid_.h + 16.f, cw, 172.f};

    const float right = pad + cw - 16.f;
    const float rowH = 56.f;
    const float firstY = cardGrid_.y + 46.f;

    const float btn = 32.f;
    colPlus_ = {right - btn, firstY + (rowH - btn) * 0.5f, btn, btn};
    colMinus_ = {colPlus_.x - 44.f - btn, colPlus_.y, btn, btn};

    rowPlus_ = {right - btn, firstY + rowH + (rowH - btn) * 0.5f, btn, btn};
    rowMinus_ = {rowPlus_.x - 44.f - btn, rowPlus_.y, btn, btn};

    const float ry = firstY + rowH * 2.f + (rowH - 32.f) * 0.5f;
    fillRow_ = {right - 130.f, ry, 130.f, 32.f};
    fillColumn_ = {fillRow_.x - 130.f, ry, 130.f, 32.f};

    const float ty = cardTheme_.y + 46.f;
    themeCustom_ = {right - 116.f, ty + (rowH - 32.f) * 0.5f, 116.f, 32.f};
    themeAuto_ = {themeCustom_.x - 132.f, themeCustom_.y, 132.f, 32.f};

    const float sw = 28.f;
    const float sy = cardTheme_.y + 46.f + rowH + 16.f;
    for (int i = 0; i < 6; ++i)
        seed_[i] = {right - (float)(6 - i) * (sw + 10.f) + 10.f, sy, sw, sw};

    const float bw = 96.f, bh = 32.f;
    save_ = {w_ - pad - bw, h_ - 20.f - bh, bw, bh};
    cancel_ = {save_.x - bw - 8.f, save_.y, bw, bh};
}

void SettingsWindow::Render() {
    if (!r_) return;

    const Rect cr = r_->ClientRect();
    dl_.Reset();

    if (bgImage_ != 0xFFFFFFFFu) dl_.Bitmap(bgImage_, Rect(0.f, 0.f, cr.w, cr.h), 0.f);
    else dl_.FillRect(Rect(0.f, 0.f, cr.w, cr.h), bg_);

    // 标题栏
    dl_.Text(Text(L"Visual Desktop 设置", 14.f, 600, 0, false, 400.f),
             Rect(28.f, 16.f, 400.f, 22.f), text_);
    dl_.Text(Text(L"\u2715", 12.f, 400, 1, false, close_.w), VCenter(close_, 12.f), textSecondary_);

    // 卡片底 + 标题
    auto card = [&](const R& box, const wchar_t* title) {
        dl_.FillRound(box, 8.f, card_);
        dl_.Text(Text(title, 12.f, 600, 0, false, box.w - 32.f),
                 Rect(box.x + 16.f, box.y + 14.f, box.w - 32.f, 18.f), textSecondary_);
    };

    auto label = [&](float x, float y, const wchar_t* main, const wchar_t* sub) {
        dl_.Text(Text(main, 14.f, 400, 0, false, 340.f), Rect(x, y, 340.f, 20.f), text_);
        if (sub && sub[0])
            dl_.Text(Text(sub, 12.f, 400, 0, false, 380.f), Rect(x, y + 20.f, 380.f, 16.f),
                     textSecondary_);
    };

    auto divider = [&](const R& box, float y) {
        dl_.FillRect(Rect(box.x + 16.f, y, box.w - 32.f, 1.f), cardBorder_);
    };

    auto radio = [&](const R& box, const wchar_t* text, bool on) {
        const float d = 16.f;
        const float cy = box.y + box.h * 0.5f;
        dl_.FillRound(Rect(box.x, cy - d * 0.5f, d, d), d * 0.5f, controlBg_);
        if (on) {
            dl_.FillRound(Rect(box.x + 3.5f, cy - d * 0.5f + 3.5f, d - 7.f, d - 7.f),
                          (d - 7.f) * 0.5f, accent_);
        }
        dl_.Text(Text(text, 13.f, 400, 0, false, box.w - 22.f),
                 VCenter(Rect(box.x + 22.f, box.y, box.w - 22.f, box.h), 13.f), text_);
    };

    // ---- 卡片 1：桌面 ----
    card(cardGrid_, L"桌面");
    {
        const float x = cardGrid_.x + 16.f;
        const float rowH = 56.f;
        const float y0 = cardGrid_.y + 46.f;

        label(x, y0 + 8.f, L"每页列数", L"每页横向放几个图标");
        dl_.FillRound(colMinus_, 4.f, controlBg_);
        dl_.Text(Text(L"\u2212", 13.f, 400, 1, false, colMinus_.w), VCenter(colMinus_, 13.f), text_);
        dl_.FillRound(colPlus_, 4.f, controlBg_);
        dl_.Text(Text(L"+", 13.f, 400, 1, false, colPlus_.w), VCenter(colPlus_, 13.f), text_);
        {
            wchar_t buf[16];
            swprintf_s(buf, 16, L"%d", s_.gridCols);
            dl_.Text(Text(buf, 14.f, 400, 1, false, 44.f),
                     VCenter(Rect(colMinus_.x + colMinus_.w, colMinus_.y, 44.f, colMinus_.h), 14.f),
                     text_);
        }

        divider(cardGrid_, y0 + rowH);

        label(x, y0 + rowH + 8.f, L"每页行数", L"每页纵向放几个图标");
        dl_.FillRound(rowMinus_, 4.f, controlBg_);
        dl_.Text(Text(L"\u2212", 13.f, 400, 1, false, rowMinus_.w), VCenter(rowMinus_, 13.f), text_);
        dl_.FillRound(rowPlus_, 4.f, controlBg_);
        dl_.Text(Text(L"+", 13.f, 400, 1, false, rowPlus_.w), VCenter(rowPlus_, 13.f), text_);
        {
            wchar_t buf[16];
            swprintf_s(buf, 16, L"%d", s_.gridRows);
            dl_.Text(Text(buf, 14.f, 400, 1, false, 44.f),
                     VCenter(Rect(rowMinus_.x + rowMinus_.w, rowMinus_.y, 44.f, rowMinus_.h), 14.f),
                     text_);
        }

        divider(cardGrid_, y0 + rowH * 2.f);

        label(x, y0 + rowH * 2.f + 8.f, L"填充方向", L"先往下排还是先往右排");
        radio(fillColumn_, L"列优先", s_.columnMajor);
        radio(fillRow_, L"行优先", !s_.columnMajor);
    }

    // ---- 卡片 2：个性化 ----
    card(cardTheme_, L"个性化");
    {
        const float x = cardTheme_.x + 16.f;
        const float rowH = 56.f;

        label(x, cardTheme_.y + 52.f, L"强调色", L"跟随壁纸，或自己挑一个");
        const bool custom = s_.themeMode == "custom";
        radio(themeAuto_, L"壁纸提取", !custom);
        radio(themeCustom_, L"自定义", custom);

        for (int i = 0; i < 6; ++i) {
            const Color sc = Color::Hex(kSeeds[i]);
            const bool on = custom && (s_.themeSeed & 0x00FFFFFFu) == (kSeeds[i] & 0x00FFFFFFu);
            if (on) {
                dl_.FillRound(Rect(seed_[i].x - 2.f, seed_[i].y - 2.f, seed_[i].w + 4.f,
                                   seed_[i].h + 4.f), 6.f, accent_);
            }
            dl_.FillRound(seed_[i], 4.f, sc);
        }
    }

    // ---- 底部 ----
    dl_.FillRound(cancel_, 4.f, controlBg_);
    dl_.Text(Text(L"取消", 12.f, 400, 1, false, cancel_.w), VCenter(cancel_, 12.f), text_);
    dl_.FillRound(save_, 4.f, accent_);
    dl_.Text(Text(L"保存", 12.f, 600, 1, false, save_.w), VCenter(save_, 12.f), accentText_);

    r_->Draw(dl_, cr);
    r_->Present();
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
    case kThemeCustom: s_.themeMode = "custom"; break;
    default:
        if ((int)h >= (int)kSeed0 && (int)h < (int)kSeed0 + 6) {
            s_.themeMode = "custom";
            s_.themeSeed = kSeeds[(int)h - (int)kSeed0];
        }
        break;
    }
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
        SetCapture(h);
        const float sc = r_ ? r_->Scale() : 1.f;
        const float x = (float)GET_X_LPARAM(lp) / sc;
        const float y = (float)GET_Y_LPARAM(lp) / sc;
        OnClick(HitTest(x, y));
        ReleaseCapture();
        return 0;
    }
    case WM_NCHITTEST: {
        const LRESULT base = DefWindowProcW(h, m, wp, lp);
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(h, &pt);
        if (pt.y < 52 && base == HTCLIENT && !close_.Has((float)pt.x, (float)pt.y)) return HTCAPTION;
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
