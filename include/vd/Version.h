// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0
//
// 版本号：展示格式 xg<YY><A><VV><P> Build<B>
//   YY 年份后两位 / A 通道 r|b|a / VV 版本两位起 / P 补丁字母 base-26 / B 构建号
// 比较时禁止字符串排序（aa 的字典序在 b 前面），一律按 (YY, 通道, VV, P, B) 整数比。
// VERSIONINFO 资源只能用四段数字，映射为 <YY>.<通道数字>.<VV>.<B>，通道 r=1 b=2 a=3。

#pragma once

#include <cstdio>
#include <cwchar>

namespace vd {

struct Version {
    int year = 26;        // YY
    char channel = 'r';   // r / b / a
    int major = 1;        // VV
    int patch = 1;        // 1..702（base-26：a..z 1..26，aa..zz 27..702）
    int build = 1;        // B

    int ChannelRank() const { return channel == 'r' ? 1 : (channel == 'b' ? 2 : 3); }

    // 语义序：>0 表示 *this 比 o 新
    int Compare(const Version& o) const {
        if (year != o.year) return year < o.year ? -1 : 1;
        if (ChannelRank() != o.ChannelRank()) return ChannelRank() < o.ChannelRank() ? -1 : 1;
        if (major != o.major) return major < o.major ? -1 : 1;
        if (patch != o.patch) return patch < o.patch ? -1 : 1;
        if (build != o.build) return build < o.build ? -1 : 1;
        return 0;
    }
};

inline const Version kVersion{26, 'r', 1, 1, 1};

// "xg26.r01.a-Build.1"
inline void FormatVersion(const Version& v, wchar_t* out, int cap) {
    wchar_t p[3] = {0, 0, 0};
    int n = v.patch;
    if (n <= 26) {
        p[0] = (wchar_t)(L'a' + n - 1);
    } else if (n <= 702) {
        p[0] = (wchar_t)(L'a' + (n - 27) / 26);
        p[1] = (wchar_t)(L'a' + (n - 27) % 26);
    }
    swprintf_s(out, (size_t)cap, L"xg%02d.%c%02d.%s-Build.%d",
               v.year, v.channel, v.major, p, v.build);
}

} // namespace vd
