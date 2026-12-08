// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 桌面层视图：横向分页主屏 + 图标网格 + 页指示器 + 底部 dock。
//
// 输入约定（决策记录 §15 未决项按 Android Launcher 的既有手感落地）：
//   * 拖动从任何空白处开始（图标所在的那一格除外，那一格留给点击/拖图标）；
//   * 跟手 1:1，松手按最近页吸附；位移速度超过阈值则甩到相邻页。
//   * 这一版没有触屏双指下滑（WM_GESTURE 属于二期）。
//
// 坐标系一律 DIP，分页偏移以"页宽"为单位。

#pragma once

#include "vd/Md3Theme.h"
#include "vd/ShellIcons.h"

#include "xgui/DrawList.h"
#include "xgui/Renderer.h"

#include <cstdint>
#include <vector>

namespace vd {

class DesktopView {
public:
    bool Init(xgui::Renderer* r, const Md3Theme* theme);

    void SetTheme(const Md3Theme& theme) { theme_ = theme; }
    void SetWallpaper(uint32_t imageHandle, int pixelW, int pixelH, const uint8_t* bgra = nullptr);
    void SetItems(std::vector<DesktopItem> items);

    // 客户区尺寸（DIP）
    void Resize(float w, float h, float dpi);

    void Draw(xgui::DrawList& dl, const xgui::Rect& dirty);
    void Step(float dt);   // 推进吸附与甩动动画

    // ---- 输入（DIP）----
    bool PointerDown(float x, float y);
    void PointerMove(float x, float y, float dt);
    void PointerUp(float x, float y);

    bool Dragging() const { return drag_.active; }
    bool Animating() const { return animating_ || drag_.active; }
    int PageCount() const { return pageCount_; }
    int CurrentPage() const;
    void GoToPage(int page, bool animate);

    // 是否点在某格图标上（用于排除"从图标上开始拖"）
    int HitTestItem(float x, float y) const;
    const DesktopItem* ItemAt(int index) const;

    void InvalidateLayout() { layoutDirty_ = true; }

    // 填充顺序：true = 列优先（先竖着填满一列，Android 惯例），false = 行优先
    void SetColumnMajor(bool v) { columnMajor_ = v; }

    // 每页网格（用户可配，默认 12×6）；越界值会被夹到 1..16 / 1..10
    void SetGrid(int cols, int rows);
    int GridCols() const { return gridCols_; }
    int GridRows() const { return gridRows_; }

private:
    // xgui 的位图句柄 0 是合法的（第一张图就是 0），无效值必须是 0xFFFFFFFF
    static constexpr uint32_t kNoImage = 0xFFFFFFFFu;

    struct ItemView {
        std::wstring path;
        std::wstring label;
        bool isFolder = false;
        uint32_t icon = kNoImage;
        uint32_t text = 0;
        float iconW = 0.f;
        float iconH = 0.f;
    };

    struct DragState {
        bool active = false;
        float startX = 0.f;
        float startOffset = 0.f;
        float lastX = 0.f;
        float velocity = 0.f;      // DIP/s
        bool moved = false;
    };

    void Layout();
    void RebuildResources();
    void RebuildDockBackdrop();
    void DrawWallpaper(xgui::DrawList& dl);
    void DrawGrid(xgui::DrawList& dl);
    void DrawIndicator(xgui::DrawList& dl);
    void DrawDock(xgui::DrawList& dl);
    void ClampOffset(float* offset) const;

    // 页索引与偏移换算
    float PageWidth() const { return width_; }
    float MaxOffset() const { return pageCount_ > 1 ? (float)(pageCount_ - 1) * width_ : 0.f; }

    xgui::Renderer* r_ = nullptr;
    Md3Theme theme_{};
    const Md3Theme* themeSrc_ = nullptr;

    uint32_t wallpaper_ = kNoImage;
    int wallW_ = 0, wallH_ = 0;

    // 壁纸的 1/8 缩略副本：dock 的玻璃底就是从它裁出来再放大的
    std::vector<uint8_t> wallThumb_;
    int thumbW_ = 0, thumbH_ = 0;
    uint32_t dockBackdrop_ = kNoImage;

    std::vector<DesktopItem> items_;
    std::vector<ItemView> views_;

    float width_ = 1280.f;
    float height_ = 720.f;
    float dpi_ = 96.f;

    // 布局
    int cols_ = 1, rows_ = 1, perPage_ = 1, pageCount_ = 1;
    float cellW_ = 88.f, cellH_ = 108.f, gridX_ = 0.f, gridY_ = 0.f;
    float contentBottom_ = 0.f;
    bool layoutDirty_ = true;
    bool columnMajor_ = true;
    int gridCols_ = 12;
    int gridRows_ = 6;

    // 分页
    float offset_ = 0.f;       // 当前像素偏移（DIP，正方向 = 已向左翻过）
    float target_ = 0.f;
    bool animating_ = false;
    DragState drag_;
    float indicatorAnim_ = 0.f;

    // dock
    float dockW_ = 0.f, dockH_ = 56.f, dockX_ = 0.f, dockY_ = 0.f;

    uint32_t shadowDock_ = 0;
    uint32_t shadowIcon_ = 0;
    uint32_t acrylicMat_ = 0xFFFFFFFFu;
    bool shadowsReady_ = false;

    // 时钟（每分钟重建一次文本句柄）
    std::wstring clockText_;
    int clockMinute_ = -1;
    uint32_t clockHandle_ = 0;

    // 主题色变化时重算的句柄（文本按需重建）
    float lastDpi_ = 0.f;
};

} // namespace vd
