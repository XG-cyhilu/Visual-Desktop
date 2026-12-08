// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/Wallpaper.h"

#include "vd/Log.h"

#include <windows.h>
#include <dwmapi.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstring>

using Microsoft::WRL::ComPtr;

namespace vd {

namespace {

ComPtr<IWICImagingFactory> Wic() {
    static ComPtr<IWICImagingFactory> f = [] {
        ComPtr<IWICImagingFactory> p;
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                         IID_PPV_ARGS(&p));
        return p;
    }();
    return f;
}

std::wstring SpiWallpaperPath() {
    wchar_t buf[MAX_PATH] = {};
    if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, buf, 0) && buf[0])
        return buf;
    return std::wstring();
}

// 解码到预乘 BGRA。maxW 限制解码分辨率（4K 壁纸缩到屏幕宽度即可，铺满时看不出）。
bool DecodeToBgra(const std::wstring& path, int maxW, WallpaperImage* out) {
    ComPtr<IWICImagingFactory> wic = Wic();
    if (!wic || path.empty()) return false;

    ComPtr<IWICBitmapDecoder> dec;
    if (FAILED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                              WICDecodeMetadataCacheOnLoad, &dec)) || !dec) {
        VD_LOGD(L"壁纸解码失败（打不开文件）: %s", path.c_str());
        return false;
    }

    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(dec->GetFrame(0, &frame)) || !frame) return false;

    UINT sw = 0, sh = 0;
    if (FAILED(frame->GetSize(&sw, &sh)) || sw == 0 || sh == 0) return false;

    ComPtr<IWICBitmapSource> src = frame;
    ComPtr<IWICBitmapScaler> scaler;
    if (maxW > 0 && (int)sw > maxW) {
        const double ratio = (double)maxW / (double)sw;
        const UINT tw = (UINT)std::max(1, maxW);
        const UINT th = (UINT)std::max(1, (int)(sh * ratio));
        if (SUCCEEDED(wic->CreateBitmapScaler(&scaler)) && scaler &&
            SUCCEEDED(scaler->Initialize(frame.Get(), tw, th, WICBitmapInterpolationModeFant))) {
            src = scaler;
            sw = tw;
            sh = th;
        }
    }

    ComPtr<IWICFormatConverter> conv;
    if (FAILED(wic->CreateFormatConverter(&conv)) || !conv) return false;
    if (FAILED(conv->Initialize(src.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                nullptr, 0.0, WICBitmapPaletteTypeMedianCut))) {
        VD_LOGD(L"壁纸像素格式转换失败: %s", path.c_str());
        return false;
    }

    const UINT stride = sw * 4;
    out->bgra.assign((size_t)stride * sh, 0);
    if (FAILED(conv->CopyPixels(nullptr, stride, (UINT)out->bgra.size(), out->bgra.data()))) {
        out->bgra.clear();
        return false;
    }

    out->w = (int)sw;
    out->h = (int)sh;
    out->source = path;
    out->isCapture = false;
    out->isSolid = false;
    return true;
}

// 纯色桌面：直接合成一张 1×1 的位图，绘制时拉伸。
void MakeSolid(const D2D1_COLOR_F& c, WallpaperImage* out) {
    const uint8_t a = (uint8_t)(c.a * 255.f + 0.5f);
    const uint8_t r = (uint8_t)(c.r * 255.f + 0.5f);
    const uint8_t g = (uint8_t)(c.g * 255.f + 0.5f);
    const uint8_t b = (uint8_t)(c.b * 255.f + 0.5f);
    out->bgra.assign({b, g, r, a});
    out->w = 1;
    out->h = 1;
    out->source = L"<solid>";
    out->isSolid = true;
    out->isCapture = false;
}

// 截屏兜底：先把本进程的桌面层窗口藏掉，等一帧 DWM 提交，再 BitBlt 抓屏。
bool CaptureBgra(HWND* hideList, int hideCount, WallpaperImage* out) {
    int shown = 0;
    for (int i = 0; i < hideCount; ++i) {
        if (hideList[i] && IsWindowVisible(hideList[i])) {
            ShowWindow(hideList[i], SW_HIDE);
            ++shown;
        }
    }
    if (shown > 0) {
        // 让 DWM 真正把那一帧提交上去，否则抓到的还是带自己窗口的旧帧
        for (int i = 0; i < 3; ++i) {
            DwmFlush();
            Sleep(16);
        }
    }

    const int w = GetSystemMetrics(SM_CXSCREEN);
    const int h = GetSystemMetrics(SM_CYSCREEN);

    bool ok = false;
    HDC screen = GetDC(nullptr);
    if (screen && w > 0 && h > 0) {
        HDC mem = CreateCompatibleDC(screen);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;   // top-down
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;

        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bmp && bits) {
            HGDIOBJ old = SelectObject(mem, bmp);
            if (BitBlt(mem, 0, 0, w, h, screen, 0, 0, SRCCOPY | CAPTUREBLT)) {
                out->bgra.assign((size_t)w * h * 4, 0);
                memcpy(out->bgra.data(), bits, out->bgra.size());
                // BitBlt 出来 alpha 是 0（不透明信息在 GDI 位图里没有），统一补成 255
                for (size_t i = 3; i < out->bgra.size(); i += 4) out->bgra[i] = 0xFF;
                out->w = w;
                out->h = h;
                out->source = L"<screen>";
                out->isCapture = true;
                out->isSolid = false;
                ok = true;
            }
            SelectObject(mem, old);
        }
        if (bmp) DeleteObject(bmp);
        if (mem) DeleteDC(mem);
    }
    if (screen) ReleaseDC(nullptr, screen);

    for (int i = 0; i < hideCount; ++i) {
        if (hideList[i] && shown > 0) ShowWindow(hideList[i], SW_SHOWNOACTIVATE);
    }

    if (!ok) VD_LOGW(L"截屏兜底失败");
    return ok;
}

} // namespace

WallpaperImage WallpaperService::LoadForMonitor(::IDesktopWallpaper* dw, UINT monitorIndex,
                                                HWND* hideList, int hideCount) {
    WallpaperImage img;

    std::wstring path;
    // 1. IDesktopWallpaper：能拿到每屏路径
    if (dw) {
        UINT count = 0;
        if (SUCCEEDED(dw->GetMonitorDevicePathCount(&count)) && count > 0) {
            if (monitorIndex >= count) monitorIndex = 0;
            LPWSTR id = nullptr;
            if (SUCCEEDED(dw->GetMonitorDevicePathAt(monitorIndex, &id)) && id) {
                LPWSTR p = nullptr;
                if (SUCCEEDED(dw->GetWallpaper(id, &p)) && p) {
                    if (p[0]) path = p;
                    CoTaskMemFree(p);
                }
                CoTaskMemFree(id);
            }
        }
    }

    // 2. SPI 老接口
    if (path.empty()) path = SpiWallpaperPath();

    // 3. 有路径就解码
    if (!path.empty()) {
        const int maxW = std::max(GetSystemMetrics(SM_CXSCREEN), 1280);
        if (DecodeToBgra(path, maxW, &img) && img.w > 0) return img;
        VD_LOGW(L"路径拿到了但解码失败，转截屏兜底: %s", path.c_str());
    }

    // 4. 截屏兜底（聚焦 / 幻灯片拿不到路径）
    if (CaptureBgra(hideList, hideCount, &img) && img.w > 0) {
        VD_LOGI(L"壁纸走截屏兜底 %dx%d", img.w, img.h);
        return img;
    }

    // 5. 纯色桌面：IDesktopWallpaper 没有取纯色的方法，读 "控制面板\颜色"
    {
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\Colors", 0, KEY_READ, &key) ==
            ERROR_SUCCESS) {
            wchar_t buf[64] = {};
            DWORD size = sizeof(buf), type = 0;
            const LONG r = RegQueryValueExW(key, L"Background", nullptr, &type, (LPBYTE)buf, &size);
            RegCloseKey(key);
            int cr = 0, cg = 0, cb = 0;
            if (r == ERROR_SUCCESS && swscanf_s(buf, L"%d %d %d", &cr, &cg, &cb) == 3) {
                D2D1_COLOR_F c{};
                c.a = 1.f;
                c.r = (std::min)(255, (std::max)(0, cr)) / 255.f;
                c.g = (std::min)(255, (std::max)(0, cg)) / 255.f;
                c.b = (std::min)(255, (std::max)(0, cb)) / 255.f;
                MakeSolid(c, &img);
                VD_LOGI(L"壁纸走纯色兜底 #%02X%02X%02X", cr, cg, cb);
                return img;
            }
        }
    }

    // 6. 最后的最后：深灰
    MakeSolid(D2D1::ColorF(0xFF202020), &img);
    VD_LOGW(L"所有壁纸来源都失败，用深灰兜底");
    return img;
}

bool WallpaperService::Refresh(HWND* hideList, int hideCount) {
    images_.clear();

    ComPtr<::IDesktopWallpaper> dw;
    CoCreateInstance(CLSID_DesktopWallpaper, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dw));

    UINT monitors = 1;
    if (dw && SUCCEEDED(dw->GetMonitorDevicePathCount(&monitors)) && monitors == 0) monitors = 1;

    for (UINT i = 0; i < monitors; ++i) {
        images_.push_back(LoadForMonitor(dw.Get(), i, hideList, hideCount));
    }

    dirty_ = false;
    VD_LOGI(L"壁纸刷新完成，显示器数=%u，主屏来源=%s %dx%d", monitors,
            images_.empty() ? L"<none>" : images_[0].source.c_str(),
            images_.empty() ? 0 : images_[0].w, images_.empty() ? 0 : images_[0].h);
    return !images_.empty();
}

bool WallpaperService::RefreshIfChanged(HWND* hideList, int hideCount) {
    if (dirty_) return Refresh(hideList, hideCount);
    return false;
}

const WallpaperImage& WallpaperService::ForMonitor(int index) const {
    static WallpaperImage empty;
    if (images_.empty()) return empty;
    if (index < 0 || index >= (int)images_.size()) return images_[0];
    return images_[(size_t)index];
}

bool WallpaperService::Resized(const WallpaperImage& src, int w, int h,
                               std::vector<uint8_t>* out) const {
    if (src.w <= 0 || src.h <= 0 || w <= 0 || h <= 0 || !out) return false;
    out->assign((size_t)w * h * 4, 0);
    const float sx = (float)src.w / (float)w;
    const float sy = (float)src.h / (float)h;
    for (int y = 0; y < h; ++y) {
        const int syi = std::min(src.h - 1, (int)((y + 0.5f) * sy));
        const uint8_t* row = src.bgra.data() + (size_t)syi * src.w * 4;
        uint8_t* dst = out->data() + (size_t)y * w * 4;
        for (int x = 0; x < w; ++x) {
            const int sxi = std::min(src.w - 1, (int)((x + 0.5f) * sx));
            memcpy(dst + (size_t)x * 4, row + (size_t)sxi * 4, 4);
        }
    }
    return true;
}

} // namespace vd
