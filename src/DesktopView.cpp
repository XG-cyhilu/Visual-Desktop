// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/DesktopView.h"

#include "vd/Log.h"

#include "xgui/Elevation.h"
#include "xgui/Materials/Acrylic/Acrylic.h"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace vd {

namespace {

using xgui::DrawList;
using xgui::Rect;

float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// 简易盒式模糊：只在很小的缩略图上跑，够糊就行
void BoxBlurBgra(std::vector<uint8_t>& px, int w, int h, int radius) {
    if (w <= 0 || h <= 0 || radius <= 0) return;
    std::vector<uint8_t> tmp(px.size());

    auto pass = [&](int dim, bool horizontal) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                int sum[4] = {0, 0, 0, 0};
                int n = 0;
                for (int k = -radius; k <= radius; ++k) {
                    const int sx = horizontal ? x + k : x;
                    const int sy = horizontal ? y : y + k;
                    if (sx < 0 || sx >= w || sy < 0 || sy >= h) continue;
                    const uint8_t* p = px.data() + ((size_t)sy * w + sx) * 4;
                    for (int c = 0; c < 4; ++c) sum[c] += p[c];
                    ++n;
                }
                uint8_t* d = tmp.data() + ((size_t)y * w + x) * 4;
                for (int c = 0; c < 4; ++c) d[c] = n > 0 ? (uint8_t)(sum[c] / n) : 0;
            }
        }
        px.swap(tmp);
        (void)dim;
    };

    pass(w, true);
    pass(h, false);
}

} // namespace

bool DesktopView::Init(xgui::Renderer* r, const Md3Theme* theme) {
    if (!r) return false;
    r_ = r;
    if (theme) theme_ = *theme;

    // 阴影按暗色主题换配方（浅底上用重阴影会糊成一片灰）
    shadowDock_ = r_->AddShadow(xgui::Elevation(16.f, theme_.dark));
    shadowIcon_ = r_->AddShadow(xgui::Elevation(4.f, theme_.dark));
    acrylicMat_ = r_->AddMaterial(xgui::AcrylicSpec(theme_.dark));
    shadowsReady_ = true;
    return true;
}

void DesktopView::SetWallpaper(uint32_t imageHandle, int pixelW, int pixelH, const uint8_t* bgra) {
    wallpaper_ = imageHandle;
    wallW_ = pixelW;
    wallH_ = pixelH;

    wallThumb_.clear();
    thumbW_ = thumbH_ = 0;
    dockBackdrop_ = kNoImage;

    // 存一份 1/8 缩略：dock 的玻璃底从它裁出来放大，天然就糊
    if (bgra && pixelW >= 16 && pixelH >= 16) {
        thumbW_ = (std::max)(8, pixelW / 8);
        thumbH_ = (std::max)(8, pixelH / 8);
        const int fx = (std::max)(1, pixelW / thumbW_);
        const int fy = (std::max)(1, pixelH / thumbH_);

        wallThumb_.assign((size_t)thumbW_ * thumbH_ * 4, 0);
        for (int ty = 0; ty < thumbH_; ++ty) {
            for (int tx = 0; tx < thumbW_; ++tx) {
                int sum[4] = {0, 0, 0, 0};
                int n = 0;
                for (int dy = 0; dy < fy; ++dy) {
                    const int sy = ty * fy + dy;
                    if (sy >= pixelH) break;
                    const uint8_t* row = bgra + ((size_t)sy * pixelW) * 4;
                    for (int dx = 0; dx < fx; ++dx) {
                        const int sx = tx * fx + dx;
                        if (sx >= pixelW) break;
                        const uint8_t* p = row + (size_t)sx * 4;
                        for (int c = 0; c < 4; ++c) sum[c] += p[c];
                        ++n;
                    }
                }
                uint8_t* d = wallThumb_.data() + ((size_t)ty * thumbW_ + tx) * 4;
                for (int c = 0; c < 4; ++c) d[c] = n > 0 ? (uint8_t)(sum[c] / n) : 0;
            }
        }
    }

    if (layoutDirty_) Layout();
    RebuildDockBackdrop();
}

void DesktopView::RebuildDockBackdrop() {
    dockBackdrop_ = kNoImage;
    if (!r_ || wallThumb_.empty() || thumbW_ <= 0 || thumbH_ <= 0) return;
    if (wallW_ <= 0 || wallH_ <= 0) return;

    // 壁纸按 cover 铺满屏幕；dock 在屏幕上的位置反推回壁纸（及其缩略）坐标
    const float s = (std::max)(width_ / (float)wallW_, height_ / (float)wallH_);
    const float dw = wallW_ * s;
    const float dh = wallH_ * s;
    const float ox = (width_ - dw) * 0.5f;
    const float oy = (height_ - dh) * 0.5f;

    const float kx = (float)thumbW_ / dw;
    const float ky = (float)thumbH_ / dh;

    int x0 = (int)((dockX_ - ox) * kx);
    int y0 = (int)((dockY_ - oy) * ky);
    int x1 = (int)((dockX_ + dockW_ - ox) * kx);
    int y1 = (int)((dockY_ + dockH_ - oy) * ky);

    x0 = (int)Clamp((float)x0, 0.f, (float)(thumbW_ - 1));
    y0 = (int)Clamp((float)y0, 0.f, (float)(thumbH_ - 1));
    x1 = (int)Clamp((float)x1, 1.f, (float)thumbW_);
    y1 = (int)Clamp((float)y1, 1.f, (float)thumbH_);
    if (x1 <= x0 || y1 <= y0) return;

    // 抽成 64×14 的小图再糊两遍，拉伸到 dock 尺寸就是磨砂玻璃
    const int outW = 64, outH = 14;
    std::vector<uint8_t> out((size_t)outW * outH * 4, 0);
    for (int y = 0; y < outH; ++y) {
        const int sy = y0 + (y1 - y0) * y / outH;
        for (int x = 0; x < outW; ++x) {
            const int sx = x0 + (x1 - x0) * x / outW;
            const uint8_t* p = wallThumb_.data() + ((size_t)sy * thumbW_ + sx) * 4;
            uint8_t* d = out.data() + ((size_t)y * outW + x) * 4;
            for (int c = 0; c < 4; ++c) d[c] = p[c];
        }
    }
    BoxBlurBgra(out, outW, outH, 3);
    BoxBlurBgra(out, outW, outH, 2);
    for (size_t i = 3; i < out.size(); i += 4) out[i] = 0xFF;   // 玻璃底永远不透明

    dockBackdrop_ = r_->AddImagePixels(out.data(), outW, outH);
}

void DesktopView::SetItems(std::vector<DesktopItem> items) {
    items_ = std::move(items);
    RebuildResources();
    layoutDirty_ = true;
}

void DesktopView::RebuildResources() {
    if (!r_) return;

    views_.clear();
    views_.reserve(items_.size());

    for (const DesktopItem& it : items_) {
        ItemView v;
        v.path = it.path;
        v.label = it.displayName;
        v.isFolder = it.isFolder;

        if (!it.iconBgra.empty() && it.iconW > 0 && it.iconH > 0) {
            v.icon = r_->AddImagePixels(it.iconBgra.data(), it.iconW, it.iconH);
            v.iconW = (float)it.iconW;
            v.iconH = (float)it.iconH;
        }

        xgui::TextSpec spec;
        spec.family = L"Segoe UI Variable Text";
        spec.size = 11.f;
        spec.weight = 400;
        spec.align = 1;          // 居中
        spec.ellipsis = true;
        v.text = r_->AddText(it.displayName, spec, cellW_ - 10.f);

        views_.push_back(std::move(v));
    }

    VD_LOGI(L"视图资源重建：%zu 个图标", views_.size());
}

void DesktopView::Resize(float w, float h, float dpi) {
    width_ = (std::max)(320.f, w);
    height_ = (std::max)(240.f, h);
    if (dpi != dpi_) {
        dpi_ = dpi;
        layoutDirty_ = true;
    }
    layoutDirty_ = true;
}

void DesktopView::SetGrid(int cols, int rows) {
    cols = (int)Clamp((float)cols, 1.f, 16.f);
    rows = (int)Clamp((float)rows, 1.f, 10.f);
    if (cols == gridCols_ && rows == gridRows_) return;
    gridCols_ = cols;
    gridRows_ = rows;
    layoutDirty_ = true;
}

void DesktopView::Layout() {
    // 每页网格由用户配置（默认 12×6）；网格与屏幕边缘留额外距离
    const float edgeX = 48.f;
    const float edgeTop = 64.f;
    const float edgeBottom = 32.f;

    dockH_ = 48.f;
    dockW_ = Clamp(width_ * 0.58f, 360.f, 620.f);
    dockX_ = (width_ - dockW_) * 0.5f;
    dockY_ = height_ - 20.f - dockH_;

    contentBottom_ = dockY_ - 34.f;   // 给页指示器留位置

    cols_ = gridCols_;
    rows_ = gridRows_;

    const float availW = (std::max)(240.f, width_ - edgeX * 2.f);
    const float availH = (std::max)(240.f, contentBottom_ - edgeTop - edgeBottom);

    // 格子有上限：12×6 在 1600 宽的屏上摊开每格 125，图标会显得孤零零。
    // 封顶到接近 Windows 桌面的 74×90 一档（这里取 104×106，比 Windows 松一点），
    // 多出来的空间让网格整体居中，边缘留白自然变大。
    cellW_ = (std::min)(availW / (float)cols_, 104.f);
    cellH_ = (std::min)(availH / (float)rows_, 106.f);

    perPage_ = cols_ * rows_;
    if (perPage_ < 1) perPage_ = 1;

    pageCount_ = (int)((views_.size() + (size_t)perPage_ - 1) / (size_t)perPage_);
    if (pageCount_ < 1) pageCount_ = 1;

    gridX_ = (width_ - (float)cols_ * cellW_) * 0.5f;
    gridY_ = edgeTop + (availH - (float)rows_ * cellH_) * 0.5f;
    if (gridY_ < edgeTop) gridY_ = edgeTop;

    // 页数变少时把偏移收回合法范围
    ClampOffset(&offset_);
    ClampOffset(&target_);

    layoutDirty_ = false;
    RebuildDockBackdrop();
}

void DesktopView::ClampOffset(float* offset) const {
    if (!offset) return;
    const float maxOff = MaxOffset();
    *offset = Clamp(*offset, 0.f, maxOff);
}

int DesktopView::CurrentPage() const {
    if (width_ <= 0.f) return 0;
    const int p = (int)std::lround(offset_ / width_);
    return (int)Clamp((float)p, 0.f, (float)(pageCount_ - 1));
}

void DesktopView::GoToPage(int page, bool animate) {
    page = (int)Clamp((float)page, 0.f, (float)(pageCount_ - 1));
    target_ = page * width_;
    if (!animate) {
        offset_ = target_;
        animating_ = false;
    } else {
        animating_ = true;
    }
}

const DesktopItem* DesktopView::ItemAt(int index) const {
    if (index < 0 || index >= (int)items_.size()) return nullptr;
    return &items_[(size_t)index];
}

int DesktopView::HitTestItem(float x, float y) const {
    if (views_.empty() || width_ <= 0.f) return -1;

    const float absX = x + offset_;
    int page = (int)(absX / width_);
    if (page < 0 || page >= pageCount_) return -1;

    const float localX = absX - page * width_;
    const int first = page * perPage_;

    for (int i = 0; i < perPage_; ++i) {
        const size_t idx = (size_t)(first + i);
        if (idx >= views_.size()) break;
        const int col = columnMajor_ ? i / rows_ : i % cols_;
        const int row = columnMajor_ ? i % rows_ : i / cols_;
        const float cx = gridX_ + col * cellW_;
        const float cy = gridY_ + row * cellH_;
        // 命中框比视觉稍大一点，手指/鼠标更好点
        if (localX >= cx && localX <= cx + cellW_ && y >= cy && y <= cy + cellH_) return (int)idx;
    }
    return -1;
}

bool DesktopView::PointerDown(float x, float y) {
    if (layoutDirty_) Layout();

    if (HitTestItem(x, y) >= 0) return false;   // 点在图标上：交给点击，不启动翻页

    drag_.active = true;
    drag_.startX = x;
    drag_.startOffset = offset_;
    drag_.lastX = x;
    drag_.velocity = 0.f;
    drag_.moved = false;
    target_ = offset_;
    animating_ = false;
    return true;
}

void DesktopView::PointerMove(float x, float y, float dt) {
    (void)y;
    if (!drag_.active) return;

    float newOffset = drag_.startOffset - (x - drag_.startX);
    ClampOffset(&newOffset);

    if (dt > 0.0005f) drag_.velocity = (newOffset - offset_) / dt;

    if (std::fabs(newOffset - drag_.startOffset) > 3.f) drag_.moved = true;

    offset_ = newOffset;
    drag_.lastX = x;
}

void DesktopView::PointerUp(float x, float y) {
    (void)x;
    (void)y;
    if (!drag_.active) return;
    drag_.active = false;

    // 甩动：按速度投影一小段时间，决定落到哪一页
    const float projected = offset_ - drag_.velocity * 0.10f;
    int page = (int)std::lround(projected / width_);
    page = (int)Clamp((float)page, 0.f, (float)(pageCount_ - 1));

    // 速度很大时至少翻一页，避免"甩了但没动"
    if (std::fabs(drag_.velocity) > 900.f) {
        const int cur = CurrentPage();
        page = drag_.velocity > 0.f ? cur + 1 : cur - 1;
        page = (int)Clamp((float)page, 0.f, (float)(pageCount_ - 1));
    }

    target_ = page * width_;
    animating_ = std::fabs(target_ - offset_) > 0.5f;
    drag_.velocity = 0.f;
}

void DesktopView::Step(float dt) {
    if (layoutDirty_) Layout();
    if (drag_.active) return;

    const float diff = target_ - offset_;
    if (std::fabs(diff) > 0.5f) {
        const float k = 1.f - std::exp(-14.f * dt);
        offset_ += diff * k;
        animating_ = true;
    } else if (offset_ != target_) {
        offset_ = target_;
        animating_ = false;
    } else {
        animating_ = false;
    }
}

void DesktopView::DrawWallpaper(DrawList& dl) {
    const Rect full(0.f, 0.f, width_, height_);

    if (wallpaper_ != kNoImage && wallW_ > 0 && wallH_ > 0) {
        const float s = (std::max)(width_ / (float)wallW_, height_ / (float)wallH_);
        const float dw = wallW_ * s;
        const float dh = wallH_ * s;
        dl.PushClip(full);
        dl.Bitmap(wallpaper_, Rect((width_ - dw) * 0.5f, (height_ - dh) * 0.5f, dw, dh));
        dl.PopClip();
    } else {
        dl.FillRect(full, theme_.colors.surface);
    }

    // 主题色薄雾：让壁纸和主题色是同一个色系（"背景主色调"就靠这一层）
    const float scrim = theme_.dark ? 0.14f : 0.06f;
    dl.FillRect(full, theme_.colors.surface.WithAlpha(scrim));
}

void DesktopView::DrawGrid(DrawList& dl) {
    // Windows 桌面标准图标尺寸是 48（96dpi 下），不随格子缩放。
    // 格子大就把留白给出来，而不是把图标吹大——否则一眼就是平板。
    const float iconSize = 48.f;
    const float labelH = 16.f;
    const float gapY = 6.f;

    const int firstPage = (int)(offset_ / width_) - 1;
    const int lastPage = (int)(offset_ / width_) + 2;

    for (int p = firstPage; p <= lastPage; ++p) {
        if (p < 0 || p >= pageCount_) continue;

        const size_t first = (size_t)(p * perPage_);
        for (int i = 0; i < perPage_; ++i) {
            const size_t idx = first + (size_t)i;
            if (idx >= views_.size()) break;

            const ItemView& v = views_[idx];
            const int col = columnMajor_ ? i / rows_ : i % cols_;
            const int row = columnMajor_ ? i % rows_ : i / cols_;

            const float cx = (float)p * width_ + gridX_ + col * cellW_;
            const float cy = gridY_ + row * cellH_;

            // 一格里的内容（图标 + 标签）整体垂直居中
            const float contentH = iconSize + gapY + labelH;
            const float vOff = (std::max)(0.f, (cellH_ - contentH) * 0.5f);

            // 图标
            const Rect iconR(cx + (cellW_ - iconSize) * 0.5f, cy + vOff, iconSize, iconSize);
            if (v.icon != kNoImage) {
                float iw = iconSize, ih = iconSize;
                if (v.iconW > 0.f && v.iconH > 0.f) {
                    const float s = (std::min)(iconSize / v.iconW, iconSize / v.iconH);
                    iw = v.iconW * s;
                    ih = v.iconH * s;
                }
                const Rect dest(iconR.x + (iconSize - iw) * 0.5f, iconR.y + (iconSize - ih) * 0.5f,
                                iw, ih);
                dl.Bitmap(v.icon, dest, 6.f);
            } else {
                dl.FillRound(iconR, 12.f, theme_.colors.surfaceContainerHigh);
            }

            // 名称：Windows 桌面的做法是白字 + 柔和的黑色投影（不是四向描边）。
            // 这里用几层偏移叠出投影，竖直方向偏下 1~3px，越远越淡。
            const Rect labelR(cx + 4.f, cy + vOff + iconSize + gapY, cellW_ - 8.f, labelH);
            {
                struct Layer { float dx, dy, a; };
                static const Layer kShadow[] = {
                    {0.f, 3.f, 0.16f},
                    {0.f, 2.f, 0.25f},
                    {0.f, 1.f, 0.38f},
                    {1.f, 2.f, 0.14f}, {-1.f, 2.f, 0.14f},
                    {1.f, 1.f, 0.20f}, {-1.f, 1.f, 0.20f},
                };
                for (const Layer& s : kShadow) {
                    dl.Text(v.text, Rect(labelR.x + s.dx, labelR.y + s.dy, labelR.w, labelR.h),
                             Color::Black(s.a));
                }
            }
            dl.Text(v.text, labelR, Color::White(0.97f));
        }
    }
}

void DesktopView::DrawIndicator(DrawList& dl) {
    if (pageCount_ <= 1) return;

    const float dot = 4.f;
    const float gap = 8.f;
    const float activeW = 14.f;

    const int page = CurrentPage();

    float total = 0.f;
    for (int i = 0; i < pageCount_; ++i) total += (i == page ? activeW : dot) + (i ? gap : 0.f);

    float x = (width_ - total) * 0.5f;
    const float y = dockY_ - 24.f;

    for (int i = 0; i < pageCount_; ++i) {
        const bool on = i == page;
        const float w = on ? activeW : dot;
        const Color c = on ? theme_.colors.primary : theme_.colors.onSurfaceVariant.WithAlpha(0.45f);
        dl.FillRound(Rect(x, y - dot * 0.5f, w, dot), dot * 0.5f, c);
        x += w + gap;
    }
}

void DesktopView::DrawDock(DrawList& dl) {
    const Rect r(dockX_, dockY_, dockW_, dockH_);
    // Fluent：8px 圆角，不是胶囊
    const float radius = 8.f;

    // 投影 + 磨砂玻璃底
    dl.Shadow(r, radius, shadowDock_);
    if (dockBackdrop_ != kNoImage) {
        dl.Bitmap(dockBackdrop_, r, radius);
        dl.FillRound(r, radius,
                     theme_.colors.surfaceContainerHigh.WithAlpha(theme_.dark ? 0.72f : 0.80f));
    } else if (acrylicMat_ != 0xFFFFFFFFu) {
        dl.Backdrop(r, radius, acrylicMat_, 0.92f);
        dl.FillRound(r, radius,
                     theme_.colors.surfaceContainerHigh.WithAlpha(theme_.dark ? 0.60f : 0.72f));
    } else {
        dl.FillRound(r, radius, theme_.colors.surfaceContainerHigh.WithAlpha(0.92f));
    }
    dl.StrokeRound(r, radius, 1.f, theme_.colors.outlineVariant.WithAlpha(0.25f));

    // 左侧「全部应用」把手：MD3 的抽屉把手是四段不等长的横线
    const float hx = dockX_ + 26.f;
    const float hy = dockY_ + dockH_ * 0.5f;
    const float barW = 16.f;
    const float barH = 3.f;
    const Color barColor = theme_.colors.onSurfaceVariant.WithAlpha(0.85f);
    for (int i = 0; i < 3; ++i) {
        dl.FillRound(Rect(hx, hy - 6.f + i * 6.f, barW, barH), barH * 0.5f, barColor);
    }

    // 中间：预留 dock 图标位（一期先空着，等应用固定功能接上）
    const Color slotColor = theme_.colors.onSurfaceVariant.WithAlpha(0.18f);
    const float slotSize = 32.f;
    const float slotGap = 12.f;
    const int slotCount = 4;
    const float slotsTotal = slotCount * slotSize + (slotCount - 1) * slotGap;
    float sx = dockX_ + dockW_ * 0.5f - slotsTotal * 0.5f;
    for (int i = 0; i < slotCount; ++i) {
        dl.FillRound(Rect(sx, dockY_ + (dockH_ - slotSize) * 0.5f, slotSize, slotSize), 4.f,
                     slotColor);
        sx += slotSize + slotGap;
    }

    // 右侧时钟（每分钟才换一次字符串）
    std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);

    if (local.tm_min != clockMinute_) {
        clockMinute_ = local.tm_min;
        wchar_t buf[16];
        swprintf_s(buf, L"%02d:%02d", local.tm_hour, local.tm_min);
        clockText_ = buf;
        xgui::TextSpec spec;
        spec.size = 15.f;
        spec.weight = 600;
        spec.align = 2;
        clockHandle_ = r_->AddText(clockText_, spec, 72.f);
    }

    if (clockHandle_ != 0xFFFFFFFFu) {
        dl.Text(clockHandle_, Rect(dockX_ + dockW_ - 96.f, dockY_ + (dockH_ - 20.f) * 0.5f, 72.f, 20.f),
                theme_.colors.onSurface);
    }
}

void DesktopView::Draw(DrawList& dl, const Rect& dirty) {
    (void)dirty;
    if (layoutDirty_) Layout();

    DrawWallpaper(dl);

    // 分页内容整体平移
    dl.PushClip(Rect(0.f, 0.f, width_, height_));
    dl.PushTranslate(-offset_, 0.f);
    DrawGrid(dl);
    dl.PopTransform();
    dl.PopClip();

    DrawIndicator(dl);
    DrawDock(dl);
}

} // namespace vd
