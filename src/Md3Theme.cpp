// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

#include "vd/Md3Theme.h"

#include "vd/Log.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace vd {

using xgui::Clampf;

namespace {

float SrgbToLinear(float c) {
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

float LinearToSrgb(float c) {
    if (c <= 0.f) return 0.f;
    if (c >= 1.f) return 1.f;
    return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.f / 2.4f) - 0.055f;
}

// sRGB(0..1, gamma) -> OKLab
void RgbToOklab(float r, float g, float b, float* L, float* A, float* B) {
    const float lr = SrgbToLinear(r);
    const float lg = SrgbToLinear(g);
    const float lb = SrgbToLinear(b);

    const float l = 0.4122214708f * lr + 0.5363325363f * lg + 0.0514459929f * lb;
    const float m = 0.2119034982f * lr + 0.6806995451f * lg + 0.1073969566f * lb;
    const float s = 0.0883024619f * lr + 0.2817188376f * lg + 0.6299787005f * lb;

    const float l_ = std::cbrt(l);
    const float m_ = std::cbrt(m);
    const float s_ = std::cbrt(s);

    *L = 0.2104542553f * l_ + 0.7936177850f * m_ - 0.0040720468f * s_;
    *A = 1.9779984951f * l_ - 2.4285922050f * m_ + 0.4505937099f * s_;
    *B = 0.0259040371f * l_ + 0.7827717662f * m_ - 0.8086757660f * s_;
}

// OKLab -> linear sRGB（可能超出 [0,1]，调用方负责 gamut 处理）
void OklabToLinear(float L, float A, float B, float* r, float* g, float* b) {
    const float l_ = L + 0.3963377774f * A + 0.2158037573f * B;
    const float m_ = L - 0.1055613458f * A - 0.0638541728f * B;
    const float s_ = L - 0.0894841775f * A - 1.2914855480f * B;

    const float l = l_ * l_ * l_;
    const float m = m_ * m_ * m_;
    const float s = s_ * s_ * s_;

    *r = +4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s;
    *g = -1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s;
    *b = -0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * s;
}

bool InGamut(float r, float g, float b) {
    const float eps = 0.0005f;
    return r >= -eps && r <= 1.f + eps && g >= -eps && g <= 1.f + eps && b >= -eps &&
           b <= 1.f + eps;
}

// tone(0..100, MD3 的 L*) -> OKLab 的 L。
// MD3 的 tone 是 CIELAB 的 L*；这里先还原成相对亮度 Y，再取立方根，
// 灰色下 OKLab 的 L 恰好等于 Y^(1/3)，彩色下也足够接近，观感与 MD3 一致。
float LFromTone(float tone) {
    const float t = Clampf(tone, 0.f, 100.f);
    const float Y = t <= 8.f ? t / 903.2963f : std::pow((t + 16.f) / 116.f, 3.f);
    return std::cbrt((std::max)(Y, 0.f));
}

} // namespace

Oklch ToOklch(Color c) {
    float L = 0.f, A = 0.f, B = 0.f;
    RgbToOklab(Clampf(c.r, 0.f, 1.f), Clampf(c.g, 0.f, 1.f), Clampf(c.b, 0.f, 1.f), &L, &A, &B);
    Oklch v;
    v.L = L;
    v.C = std::sqrt(A * A + B * B);
    v.H = std::fmod(std::atan2(B, A) * 57.29578f + 360.f, 360.f);
    return v;
}

Color FromOklch(Oklch v) {
    const float H = std::fmod(v.H + 360.f, 360.f) * 0.0174532925f;   // 弧度
    const float L = Clampf(v.L, 0.f, 1.f);
    float C = (std::max)(0.f, v.C);

    auto toRgb = [&](float cc, float* r, float* g, float* b) {
        OklabToLinear(L, cc * std::cos(H), cc * std::sin(H), r, g, b);
    };

    float r = 0.f, g = 0.f, b = 0.f;
    toRgb(C, &r, &g, &b);
    if (!InGamut(r, g, b)) {
        // 二分降彩度，16 次足够到 1e-5 精度
        float lo = 0.f, hi = C;
        for (int i = 0; i < 16; ++i) {
            const float mid = (lo + hi) * 0.5f;
            toRgb(mid, &r, &g, &b);
            if (InGamut(r, g, b)) lo = mid; else hi = mid;
        }
        C = lo;
        toRgb(C, &r, &g, &b);
    }

    return Color(LinearToSrgb(r), LinearToSrgb(g), LinearToSrgb(b), 1.f);
}

Color Tone(float hueDeg, float chromaMax, float tone) {
    Oklch v;
    v.L = LFromTone(tone);
    v.C = chromaMax;
    v.H = hueDeg;
    return FromOklch(v);
}

Color SeedFromWallpaper(const WallpaperImage& img) {
    const Color fallback = Color::Hex(0xFF6750A4);   // MD3 默认种子紫

    if (img.w <= 0 || img.h <= 0 || img.bgra.empty()) return fallback;

    struct Bin {
        float weight = 0.f;
        float r = 0.f, g = 0.f, b = 0.f;
        int count = 0;
    };
    constexpr int kHueBins = 12;    // 30° 一桶
    constexpr int kChromaBins = 4;  // 0..0.08 / 0.08..0.16 / 0.16..0.24 / 0.24+
    std::vector<Bin> bins((size_t)(kHueBins * kChromaBins));

    const int stepX = (std::max)(1, img.w / 96);
    const int stepY = (std::max)(1, img.h / 96);

    for (int y = 0; y < img.h; y += stepY) {
        const uint8_t* row = img.bgra.data() + (size_t)y * img.w * 4;
        for (int x = 0; x < img.w; x += stepX) {
            const uint8_t* p = row + (size_t)x * 4;
            const Color c(p[2] / 255.f, p[1] / 255.f, p[0] / 255.f, 1.f);
            const Oklch o = ToOklch(c);
            if (o.L < 0.20f || o.L > 0.90f) continue;   // 过暗/过亮的像素不带色相信息
            if (o.C < 0.015f) continue;                 // 灰阶像素不投票

            int hb = (int)(o.H / 30.f);
            if (hb < 0) hb = 0;
            if (hb >= kHueBins) hb = kHueBins - 1;
            int cb = (int)(o.C / 0.08f);
            if (cb >= kChromaBins) cb = kChromaBins - 1;

            Bin& bin = bins[(size_t)(hb * kChromaBins + cb)];
            // 彩度高的像素更能代表"主题色"，但也不能让一小块荧光色独占
            const float w = 0.35f + (std::min)(o.C, 0.30f) * 5.f;
            bin.weight += w;
            bin.r += c.r * w;
            bin.g += c.g * w;
            bin.b += c.b * w;
            bin.count += 1;
        }
    }

    const Bin* best = nullptr;
    for (const Bin& bin : bins) {
        if (bin.weight <= 0.f) continue;
        if (!best || bin.weight > best->weight) best = &bin;
    }

    if (!best || best->weight < 1.0f) {
        VD_LOGD(L"壁纸没有可用的彩色像素，退回默认种子色");
        return fallback;
    }

    Color seed(best->r / best->weight, best->g / best->weight, best->b / best->weight, 1.f);

    // 提取出来的 seed 可能偏灰（大量低饱和像素平均），压低彩度下限再交出去
    Oklch o = ToOklch(seed);
    if (o.C < 0.05f) {
        o.C = 0.05f;
        seed = FromOklch(o);
    }
    // 亮度收进 35..70 区间，避免"几乎全黑"的壁纸产出看不出来的主题色
    if (o.L < 0.35f || o.L > 0.70f) {
        o.L = Clampf(o.L, 0.35f, 0.70f);
        seed = FromOklch(o);
    }

    VD_LOGI(L"种子色 R=%.3f G=%.3f B=%.3f (hue=%.1f C=%.3f L=%.3f)", seed.r, seed.g, seed.b,
            o.H, o.C, o.L);
    return seed;
}

bool SystemUsesDarkTheme() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0,
                      KEY_READ, &key) != ERROR_SUCCESS)
        return false;

    DWORD v = 1, size = sizeof(v), type = 0;
    const LONG r = RegQueryValueExW(key, L"AppsUseLightTheme", nullptr, &type,
                                    reinterpret_cast<LPBYTE>(&v), &size);
    RegCloseKey(key);
    if (r != ERROR_SUCCESS || type != REG_DWORD) return false;
    return v == 0;
}

void Md3Theme::Build(Color seedRgb, bool darkMode) {
    dark = darkMode;
    seed = seedRgb;

    Oklch s = ToOklch(seedRgb);
    if (!std::isfinite(s.H)) s.H = 0.f;
    const float h = s.H;
    const float h3 = std::fmod(h + 60.f, 360.f);
    const float hErr = 25.f;

    // 彩度上限按 MD3 的观感定：primary 最艳，neutral 几乎没有色相
    constexpr float kPrimaryC = 0.130f;
    constexpr float kSecondaryC = 0.055f;
    constexpr float kTertiaryC = 0.085f;
    constexpr float kNeutralC = 0.008f;
    constexpr float kNeutralVarC = 0.022f;
    constexpr float kErrorC = 0.160f;

    auto p = [&](float tone) { return Tone(h, kPrimaryC, tone); };
    auto n = [&](float tone) { return Tone(h, kNeutralC, tone); };
    auto nv = [&](float tone) { return Tone(h, kNeutralVarC, tone); };
    auto sec = [&](float tone) { return Tone(h, kSecondaryC, tone); };
    auto ter = [&](float tone) { return Tone(h3, kTertiaryC, tone); };
    auto err = [&](float tone) { return Tone(hErr, kErrorC, tone); };

    Md3Colors& c = colors;

    if (!dark) {
        c.primary = p(40);
        c.onPrimary = p(100);
        c.primaryContainer = p(90);
        c.onPrimaryContainer = p(10);

        c.secondary = sec(40);
        c.onSecondary = sec(100);
        c.secondaryContainer = sec(90);
        c.onSecondaryContainer = sec(10);

        c.tertiary = ter(40);
        c.onTertiary = ter(100);
        c.tertiaryContainer = ter(90);
        c.onTertiaryContainer = ter(10);

        c.error = err(40);
        c.onError = err(100);
        c.errorContainer = err(90);
        c.onErrorContainer = err(10);

        c.surface = n(98);
        c.onSurface = n(10);
        c.surfaceVariant = nv(90);
        c.onSurfaceVariant = nv(30);

        c.surfaceContainerLowest = n(100);
        c.surfaceContainerLow = n(96);
        c.surfaceContainer = n(94);
        c.surfaceContainerHigh = n(92);
        c.surfaceContainerHighest = n(90);

        c.outline = nv(50);
        c.outlineVariant = nv(80);
        c.scrim = n(0);
        c.inverseSurface = n(20);
        c.inverseOnSurface = n(95);
        c.inversePrimary = p(80);
    } else {
        c.primary = p(80);
        c.onPrimary = p(20);
        c.primaryContainer = p(30);
        c.onPrimaryContainer = p(90);

        c.secondary = sec(80);
        c.onSecondary = sec(20);
        c.secondaryContainer = sec(30);
        c.onSecondaryContainer = sec(90);

        c.tertiary = ter(80);
        c.onTertiary = ter(20);
        c.tertiaryContainer = ter(30);
        c.onTertiaryContainer = ter(90);

        c.error = err(80);
        c.onError = err(20);
        c.errorContainer = err(30);
        c.onErrorContainer = err(90);

        c.surface = n(6);
        c.onSurface = n(90);
        c.surfaceVariant = nv(30);
        c.onSurfaceVariant = nv(80);

        c.surfaceContainerLowest = n(4);
        c.surfaceContainerLow = n(10);
        c.surfaceContainer = n(12);
        c.surfaceContainerHigh = n(17);
        c.surfaceContainerHighest = n(22);

        c.outline = nv(60);
        c.outlineVariant = nv(30);
        c.scrim = n(0);
        c.inverseSurface = n(90);
        c.inverseOnSurface = n(20);
        c.inversePrimary = p(40);
    }

    VD_LOGI(L"MD3 主题构建完成 dark=%d hue=%.1f primary=#%06X", dark ? 1 : 0, h,
            (unsigned)(c.primary.Key() & 0x00FFFFFFu));
}

} // namespace vd
