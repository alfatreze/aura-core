#pragma once

#include "aura_hotkeys.h"
#include "aura_resolve_save.h"
#include "color.hpp"
#include "theme.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace aura {

struct UserProfile {
    static constexpr uint8_t kMaxAvatarId = 11;

    std::string uid8 = "owner001";
    std::string displayName = "Owner";
    uint8_t avatarId = 0;
    Rgb8 accentColor{255, 141, 184};
    std::string pinCombo;  // Optional 4-char D-pad/ABXY kid-lock (e.g. "UDLR"); NOT security.
    std::string themeId = "sakura";
    std::string backdropFxId = "prism-rays";
    int8_t languageOverride = -1;  // -1 = Auto/System, 0..5 = DS v4 gameLanguage
    uint16_t exitComboKeys = AURA_DEFAULT_QUICK_RETURN;
    bool isOwner = true;
};

struct ProfilesManifest {
    static constexpr uint32_t kSchemaVersion = 1;
    uint32_t schemaVersion = kSchemaVersion;
    std::string activeUid = "owner001";
    bool showBootPicker = true;
    std::vector<UserProfile> profiles;
};

struct ProfilePaths {
    static constexpr const char* ManifestPath() { return "/_aura/profiles/profiles.json"; }
    static constexpr const char* QuarantineDir() { return "/_aura/profiles/.quarantine"; }
    static constexpr const char* ActiveSaveOwnerPath() { return "/_aura/profiles/active_save_owner.json"; }
    static constexpr const char* SwapJournalPath() { return "/_aura/profiles/.swap_journal.json"; }
    static constexpr const char* LaunchStatePath() { return "/_aura/state/launch.json"; }

    static std::string ProfileDir(std::string_view uid8) {
        return std::string("/_aura/p/") + std::string(uid8);
    }
    static std::string ProfileJsonPath(std::string_view uid8) {
        return ProfileDir(uid8) + "/profile.json";
    }
    static std::string FavoritesPath(std::string_view uid8) {
        return ProfileDir(uid8) + "/favorites.json";
    }
    static std::string RecentsPath(std::string_view uid8) {
        return ProfileDir(uid8) + "/recents.json";
    }
    static std::string PlaytimePath(std::string_view uid8) {
        return ProfileDir(uid8) + "/playtime.json";
    }
    static std::string FoldersPath(std::string_view uid8) {
        return ProfileDir(uid8) + "/folders.json";
    }
    static std::string CheatsDir(std::string_view uid8) {
        return ProfileDir(uid8) + "/cheats";
    }
    static std::string NdsSavesDir(std::string_view uid8) {
        return ProfileDir(uid8) + "/nds";
    }
    static std::string Ctr3dsSavesDir(std::string_view uid8) {
        return ProfileDir(uid8) + "/3ds";
    }
};

inline std::string SanitizeProfileUid8(std::string_view raw) {
    std::string out;
    out.reserve(8);
    for (char c : raw) {
        if (out.size() >= 8) break;
        unsigned char uc = static_cast<unsigned char>(c);
        if ((uc >= 'a' && uc <= 'z') || (uc >= '0' && uc <= '9')) {
            out.push_back(static_cast<char>(uc));
        } else if (uc >= 'A' && uc <= 'Z') {
            out.push_back(static_cast<char>(uc - 'A' + 'a'));
        }
    }
    if (out.empty()) out = "guest001";
    return out;
}

inline std::string GenerateProfileUid8(std::string_view displayName, uint32_t salt) {
    std::string prefix;
    for (char c : displayName) {
        if (prefix.size() >= 4) break;
        unsigned char uc = static_cast<unsigned char>(c);
        if (std::isalnum(uc)) prefix.push_back(static_cast<char>(std::tolower(uc)));
    }
    while (prefix.size() < 4) prefix.push_back('p');

    uint32_t h = 2166136261u ^ salt;
    for (char c : displayName) {
        h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
    }
    char suffix[5]{};
    std::snprintf(suffix, sizeof(suffix), "%04x", static_cast<unsigned>(h & 0xFFFFu));
    return prefix + std::string(suffix);
}

inline bool IsValidKidLockPin(std::string_view pin) {
    if (pin.empty()) return true;  // Empty = kid-lock disabled
    if (pin.size() != 4) return false;
    for (char c : pin) {
        char up = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (up != 'U' && up != 'D' && up != 'L' && up != 'R' &&
            up != 'A' && up != 'B' && up != 'X' && up != 'Y') {
            return false;
        }
    }
    return true;
}

inline bool VerifyKidLockPin(const UserProfile& p, std::string_view attempt) {
    if (p.pinCombo.empty()) return true;
    if (attempt.size() != p.pinCombo.size()) return false;
    for (size_t i = 0; i < attempt.size(); ++i) {
        if (std::toupper(static_cast<unsigned char>(attempt[i])) !=
            std::toupper(static_cast<unsigned char>(p.pinCombo[i]))) {
            return false;
        }
    }
    return true;
}

inline Rgb8 ProfileAvatarPresetColor(uint8_t avatarId) {
    static constexpr Rgb8 kPalette[12] = {
        {255, 141, 184}, {108, 184, 255}, {110, 227, 174}, {255, 197, 107},
        {184, 146, 255}, {255, 123, 142}, {99, 220, 232},  {155, 229, 100},
        {255, 165, 99},  {240, 130, 215}, {132, 168, 255}, {245, 214, 118},
    };
    return kPalette[avatarId % 12];
}

inline UserProfile DefaultOwnerProfile() {
    UserProfile p;
    p.uid8 = "owner001";
    p.displayName = "Owner";
    p.avatarId = 0;
    p.accentColor = ProfileAvatarPresetColor(0);
    p.pinCombo.clear();
    p.themeId = "sakura";
    p.backdropFxId = "prism-rays";
    p.languageOverride = -1;
    p.exitComboKeys = AURA_DEFAULT_QUICK_RETURN;
    p.isOwner = true;
    return p;
}

inline void ClampUserProfile(UserProfile& p) {
    p.uid8 = SanitizeProfileUid8(p.uid8);
    if (p.displayName.empty()) p.displayName = p.isOwner ? "Owner" : "Player";
    if (p.displayName.size() > 24) p.displayName.resize(24);
    for (char& c : p.displayName) {
        if (static_cast<unsigned char>(c) < 32 || c == '"' || c == '\\') c = ' ';
    }
    p.avatarId = static_cast<uint8_t>(p.avatarId % 12);
    if (!IsValidKidLockPin(p.pinCombo)) p.pinCombo.clear();
    if (p.themeId.empty()) p.themeId = "sakura";
    if (p.backdropFxId.empty()) p.backdropFxId = "prism-rays";
    if (p.languageOverride < -1 || p.languageOverride > 5) p.languageOverride = -1;
    p.exitComboKeys &= 0x0FFFu;
    if (aura_hotkey_popcount(p.exitComboKeys) < 2) p.exitComboKeys = AURA_DEFAULT_QUICK_RETURN;
}

inline bool IsSharedSaveNoticeRequired(bool isDsiWare, bool isHomebrew, bool isCart, bool isNandSave) {
    return isDsiWare || isHomebrew || isCart || isNandSave;
}

inline std::string SerializeProfileJson(const UserProfile& in) {
    UserProfile p = in;
    ClampUserProfile(p);
    char buf[1024];
    std::snprintf(
        buf,
        sizeof(buf),
        "{\n"
        "  \"uid8\": \"%s\",\n"
        "  \"displayName\": \"%s\",\n"
        "  \"avatarId\": %u,\n"
        "  \"accentColor\": { \"r\": %u, \"g\": %u, \"b\": %u },\n"
        "  \"pinCombo\": \"%s\",\n"
        "  \"themeId\": \"%s\",\n"
        "  \"backdropFxId\": \"%s\",\n"
        "  \"languageOverride\": %d,\n"
        "  \"exitComboKeys\": %u,\n"
        "  \"isOwner\": %s\n"
        "}\n",
        p.uid8.c_str(),
        p.displayName.c_str(),
        static_cast<unsigned>(p.avatarId),
        static_cast<unsigned>(p.accentColor.r),
        static_cast<unsigned>(p.accentColor.g),
        static_cast<unsigned>(p.accentColor.b),
        p.pinCombo.c_str(),
        p.themeId.c_str(),
        p.backdropFxId.c_str(),
        static_cast<int>(p.languageOverride),
        static_cast<unsigned>(p.exitComboKeys),
        p.isOwner ? "true" : "false");
    return std::string(buf);
}

inline bool ParseProfileJsonObject(std::string_view json, size_t& pos, UserProfile& out) {
    pos = detail::SkipWs(json, pos);
    if (pos >= json.size() || json[pos] != '{') return false;
    ++pos;
    UserProfile p = DefaultOwnerProfile();
    p.isOwner = false;
    bool sawUid = false;

    while (pos < json.size()) {
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size()) return false;
        if (json[pos] == '}') {
            ++pos;
            if (!sawUid) return false;
            ClampUserProfile(p);
            out = std::move(p);
            return true;
        }
        if (json[pos] == ',') { ++pos; continue; }
        std::string key;
        if (!detail::ParseJsonString(json, pos, key)) return false;
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') return false;
        ++pos;
        pos = detail::SkipWs(json, pos);

        if (key == "uid8") {
            std::string v;
            if (!detail::ParseJsonString(json, pos, v)) return false;
            p.uid8 = v;
            sawUid = true;
        } else if (key == "displayName") {
            if (!detail::ParseJsonString(json, pos, p.displayName)) return false;
        } else if (key == "pinCombo") {
            if (!detail::ParseJsonString(json, pos, p.pinCombo)) return false;
        } else if (key == "themeId") {
            if (!detail::ParseJsonString(json, pos, p.themeId)) return false;
        } else if (key == "backdropFxId") {
            if (!detail::ParseJsonString(json, pos, p.backdropFxId)) return false;
        } else if (key == "avatarId") {
            int v = 0;
            if (!detail::ParseJsonInt(json, pos, v)) return false;
            p.avatarId = static_cast<uint8_t>(std::max(0, v));
        } else if (key == "languageOverride") {
            int v = -1;
            if (!detail::ParseJsonInt(json, pos, v)) return false;
            p.languageOverride = static_cast<int8_t>(v);
        } else if (key == "exitComboKeys") {
            int v = AURA_DEFAULT_QUICK_RETURN;
            if (!detail::ParseJsonInt(json, pos, v)) return false;
            p.exitComboKeys = static_cast<uint16_t>(std::max(0, v));
        } else if (key == "isOwner") {
            if (json.substr(pos, 4) == "true") { p.isOwner = true; pos += 4; }
            else if (json.substr(pos, 5) == "false") { p.isOwner = false; pos += 5; }
            else return false;
        } else if (key == "accentColor") {
            if (pos >= json.size() || json[pos] != '{') return false;
            ++pos;
            while (pos < json.size()) {
                pos = detail::SkipWs(json, pos);
                if (pos >= json.size()) return false;
                if (json[pos] == '}') { ++pos; break; }
                if (json[pos] == ',') { ++pos; continue; }
                std::string ck;
                if (!detail::ParseJsonString(json, pos, ck)) return false;
                pos = detail::SkipWs(json, pos);
                if (pos >= json.size() || json[pos] != ':') return false;
                ++pos;
                int cv = 0;
                if (!detail::ParseJsonInt(json, pos, cv)) return false;
                uint8_t ch = static_cast<uint8_t>(std::clamp(cv, 0, 255));
                if (ck == "r") p.accentColor.r = ch;
                else if (ck == "g") p.accentColor.g = ch;
                else if (ck == "b") p.accentColor.b = ch;
            }
        } else {
            if (!detail::SkipJsonValue(json, pos)) return false;
        }
    }
    return false;
}

inline bool ParseProfileJson(std::string_view json, UserProfile& out) {
    size_t pos = 0;
    return ParseProfileJsonObject(json, pos, out);
}

inline std::string SerializeProfilesManifestJson(const ProfilesManifest& m) {
    std::string out = "{\n";
    out += "  \"schemaVersion\": 1,\n";
    out += "  \"activeUid\": \"" + SanitizeProfileUid8(m.activeUid) + "\",\n";
    out += std::string("  \"showBootPicker\": ") + (m.showBootPicker ? "true" : "false") + ",\n";
    out += "  \"profiles\": [\n";
    for (size_t i = 0; i < m.profiles.size(); ++i) {
        out += SerializeProfileJson(m.profiles[i]);
        if (i + 1 < m.profiles.size()) out += ",\n";
    }
    out += "  ]\n}\n";
    return out;
}

inline bool ParseProfilesManifestJson(std::string_view json, ProfilesManifest& out) {
    size_t pos = detail::SkipWs(json, 0);
    if (pos >= json.size() || json[pos] != '{') return false;
    ++pos;

    ProfilesManifest m;
    m.profiles.clear();
    bool sawSchema = false;

    while (pos < json.size()) {
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size()) return false;
        if (json[pos] == '}') break;
        if (json[pos] == ',') { ++pos; continue; }

        std::string key;
        if (!detail::ParseJsonString(json, pos, key)) return false;
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') return false;
        ++pos;
        pos = detail::SkipWs(json, pos);

        if (key == "schemaVersion") {
            int v = 0;
            if (!detail::ParseJsonInt(json, pos, v)) return false;
            m.schemaVersion = static_cast<uint32_t>(std::max(0, v));
            sawSchema = true;
        } else if (key == "activeUid") {
            std::string v;
            if (!detail::ParseJsonString(json, pos, v)) return false;
            m.activeUid = SanitizeProfileUid8(v);
        } else if (key == "showBootPicker") {
            if (json.substr(pos, 4) == "true") { m.showBootPicker = true; pos += 4; }
            else if (json.substr(pos, 5) == "false") { m.showBootPicker = false; pos += 5; }
            else return false;
        } else if (key == "profiles") {
            if (pos >= json.size() || json[pos] != '[') return false;
            ++pos;
            while (pos < json.size()) {
                pos = detail::SkipWs(json, pos);
                if (pos >= json.size()) return false;
                if (json[pos] == ']') { ++pos; break; }
                if (json[pos] == ',') { ++pos; continue; }
                UserProfile p;
                if (!ParseProfileJsonObject(json, pos, p)) return false;
                if (m.profiles.size() < 8) {
                    m.profiles.push_back(std::move(p));
                }
            }
        } else {
            if (!detail::SkipJsonValue(json, pos)) return false;
        }
    }

    if (!sawSchema || m.schemaVersion != ProfilesManifest::kSchemaVersion || m.profiles.empty()) {
        return false;
    }
    bool foundActive = false;
    for (const auto& p : m.profiles) {
        if (p.uid8 == m.activeUid) {
            foundActive = true;
            break;
        }
    }
    if (!foundActive) m.activeUid = m.profiles[0].uid8;
    out = std::move(m);
    return true;
}

}  // namespace aura
