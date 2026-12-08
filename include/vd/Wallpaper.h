// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 壁纸服务。决策记录 §2 要求：
//   * 壁纸来源要有兜底：SPI_GETDESKWALLPAPER 取不到纯色填充、幻灯片、Win10「聚焦」；
//   * 多显示器各自壁纸 → 按屏分别采样；
//   * 缓存只在 WM_SETTINGCHANGE / 分辨率变化 / 主题变化时重算。
//
// 取路径的顺序（逐级降级）：
//   1. IDesktopWallpaper::GetWallpaper(monitor)  —— Win8+，能拿到每屏路径，幻灯片也给当前那张
//   2. SPI_GETDESKWALLPAPER                     —— 老接口，单屏
//   3. 截屏兜底                                  —— 聚焦 / 幻灯片拿到空路径时用
//   4. IDesktopWallpaper::GetSolidColor         —— 纯色桌面，直接合成一张纯色图
//
// 截屏兜底必须先把自己的窗口藏掉（否则抓到的是自己），并等一帧 DWM 提交。

#pragma once

#include <windows.h>
#include <d2d1.h>

#include <cstdint>
#include <string>
#include <vector>

struct IDesktopWallpaper;   // 全局作用域（shobjidl.h），头文件里不拉进来

namespace vd {

struct WallpaperImage {
    std::vector<uint8_t> bgra;   // 32bpp PBGRA，预乘
    int w = 0;
    int h = 0;
    std::wstring source;         // 路径，或 "<solid>" / "<screen>"
    bool isSolid = false;
    bool isCapture = false;
};

class WallpaperService {
public:
    // 解析并加载。hideList / hideCount 是截屏兜底时要临时隐藏的窗口（本进程的桌面层）。
    bool Refresh(HWND* hideList, int hideCount);

    // 指定显示器的壁纸；索引越界返回主屏那份。
    const WallpaperImage& ForMonitor(int index) const;

    int MonitorCount() const { return (int)images_.size(); }

    // 只在内容真的变了才返回 true（避免每次 WM_SETTINGCHANGE 都重算）
    bool RefreshIfChanged(HWND* hideList, int hideCount);

    void Invalidate() { dirty_ = true; }

    // 把壁纸缩到 w×h 的 BGRA（主色提取与 Mica 兜底都用这个）
    bool Resized(const WallpaperImage& src, int w, int h, std::vector<uint8_t>* out) const;

private:
    WallpaperImage LoadForMonitor(::IDesktopWallpaper* dw, UINT monitorIndex, HWND* hideList,
                                  int hideCount);

    std::vector<WallpaperImage> images_;
    bool dirty_ = true;
};

} // namespace vd
