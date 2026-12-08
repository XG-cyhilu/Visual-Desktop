// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 「Visual Desktop 设置」窗口：从开始菜单启动（visualdesktop.exe --settings）。
// 不接管桌面层，只读写 settings.json，保存后通知已在跑的主实例重载。

#pragma once

#include <windows.h>

#include <memory>
#include <string>

#include "vd/Md3Theme.h"
#include "vd/Settings.h"

#include "xgui/DrawList.h"
#include "xgui/Renderer.h"

namespace vd {

class SettingsWindow {
public:
    bool Create(HINSTANCE inst);
    int Run();

private:
    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT Handle(HWND, UINT, WPARAM, LPARAM);

    void ApplyTheme();
    void BuildBackdrop();
    void Layout();
    void Render();
    void Save();

    // 命中项编号
    enum Hit {
        kNone = 0,
        kColMinus, kColPlus,
        kRowMinus, kRowPlus,
        kFillColumn, kFillRow,
        kThemeAuto, kThemeCustom,
        kSeed0, kSeed1, kSeed2, kSeed3, kSeed4, kSeed5,
        kCancel, kSave, kClose,
    };

    Hit HitTest(float x, float y) const;
    void OnClick(Hit h);

    uint32_t Text(const std::wstring& s, float size, int weight, int align = 0,
                  bool ellipsis = false, float maxW = 1e6f);

    HINSTANCE inst_ = nullptr;
    HWND hwnd_ = nullptr;
    std::unique_ptr<xgui::Renderer> r_;
    xgui::DrawList dl_;

    Md3Theme theme_{};
    AppSettings s_{};

    float w_ = 760.f;
    float h_ = 620.f;

    bool dirty_ = true;

    // 布局矩形（DIP）
    struct R {
        float x = 0, y = 0, w = 0, h = 0;
        bool Has(float px, float py) const {
            return px >= x && px <= x + w && py >= y && py <= y + h;
        }
        operator xgui::Rect() const { return xgui::Rect(x, y, w, h); }
    };

    R cardGrid_;
    R cardTheme_;
    R colMinus_, colPlus_, rowMinus_, rowPlus_;
    R fillColumn_, fillRow_;
    R themeAuto_, themeCustom_;
    R seed_[6];
    R cancel_, save_, close_;

    // Fluent 配色（与 MD3 角色分开算：Fluent 的强调色比 MD3 primary 亮一档）
    Color accent_{};
    Color accentText_{};
    Color bg_ {};
    Color card_{};
    Color cardBorder_{};
    Color text_{};
    Color textSecondary_{};
    Color controlBg_{};
    Color controlBorder_{};

    // 窗口底：壁纸缩略 → 模糊 → 与底色混合，模拟 Mica
    std::vector<uint8_t> bgThumb_;
    int bgW_ = 0, bgH_ = 0;
    uint32_t bgImage_ = 0xFFFFFFFFu;

    float dpi_ = 96.f;
};

} // namespace vd
