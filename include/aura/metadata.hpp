#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

namespace aura {

enum class EcosystemPlatform : uint8_t {
    Ctr3ds = 0,   // Uses /_aura/ primary root on 3DS SD
    NtrPico = 1,  // Uses /_pico/ primary root for DSpico / Pico-Loader compatibility
};

struct AuraPaths {
    static constexpr const char* CTR_ROOT = "/_aura";
    static constexpr const char* PICO_ROOT = "/_pico";
    static constexpr const char* SWITCHER_ROOT = "/_switcher";

    static std::string SettingsPath(EcosystemPlatform plat) {
        return std::string(plat == EcosystemPlatform::Ctr3ds ? CTR_ROOT : PICO_ROOT) + "/settings.json";
    }

    static std::string ThemesDir(EcosystemPlatform plat) {
        return std::string(plat == EcosystemPlatform::Ctr3ds ? CTR_ROOT : PICO_ROOT) + "/themes";
    }

    static std::string ThemeJsonPath(EcosystemPlatform plat, std::string_view themeId) {
        return ThemesDir(plat) + "/" + std::string(themeId) + "/theme.json";
    }

    static std::string SavesDir(EcosystemPlatform plat) {
        return std::string(plat == EcosystemPlatform::Ctr3ds ? CTR_ROOT : PICO_ROOT) + "/saves";
    }

    static std::string CoversDir(EcosystemPlatform plat, std::string_view subdir = "nds") {
        return std::string(plat == EcosystemPlatform::Ctr3ds ? CTR_ROOT : PICO_ROOT) + "/covers/" + std::string(subdir);
    }

    static std::string NotesDir(EcosystemPlatform plat) {
        return std::string(plat == EcosystemPlatform::Ctr3ds ? CTR_ROOT : PICO_ROOT) + "/notes";
    }

    static std::string LogsDir(EcosystemPlatform plat) {
        return std::string(plat == EcosystemPlatform::Ctr3ds ? CTR_ROOT : PICO_ROOT) + "/logs";
    }

    static std::string BackupsDir(EcosystemPlatform plat) {
        return std::string(plat == EcosystemPlatform::Ctr3ds ? CTR_ROOT : PICO_ROOT) + "/backups";
    }
};

struct AuraSettings {
    std::string themeId = "sakura";
    uint8_t darkModeOverride = 0;   // 0 = Auto, 1 = Force Dark, 2 = Force Light
    uint8_t accentPreset = 0;       // 0 = Theme Default
    uint8_t petalDensity = 2;       // 0 = Off, 1 = Low, 2 = Med, 3 = High
    uint8_t depth3dPercent = 80;    // 0..100 (3DS only)
    bool glassPrismHero = true;
    bool frostedGlass = true;
    bool lumaAutoboot = true;
    bool kioskMode = false;
    std::string locale = "en";
    bool highContrast = false;
    bool reducedMotion = false;

    void Clamp() {
        if (darkModeOverride > 2) darkModeOverride = 0;
        if (accentPreset > 6) accentPreset = 0;
        if (petalDensity > 3) petalDensity = 2;
        if (depth3dPercent > 100) depth3dPercent = 100;
        if (locale != "en" && locale != "es" && locale != "ja" && locale != "fr" && locale != "de") {
            locale = "en";
        }
    }
};

/// @brief Safely extracts up to 4 uppercase/printable ROM code chars without precision formatting.
inline void CopyGameCode4(char* dst, size_t dstSize, const char* gameCode) {
    if (!dst || dstSize == 0) return;
    if (!gameCode) {
        dst[0] = '\0';
        return;
    }
    size_t i = 0;
    while (i < 4 && (i + 1) < dstSize && gameCode[i] != '\0') {
        dst[i] = gameCode[i];
        ++i;
    }
    dst[i] = '\0';
}

/// @brief Formats a 64-bit 3DS Title ID as 16 uppercase hex characters (for on-demand (i) sheets).
inline std::string FormatTitleIdHex(uint64_t titleId) {
    char buf[17];
    std::snprintf(buf, sizeof(buf), "%016llX", static_cast<unsigned long long>(titleId));
    return std::string(buf);
}

/// @brief Packs calendar date in Fat/Aura 16-bit packed format: bits [15:9]=year-2000, [8:5]=month, [4:0]=day.
inline constexpr uint16_t PackDate(int year, int month, int day) {
    int y = (year >= 2000) ? (year - 2000) : 0;
    return static_cast<uint16_t>(((y & 0x7F) << 9) | ((month & 0x0F) << 5) | (day & 0x1F));
}

/// @brief Picks the newest recorded play date when the hardware RTC lags behind recent play logs.
inline uint16_t ResolveActivityAnchorDate(uint16_t rtcToday, const uint16_t* recordedDates, size_t count) {
    uint16_t anchor = rtcToday;
    if (!recordedDates) return anchor;
    for (size_t i = 0; i < count; ++i) {
        if (recordedDates[i] > anchor) {
            anchor = recordedDates[i];
        }
    }
    return anchor;
}

}  // namespace aura
