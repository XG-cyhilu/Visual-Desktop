// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/Shortcuts.h"

#include "vd/Log.h"

#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace vd {

namespace {

const wchar_t* kFolderName = L"XG STUDIO";
const wchar_t* kLinkName = L"Visual Desktop 设置.lnk";

std::wstring KnownFolder(REFKNOWNFOLDERID id) {
    wchar_t* raw = nullptr;
    std::wstring r;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &raw)) && raw) r = raw;
    if (raw) CoTaskMemFree(raw);
    return r;
}

std::wstring ExePath() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return buf;
}

} // namespace

std::wstring StartMenuShortcutPath() {
    const std::wstring programs = KnownFolder(FOLDERID_Programs);
    if (programs.empty()) return std::wstring();
    return programs + L"\\" + kFolderName + L"\\" + kLinkName;
}

bool InstallStartMenuShortcut() {
    const std::wstring path = StartMenuShortcutPath();
    if (path.empty()) return false;

    // 建目录
    const std::wstring dir = path.substr(0, path.find_last_of(L'\\'));
    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);

    ComPtr<IShellLinkW> link;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))))
        return false;

    link->SetPath(ExePath().c_str());
    link->SetArguments(L"--settings");
    link->SetDescription(L"Visual Desktop 桌面网格与主题设置");
    link->SetIconLocation(ExePath().c_str(), 0);

    ComPtr<IPersistFile> file;
    if (FAILED(link.As(&file))) return false;

    const HRESULT hr = file->Save(path.c_str(), TRUE);
    if (FAILED(hr)) {
        VD_LOGW(L"开始菜单快捷方式写入失败 hr=0x%08lX", (unsigned long)hr);
        return false;
    }

    VD_LOGI(L"开始菜单快捷方式已写入：%s", path.c_str());
    return true;
}

bool RemoveStartMenuShortcut() {
    const std::wstring path = StartMenuShortcutPath();
    if (path.empty()) return false;
    if (!DeleteFileW(path.c_str())) return false;
    // 目录空了就一起删掉
    const std::wstring dir = path.substr(0, path.find_last_of(L'\\'));
    RemoveDirectoryW(dir.c_str());
    VD_LOGI(L"开始菜单快捷方式已删除");
    return true;
}

} // namespace vd
