// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/Settings.h"

#include "vd/Log.h"
#include "vd/Paths.h"

#include <xgcfg/xgcfg.h>

#include <cstdio>

namespace vd {

namespace {

xgcfg::Config& Cfg() {
    static xgcfg::Config c;
    return c;
}

std::string FormatHexColor(uint32_t c);

void ApplyDefaults(xgcfg::Config& c, const AppSettings& s) {
    c.Set("desktop.grid.cols", xgcfg::Value((int64_t)s.gridCols));
    c.Set("desktop.grid.rows", xgcfg::Value((int64_t)s.gridRows));
    c.Set("desktop.grid.columnMajor", xgcfg::Value(s.columnMajor));
    c.Set("theme.mode", xgcfg::Value(s.themeMode));
    c.Set("theme.seed", xgcfg::Value(FormatHexColor(s.themeSeed)));
}

uint32_t ParseHexColor(const std::string& s, uint32_t fallback) {
    std::string v = s;
    if (!v.empty() && v[0] == '#') v.erase(0, 1);
    if (v.size() != 6 && v.size() != 8) return fallback;
    uint32_t out = 0;
    for (char c : v) {
        out <<= 4;
        if (c >= '0' && c <= '9') out |= (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') out |= (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') out |= (uint32_t)(c - 'A' + 10);
        else return fallback;
    }
    if (v.size() == 6) out |= 0xFF000000u;
    return out;
}

std::string FormatHexColor(uint32_t c) {
    char buf[16] = {};
    sprintf_s(buf, sizeof(buf), "#%08X", c);
    return buf;
}

} // namespace

AppSettings LoadSettings() {
    AppSettings s;
    EnsureDataDirs();

    const std::wstring path = SettingsPath();
    std::string err;

    if (!Cfg().Load(path, &err)) {
        VD_LOGI(L"设置文件不存在或读取失败，写入默认：%s", path.c_str());
        Cfg().Clear();
        ApplyDefaults(Cfg(), s);
        if (!Cfg().Save(&err)) VD_LOGW(L"默认设置写入失败：%hs", err.c_str());
        return s;
    }

    s.gridCols = (int)Cfg().GetInt("desktop.grid.cols", s.gridCols);
    s.gridRows = (int)Cfg().GetInt("desktop.grid.rows", s.gridRows);
    s.columnMajor = Cfg().GetBool("desktop.grid.columnMajor", s.columnMajor);
    s.themeMode = Cfg().GetString("theme.mode", s.themeMode);
    s.themeSeed = ParseHexColor(Cfg().GetString("theme.seed", FormatHexColor(s.themeSeed)), s.themeSeed);

    // 文件里缺的键补回去，方便用户手改时知道有哪些项
    if (!Cfg().Has("desktop.grid.cols")) Cfg().Set("desktop.grid.cols", xgcfg::Value((int64_t)s.gridCols));
    if (!Cfg().Has("desktop.grid.rows")) Cfg().Set("desktop.grid.rows", xgcfg::Value((int64_t)s.gridRows));
    if (!Cfg().Has("desktop.grid.columnMajor"))
        Cfg().Set("desktop.grid.columnMajor", xgcfg::Value(s.columnMajor));
    if (!Cfg().Has("theme.mode")) Cfg().Set("theme.mode", xgcfg::Value(s.themeMode));
    if (!Cfg().Has("theme.seed")) Cfg().Set("theme.seed", xgcfg::Value(FormatHexColor(s.themeSeed)));
    if (Cfg().Dirty()) Cfg().Save(&err);

    VD_LOGI(L"设置已载入：网格 %dx%d，%s填充", s.gridCols, s.gridRows,
            s.columnMajor ? L"列优先" : L"行优先");
    return s;
}

bool SaveSettings(const AppSettings& s) {
    EnsureDataDirs();
    ApplyDefaults(Cfg(), s);
    std::string err;
    if (!Cfg().Save(&err)) {
        VD_LOGW(L"设置保存失败：%hs", err.c_str());
        return false;
    }
    return true;
}

} // namespace vd
