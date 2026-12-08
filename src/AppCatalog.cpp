// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/AppCatalog.h"

#include "vd/Log.h"
#include "vd/ShellIcons.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlguid.h>
#include <wrl/client.h>

#include <algorithm>

using Microsoft::WRL::ComPtr;

namespace vd {

namespace {

std::wstring TakeCoStr(LPWSTR p) {
    std::wstring s;
    if (p) {
        s = p;
        CoTaskMemFree(p);
    }
    return s;
}

// "::{GUID}" 之类不是 AUMID，激活不了
bool LooksLikeAumid(const std::wstring& s) {
    if (s.empty()) return false;
    if (s.rfind(L"::{", 0) == 0) return false;
    // AppsFolder 里混着 win32 应用的解析路径（"D:\soft\x\y.exe"）和 URL，
    // 这些没有 AUMID，只能走 ShellExecute
    if (s.find(L"://") != std::wstring::npos) return false;
    if (s.size() > 3 && s[1] == L':' && (s[2] == L'\\' || s[2] == L'/')) return false;
    return true;
}

bool LooksLikePathOrUrl(const std::wstring& s) {
    if (s.find(L"://") != std::wstring::npos) return true;
    return s.size() > 3 && s[1] == L':' && (s[2] == L'\\' || s[2] == L'/');
}

} // namespace

std::vector<AppEntry> EnumerateShellApps(int iconPx) {
    std::vector<AppEntry> apps;
    if (iconPx <= 0) iconPx = 48;

    ComPtr<IShellItem> folder;
    if (FAILED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr,
                                    IID_PPV_ARGS(&folder))) || !folder) {
        VD_LOGW(L"应用枚举失败：打不开 FOLDERID_AppsFolder");
        return apps;
    }

    ComPtr<IEnumShellItems> e;
    if (FAILED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&e))) || !e) {
        VD_LOGW(L"应用枚举失败：AppsFolder 不支持 BHID_EnumItems");
        return apps;
    }

    ComPtr<IShellItem> child;
    while (SUCCEEDED(e->Next(1, child.ReleaseAndGetAddressOf(), nullptr)) && child) {
        AppEntry app;

        LPWSTR raw = nullptr;
        if (SUCCEEDED(child->GetDisplayName(SIGDN_DESKTOPABSOLUTEPARSING, &raw)))
            app.aumid = TakeCoStr(raw);

        if (!LooksLikeAumid(app.aumid)) continue;

        raw = nullptr;
        if (SUCCEEDED(child->GetDisplayName(SIGDN_NORMALDISPLAY, &raw)))
            app.displayName = TakeCoStr(raw);
        if (app.displayName.empty()) app.displayName = app.aumid;

        // 图标：直接对 shell item 请求图像，省一次解析
        ComPtr<IShellItemImageFactory> factory;
        if (FAILED(child.As(&factory)) || !factory) continue;

        HBITMAP bmp = nullptr;
        const SIZE req{(LONG)iconPx, (LONG)iconPx};
        if (FAILED(factory->GetImage(req, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &bmp)) || !bmp)
            continue;

        const bool ok = HBITMAPToBgra(bmp, &app.iconBgra, &app.iconW, &app.iconH);
        DeleteObject(bmp);
        if (!ok || app.iconBgra.empty()) continue;

        apps.push_back(std::move(app));
    }

    std::sort(apps.begin(), apps.end(), [](const AppEntry& a, const AppEntry& b) {
        return _wcsicmp(a.displayName.c_str(), b.displayName.c_str()) < 0;
    });

    VD_LOGI(L"应用枚举完成：%zu 项（含图标）", apps.size());
    return apps;
}

bool LaunchApp(const AppEntry& app) {
    if (app.aumid.empty()) return false;

    // 1) 真 AUMID：走激活管理器（UWP 与部分 win32 应用都认）
    if (LooksLikeAumid(app.aumid)) {
        ComPtr<IApplicationActivationManager> mgr;
        if (SUCCEEDED(CoCreateInstance(CLSID_ApplicationActivationManager, nullptr, CLSCTX_LOCAL_SERVER,
                                       IID_PPV_ARGS(&mgr))) && mgr) {
            DWORD pid = 0;
            if (SUCCEEDED(mgr->ActivateApplication(app.aumid.c_str(), nullptr, AO_NONE, &pid)) && pid != 0)
                return true;
        }
    }

    // 2) 让 shell 按 AppsFolder 命名空间解（"{GUID}\x.exe" 这类相对路径靠这个）
    {
        const std::wstring target = L"shell:AppsFolder\\" + app.aumid;
        const HINSTANCE r = ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        if ((INT_PTR)r > 32) return true;
    }

    // 3) 裸路径 / URL：直接丢给 shell
    if (LooksLikePathOrUrl(app.aumid)) {
        const HINSTANCE r = ShellExecuteW(nullptr, L"open", app.aumid.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        if ((INT_PTR)r > 32) return true;
    }

    VD_LOGW(L"应用激活全部失败：%s", app.aumid.c_str());
    return false;
}

} // namespace vd
