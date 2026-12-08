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
const wchar_t* kLaunchLinkName = L"Visual Desktop.lnk";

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

std::wstring StartMenuLaunchShortcutPath() {
    const std::wstring programs = KnownFolder(FOLDERID_Programs);
    if (programs.empty()) return std::wstring();
    return programs + L"\\" + kFolderName + L"\\" + kLaunchLinkName;
}

namespace {

bool WriteLink(const std::wstring& path, const wchar_t* args, const wchar_t* desc) {
    if (path.empty()) return false;

    const std::wstring dir = path.substr(0, path.find_last_of(L'\\'));
    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);

    ComPtr<IShellLinkW> link;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))))
        return false;

    link->SetPath(ExePath().c_str());
    link->SetArguments(args);
    link->SetDescription(desc);
    link->SetIconLocation(ExePath().c_str(), 0);

    ComPtr<IPersistFile> file;
    if (FAILED(link.As(&file))) return false;

    if (FAILED(file->Save(path.c_str(), TRUE))) {
        VD_LOGW(L"开始菜单快捷方式写入失败：%s", path.c_str());
        return false;
    }
    VD_LOGI(L"开始菜单快捷方式已写入：%s", path.c_str());
    return true;
}

} // namespace

bool InstallStartMenuShortcut() {
    return WriteLink(StartMenuShortcutPath(), L"--settings", L"Visual Desktop 网格与主题设置");
}

bool InstallStartMenuLaunchShortcut() {
    return WriteLink(StartMenuLaunchShortcutPath(), L"", L"Visual Desktop 桌面层");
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
