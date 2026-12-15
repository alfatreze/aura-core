#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace aura {

/// @brief 8-bit per channel RGB color.
struct Rgb8 {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;

    constexpr Rgb8() = default;
    constexpr Rgb8(uint8_t red, uint8_t green, uint8_t blue) : r(red), g(green), b(blue) {}

    constexpr bool operator==(const Rgb8& other) const = default;
};

/// @brief 5-bit per channel RGB color for Nintendo DS hardware palettes.
struct Rgb5 {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;

    constexpr Rgb5() = default;
    constexpr Rgb5(uint8_t red, uint8_t green, uint8_t blue) : r(red), g(green), b(blue) {}

    constexpr uint16_t ToRgb555() const {
        return static_cast<uint16_t>((r & 0x1F) | ((g & 0x1F) << 5) | ((b & 0x1F) << 10));
    }

    static constexpr Rgb5 FromRgb8(Rgb8 c) {
        return Rgb5(static_cast<uint8_t>(c.r >> 3), static_cast<uint8_t>(c.g >> 3), static_cast<uint8_t>(c.b >> 3));
    }

    constexpr bool operator==(const Rgb5& other) const = default;
};

/// @brief Derived RGBA/RGB colors for the cover-tinted 3D beveled glass prism hero.
struct GlassPrismPalette {
    Rgb8 baseTint;       // Translucent acrylic glass body tint derived from cover accent
    Rgb8 bevelEdgeTint;  // Extruded side/bottom glass thickness edge tint
    Rgb8 specularRim;    // Crisp moving edge reflection highlight color
    Rgb8 innerGlow;      // Ambient refraction wash inside the prism border
    Rgb8 causticPool;    // Colored light pool cast underneath the floating case
    uint8_t bodyAlpha = 76;
    uint8_t causticAlpha = 140;
};

inline constexpr uint8_t LerpU8(uint8_t a, uint8_t b, float t) {
    float clamped = std::clamp(t, 0.0f, 1.0f);
    return static_cast<uint8_t>(std::lround(static_cast<float>(a) + (static_cast<float>(b) - static_cast<float>(a)) * clamped));
}

inline constexpr Rgb8 MixColor(Rgb8 a, Rgb8 b, float t) {
    return Rgb8(LerpU8(a.r, b.r, t), LerpU8(a.g, b.g, t), LerpU8(a.b, b.b, t));
}

inline double LinearizeChannel(uint8_t c) {
    double v = static_cast<double>(c) / 255.0;
    return (v <= 0.03928) ? (v / 12.92) : std::pow((v + 0.055) / 1.055, 2.4);
}

/// @brief Computes WCAG relative luminance in [0.0, 1.0].
inline double RelativeLuminance(Rgb8 c) {
    return 0.2126 * LinearizeChannel(c.r) + 0.7152 * LinearizeChannel(c.g) + 0.0722 * LinearizeChannel(c.b);
}

/// @brief Computes WCAG 2.x contrast ratio in [1.0, 21.0].
inline double ContrastRatio(Rgb8 a, Rgb8 b) {
    double la = RelativeLuminance(a);
    double lb = RelativeLuminance(b);
    double hi = std::max(la, lb);
    double lo = std::min(la, lb);
    return (hi + 0.05) / (lo + 0.05);
}

/// @brief Derives a high-contrast accent ink shade for text and badges on light or dark themes.
inline Rgb8 ContrastAccentInk(Rgb8 raw, bool isLightTheme) {
    if (!isLightTheme) {
        // Ensure bright readable pastel on dark surfaces (luminance floor).
        if (RelativeLuminance(raw) < 0.28) {
            return MixColor(raw, Rgb8(255, 255, 255), 0.35f);
        }
        return raw;
    }

    // Deepen light-theme ink while preserving hue until contrast against paper background is comfortable.
    Rgb8 darkened(
        static_cast<uint8_t>((static_cast<uint16_t>(raw.r) * 142) / 255),
        static_cast<uint8_t>((static_cast<uint16_t>(raw.g) * 132) / 255),
        static_cast<uint8_t>((static_cast<uint16_t>(raw.b) * 142) / 255));
    const Rgb8 lightPaper(247, 235, 242);
    for (int step = 0; step < 5 && ContrastRatio(darkened, lightPaper) < 4.5; ++step) {
        darkened = MixColor(darkened, Rgb8(22, 12, 26), 0.22f);
    }
    return darkened;
}

/// @brief Computes readable button foreground ink (dark ink on bright fills, white ink on deep fills).
inline Rgb8 ContrastOnAccentFill(Rgb8 accentFill) {
    const Rgb8 darkInk(38, 16, 30);
    const Rgb8 whiteInk(255, 255, 255);
    return ContrastRatio(accentFill, whiteInk) >= ContrastRatio(accentFill, darkInk) ? whiteInk : darkInk;
}

/// @brief Builds the cover-tinted glass prism palette for top-screen floating box art.
inline GlassPrismPalette DeriveGlassPrismPalette(Rgb8 coverColor, bool isLightTheme) {
    GlassPrismPalette out;
    const Rgb8 pureWhite(255, 255, 255);
    out.baseTint = MixColor(coverColor, pureWhite, isLightTheme ? 0.34f : 0.20f);
    out.bevelEdgeTint = isLightTheme
        ? MixColor(coverColor, Rgb8(40, 26, 48), 0.18f)
        : MixColor(coverColor, pureWhite, 0.30f);
    out.specularRim = MixColor(coverColor, pureWhite, 0.78f);
    out.innerGlow = MixColor(coverColor, pureWhite, isLightTheme ? 0.42f : 0.48f);
    out.causticPool = isLightTheme
        ? MixColor(coverColor, Rgb8(180, 120, 160), 0.10f)
        : MixColor(coverColor, pureWhite, 0.22f);
    out.bodyAlpha = isLightTheme ? 92 : 76;
    out.causticAlpha = isLightTheme ? 108 : 145;
    return out;
}

}  // namespace aura
