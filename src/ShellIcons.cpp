// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/ShellIcons.h"

#include "vd/Log.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstring>

using Microsoft::WRL::ComPtr;

namespace vd {

namespace {

std::wstring KnownFolder(REFKNOWNFOLDERID id) {
    wchar_t* raw = nullptr;
    std::wstring r;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &raw)) && raw) r = raw;
    if (raw) CoTaskMemFree(raw);
    return r;
}

bool EndsWithNoCase(const std::wstring& s, const wchar_t* suffix) {
    const size_t n = wcslen(suffix);
    if (s.size() < n) return false;
    return _wcsicmp(s.c_str() + s.size() - n, suffix) == 0;
}

// HBITMAP(32bpp with alpha) -> 预乘 BGRA 缓冲
bool BitmapToBgraImpl(HBITMAP bmp, std::vector<uint8_t>* out, int* ow, int* oh) {
    if (!bmp) return false;

    BITMAP bm = {};
    if (!GetObjectW(bmp, sizeof(bm), &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0) return false;

    const int w = bm.bmWidth;
    const int h = bm.bmHeight;

    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    HDC dc = GetDC(nullptr);
    if (!dc) return false;

    std::vector<uint8_t> tmp((size_t)w * h * 4, 0);
    const int lines = GetDIBits(dc, bmp, 0, (UINT)h, tmp.data(), &bi, DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc);
    if (lines != h) return false;

    // GetDIBits 出来的 BGRA 里 alpha 可能全 0（取决于来源），这时按"不透明"处理
    bool anyAlpha = false;
    for (size_t i = 3; i < tmp.size(); i += 4) {
        if (tmp[i] != 0) { anyAlpha = true; break; }
    }
    if (!anyAlpha) {
        for (size_t i = 3; i < tmp.size(); i += 4) tmp[i] = 0xFF;
    } else {
        // D2D 要预乘：把 RGB 乘上 alpha
        for (size_t i = 0; i < tmp.size(); i += 4) {
            const uint32_t a = tmp[i + 3];
            if (a == 255) continue;
            tmp[i + 0] = (uint8_t)(tmp[i + 0] * a / 255);
            tmp[i + 1] = (uint8_t)(tmp[i + 1] * a / 255);
            tmp[i + 2] = (uint8_t)(tmp[i + 2] * a / 255);
        }
    }

    *out = std::move(tmp);
    *ow = w;
    *oh = h;
    return true;
}

} // namespace

bool HBITMAPToBgra(HBITMAP bmp, std::vector<uint8_t>* bgra, int* w, int* h) {
    return BitmapToBgraImpl(bmp, bgra, w, h);
}

bool ExtractIconBgra(const std::wstring& path, int px, std::vector<uint8_t>* bgra, int* w, int* h) {
    if (path.empty() || !bgra) return false;
    *bgra = {};
    if (w) *w = 0;
    if (h) *h = 0;

    ComPtr<IShellItem> item;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item))) || !item)
        return false;

    ComPtr<IShellItemImageFactory> factory;
    if (FAILED(item.As(&factory)) || !factory) return false;

    HBITMAP bmp = nullptr;
    const SIZE req{(LONG)px, (LONG)px};
    // SIIGBF_BIGGERSIZEOK：允许返回比请求更大的原图，由调用方缩放，画质更好
    const HRESULT hr = factory->GetImage(req, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &bmp);
    if (FAILED(hr) || !bmp) return false;

    const bool ok = HBITMAPToBgra(bmp, bgra, w, h);
    DeleteObject(bmp);
    return ok;
}

std::vector<DesktopItem> EnumerateDesktopItems(int iconPx) {
    std::vector<DesktopItem> items;

    for (REFKNOWNFOLDERID fid : {FOLDERID_Desktop, FOLDERID_PublicDesktop}) {
        const std::wstring dir = KnownFolder(fid);
        if (dir.empty()) continue;

        WIN32_FIND_DATAW fd = {};
        const std::wstring pattern = dir + L"\\*";
        HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;

        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) continue;

            DesktopItem item;
            item.path = dir + L"\\" + fd.cFileName;
            item.displayName = fd.cFileName;
            // 快捷方式去掉 .lnk 后缀（与资源管理器一致）
            if (EndsWithNoCase(item.displayName, L".lnk"))
                item.displayName.resize(item.displayName.size() - 4);
            item.isFolder = false;

            if (!ExtractIconBgra(item.path, iconPx, &item.iconBgra, &item.iconW, &item.iconH))
                continue;

            items.push_back(std::move(item));
        } while (FindNextFileW(h, &fd));

        FindClose(h);

        // 文件夹（子目录）也列出来
        WIN32_FIND_DATAW fd2 = {};
        HANDLE h2 = FindFirstFileW(pattern.c_str(), &fd2);
        if (h2 == INVALID_HANDLE_VALUE) continue;
        do {
            if (!(fd2.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            if (fd2.cFileName[0] == L'.') continue;
            if (fd2.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) continue;

            DesktopItem item;
            item.path = dir + L"\\" + fd2.cFileName;
            item.displayName = fd2.cFileName;
            item.isFolder = true;
            if (!ExtractIconBgra(item.path, iconPx, &item.iconBgra, &item.iconW, &item.iconH))
                continue;
            items.push_back(std::move(item));
        } while (FindNextFileW(h2, &fd2));
        FindClose(h2);
    }

    std::sort(items.begin(), items.end(), [](const DesktopItem& a, const DesktopItem& b) {
        if (a.isFolder != b.isFolder) return a.isFolder;
        return _wcsicmp(a.displayName.c_str(), b.displayName.c_str()) < 0;
    });

    VD_LOGI(L"桌面图标枚举完成：%zu 项", items.size());
    return items;
}

bool OpenItem(const std::wstring& path) {
    if (path.empty()) return false;
    const HINSTANCE r = ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return (INT_PTR)r > 32;
}

} // namespace vd
