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

enum class BacklogRibbon : uint8_t {
    None = 0,
    Playing = 1,
    Beaten = 2,
    Completed100 = 3,
    Backlog = 4,
};

inline const char* BacklogRibbonLabel(BacklogRibbon ribbon) {
    switch (ribbon) {
        case BacklogRibbon::Playing:      return "Playing";
        case BacklogRibbon::Beaten:       return "Beaten";
        case BacklogRibbon::Completed100: return "100%";
        case BacklogRibbon::Backlog:      return "Backlog";
        default:                          return "None";
    }
}

inline const char* BacklogRibbonSlug(BacklogRibbon ribbon) {
    switch (ribbon) {
        case BacklogRibbon::Playing:      return "playing";
        case BacklogRibbon::Beaten:       return "beaten";
        case BacklogRibbon::Completed100: return "completed_100";
        case BacklogRibbon::Backlog:      return "backlog";
        default:                          return "none";
    }
}

inline BacklogRibbon ParseBacklogRibbon(std::string_view slug) {
    if (slug == "playing") return BacklogRibbon::Playing;
    if (slug == "beaten") return BacklogRibbon::Beaten;
    if (slug == "completed_100" || slug == "100%") return BacklogRibbon::Completed100;
    if (slug == "backlog") return BacklogRibbon::Backlog;
    return BacklogRibbon::None;
}

inline BacklogRibbon NextBacklogRibbon(BacklogRibbon ribbon) {
    return static_cast<BacklogRibbon>((static_cast<uint8_t>(ribbon) + 1) % 5);
}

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

    static std::string EffectsDir(EcosystemPlatform plat) {
        return std::string(plat == EcosystemPlatform::Ctr3ds ? CTR_ROOT : PICO_ROOT) + "/effects";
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

    static std::string BacklogPath(EcosystemPlatform plat) {
        return std::string(plat == EcosystemPlatform::Ctr3ds ? CTR_ROOT : PICO_ROOT) + "/backlog.json";
    }

    static std::string ShelvesPath(EcosystemPlatform plat) {
        return std::string(plat == EcosystemPlatform::Ctr3ds ? CTR_ROOT : PICO_ROOT) + "/shelves.json";
    }

    static std::string RosalinaScreenshotsDir() {
        return "/luma/screenshots";
    }

    static std::string CheckpointSavesDir() {
        return "/3ds/Checkpoint/saves";
    }

    static std::string CheckpointExtDataDir() {
        return "/3ds/Checkpoint/extdata";
    }

    static std::string Covers3dsDir() {
        return std::string(CTR_ROOT) + "/covers/3ds";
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
    std::string guestPin = "1234";
    std::string locale = "en";
    bool highContrast = false;
    bool reducedMotion = false;
    bool autoDayNight = false;
    std::string dayThemeId = "sakura-light";
    std::string nightThemeId = "sakura";
    uint8_t dayStartHour = 7;
    uint8_t nightStartHour = 19;
    bool audioMuted = false;
    bool bgmEnabled = true;
    std::string backdropFxId = "prism-rays";

    void Clamp() {
        if (darkModeOverride > 2) darkModeOverride = 0;
        if (accentPreset > 6) accentPreset = 0;
        if (petalDensity > 3) petalDensity = 2;
        if (depth3dPercent > 100) depth3dPercent = 100;
        if (dayStartHour > 23) dayStartHour = 7;
        if (nightStartHour > 23) nightStartHour = 19;
        if (dayThemeId.empty()) dayThemeId = "sakura-light";
        if (nightThemeId.empty()) nightThemeId = "sakura";
        if (backdropFxId.empty()) backdropFxId = "prism-rays";
        if (guestPin.size() != 4) {
            guestPin = "1234";
        } else {
            for (char c : guestPin) {
                if (c < '0' || c > '9') {
                    guestPin = "1234";
                    break;
                }
            }
        }
        if (locale != "en" && locale != "es" && locale != "ja" && locale != "fr" && locale != "de") {
            locale = "en";
        }
    }
};

inline bool IsDaytimeHour(int hour24, uint8_t dayStart = 7, uint8_t nightStart = 19) {
    int h = ((hour24 % 24) + 24) % 24;
    if (dayStart == nightStart) return true;
    if (dayStart < nightStart) {
        return h >= static_cast<int>(dayStart) && h < static_cast<int>(nightStart);
    }
    return h >= static_cast<int>(dayStart) || h < static_cast<int>(nightStart);
}

inline std::string ResolveDayNightThemeId(const AuraSettings& st, int hour24) {
    if (!st.autoDayNight) return st.themeId;
    return IsDaytimeHour(hour24, st.dayStartHour, st.nightStartHour)
        ? st.dayThemeId
        : st.nightThemeId;
}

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
