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

inline bool IsStrictUid8Token(std::string_view s) {
    if (s.empty() || s.size() > 8) return false;
    for (char c : s) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) {
            return false;
        }
    }
    return true;
}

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

enum class ManifestLoadStatus : uint8_t {
    Loaded = 0,
    Missing,
    CorruptOrUnsupported,
};

inline std::string TruncateUtf8Bytes(std::string_view s, size_t maxBytes) {
    if (s.size() <= maxBytes) return std::string(s);
    size_t cut = maxBytes;
    while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0u) == 0x80u) {
        --cut;
    }
    return std::string(s.substr(0, cut));
}

inline std::string EscapeJsonString(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 8);
    static constexpr char kHex[] = "0123456789ABCDEF";
    for (unsigned char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\b') out += "\\b";
        else if (c == '\f') out += "\\f";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c < 0x20u || c == 0x7Fu) {
            out += "\\u00";
            out.push_back(kHex[(c >> 4) & 0xFu]);
            out.push_back(kHex[c & 0xFu]);
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

inline std::string SanitizeThemeOrFxId(std::string_view s, const char* fallback) {
    std::string out;
    out.reserve(std::min<size_t>(s.size(), 48));
    for (unsigned char c : s) {
        if (out.size() >= 48) break;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_') {
            out.push_back(static_cast<char>(c));
        }
    }
    return out.empty() ? std::string(fallback) : out;
}

inline void ClampUserProfile(UserProfile& p) {
    p.uid8 = SanitizeProfileUid8(p.uid8);
    std::string cleaned;
    cleaned.reserve(p.displayName.size());
    for (unsigned char c : p.displayName) {
        if (c < 0x20u || c == 0x7Fu) cleaned.push_back(' ');
        else cleaned.push_back(static_cast<char>(c));
    }
    while (!cleaned.empty() && cleaned.front() == ' ') cleaned.erase(cleaned.begin());
    while (!cleaned.empty() && cleaned.back() == ' ') cleaned.pop_back();
    cleaned = TruncateUtf8Bytes(cleaned, 24);
    while (!cleaned.empty() && cleaned.back() == ' ') cleaned.pop_back();
    p.displayName = cleaned.empty() ? std::string(p.isOwner ? "Owner" : "Player") : std::move(cleaned);

    p.avatarId = static_cast<uint8_t>(p.avatarId % 12);
    if (!IsValidKidLockPin(p.pinCombo)) p.pinCombo.clear();
    p.themeId = SanitizeThemeOrFxId(p.themeId, "sakura");
    p.backdropFxId = SanitizeThemeOrFxId(p.backdropFxId, "prism-rays");
    if (p.languageOverride < -1 || p.languageOverride > 5) p.languageOverride = -1;
    p.exitComboKeys &= 0x0FFFu;
    if (!aura_validate_hotkey_set(p.exitComboKeys, 0, 0, nullptr, 0)) {
        p.exitComboKeys = AURA_DEFAULT_QUICK_RETURN;
    }
}

inline bool IsSharedSaveNoticeRequired(bool isDsiWare, bool isHomebrew, bool isCart, bool isNandSave) {
    return isDsiWare || isHomebrew || isCart || isNandSave;
}

inline std::string SerializeProfileJson(const UserProfile& in) {
    UserProfile p = in;
    ClampUserProfile(p);
    std::string out = "{\n";
    out += "  \"uid8\": \"" + EscapeJsonString(p.uid8) + "\",\n";
    out += "  \"displayName\": \"" + EscapeJsonString(p.displayName) + "\",\n";
    out += "  \"avatarId\": " + std::to_string(static_cast<unsigned>(p.avatarId)) + ",\n";
    out += "  \"accentColor\": { \"r\": " + std::to_string(static_cast<unsigned>(p.accentColor.r)) +
           ", \"g\": " + std::to_string(static_cast<unsigned>(p.accentColor.g)) +
           ", \"b\": " + std::to_string(static_cast<unsigned>(p.accentColor.b)) + " },\n";
    out += "  \"pinCombo\": \"" + EscapeJsonString(p.pinCombo) + "\",\n";
    out += "  \"themeId\": \"" + EscapeJsonString(p.themeId) + "\",\n";
    out += "  \"backdropFxId\": \"" + EscapeJsonString(p.backdropFxId) + "\",\n";
    out += "  \"languageOverride\": " + std::to_string(static_cast<int>(p.languageOverride)) + ",\n";
    out += "  \"exitComboKeys\": " + std::to_string(static_cast<unsigned>(p.exitComboKeys)) + ",\n";
    out += std::string("  \"isOwner\": ") + (p.isOwner ? "true" : "false") + "\n";
    out += "}\n";
    return out;
}

inline bool ParseProfileJsonObject(std::string_view json, size_t& pos, UserProfile& out) {
    pos = detail::SkipWs(json, pos);
    if (pos >= json.size() || json[pos] != '{') return false;
    ++pos;
    UserProfile p = DefaultOwnerProfile();
    p.isOwner = false;
    bool sawUid = false;
    bool sawDisplayName = false;
    bool sawAvatarId = false;
    bool sawAccent = false;
    bool sawThemeId = false;
    bool sawBackdropFx = false;
    bool sawIsOwner = false;
    std::vector<std::string> seenKeys;

    while (pos < json.size()) {
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size()) return false;
        if (json[pos] == '}') {
            ++pos;
            if (!sawUid || !sawDisplayName || !sawAvatarId || !sawAccent ||
                !sawThemeId || !sawBackdropFx || !sawIsOwner) {
                return false;
            }
            ClampUserProfile(p);
            out = std::move(p);
            return true;
        }
        if (!seenKeys.empty()) {
            if (json[pos] != ',') return false;
            pos = detail::SkipWs(json, pos + 1);
        }
        const size_t beforeKeyPos = pos;
        std::string key;
        if (!detail::ParseJsonString(json, pos, key)) return false;
        if (std::find(seenKeys.begin(), seenKeys.end(), key) != seenKeys.end()) return false;
        seenKeys.push_back(key);
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') return false;
        ++pos;
        pos = detail::SkipWs(json, pos);

        if (key == "uid8") {
            std::string v;
            if (!detail::ParseJsonString(json, pos, v) || !IsStrictUid8Token(v)) return false;
            p.uid8 = v;
            sawUid = true;
        } else if (key == "displayName") {
            if (!detail::ParseJsonString(json, pos, p.displayName)) return false;
            sawDisplayName = true;
        } else if (key == "pinCombo") {
            if (!detail::ParseJsonString(json, pos, p.pinCombo) || !IsValidKidLockPin(p.pinCombo)) return false;
        } else if (key == "themeId") {
            if (!detail::ParseJsonString(json, pos, p.themeId)) return false;
            sawThemeId = true;
        } else if (key == "backdropFxId") {
            if (!detail::ParseJsonString(json, pos, p.backdropFxId)) return false;
            sawBackdropFx = true;
        } else if (key == "avatarId") {
            int64_t v = 0;
            if (!detail::ParseJsonInt64(json, pos, v) || v < 0 || v > 255) return false;
            p.avatarId = static_cast<uint8_t>(v);
            sawAvatarId = true;
        } else if (key == "languageOverride") {
            int64_t v = -1;
            if (!detail::ParseJsonInt64(json, pos, v) || v < -128 || v > 127) return false;
            p.languageOverride = static_cast<int8_t>(v);
        } else if (key == "exitComboKeys") {
            int64_t v = AURA_DEFAULT_QUICK_RETURN;
            if (!detail::ParseJsonInt64(json, pos, v) || v < 0 || v > 65535) return false;
            p.exitComboKeys = static_cast<uint16_t>(v);
        } else if (key == "isOwner") {
            if (json.substr(pos, 4) == "true") { p.isOwner = true; pos += 4; }
            else if (json.substr(pos, 5) == "false") { p.isOwner = false; pos += 5; }
            else return false;
            sawIsOwner = true;
        } else if (key == "accentColor") {
            if (pos >= json.size() || json[pos] != '{') return false;
            ++pos;
            bool sawR = false, sawG = false, sawB = false;
            while (pos < json.size()) {
                pos = detail::SkipWs(json, pos);
                if (pos >= json.size()) return false;
                if (json[pos] == '}') { ++pos; break; }
                if (sawR || sawG || sawB) {
                    if (json[pos] != ',') return false;
                    pos = detail::SkipWs(json, pos + 1);
                }
                std::string ck;
                if (!detail::ParseJsonString(json, pos, ck)) return false;
                pos = detail::SkipWs(json, pos);
                if (pos >= json.size() || json[pos] != ':') return false;
                ++pos;
                int64_t cv = 0;
                if (!detail::ParseJsonInt64(json, pos, cv) || cv < 0 || cv > 255) return false;
                uint8_t ch = static_cast<uint8_t>(cv);
                if (ck == "r" && !sawR) { p.accentColor.r = ch; sawR = true; }
                else if (ck == "g" && !sawG) { p.accentColor.g = ch; sawG = true; }
                else if (ck == "b" && !sawB) { p.accentColor.b = ch; sawB = true; }
                else return false;
            }
            if (!sawR || !sawG || !sawB) return false;
            sawAccent = true;
        } else {
            if (!detail::SkipJsonValue(json, pos)) return false;
        }
        if (pos <= beforeKeyPos) return false;
    }
    return false;
}

inline bool ParseProfileJson(std::string_view json, UserProfile& out) {
    size_t pos = 0;
    if (!ParseProfileJsonObject(json, pos, out)) return false;
    pos = detail::SkipWs(json, pos);
    return pos == json.size();
}

inline std::string SerializeProfilesManifestJson(const ProfilesManifest& m) {
    std::string out = "{\n";
    out += "  \"schemaVersion\": 1,\n";
    out += "  \"activeUid\": \"" + EscapeJsonString(SanitizeProfileUid8(m.activeUid)) + "\",\n";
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
    m.activeUid.clear();
    bool sawSchema = false;
    bool sawActiveUid = false;
    bool sawBootPicker = false;
    bool sawProfiles = false;
    bool sawCloseBrace = false;
    std::vector<std::string> seenTopKeys;

    while (pos < json.size()) {
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size()) return false;
        if (json[pos] == '}') { ++pos; sawCloseBrace = true; break; }
        if (!seenTopKeys.empty()) {
            if (json[pos] != ',') return false;
            pos = detail::SkipWs(json, pos + 1);
        }

        const size_t beforePos = pos;
        std::string key;
        if (!detail::ParseJsonString(json, pos, key)) return false;
        if (std::find(seenTopKeys.begin(), seenTopKeys.end(), key) != seenTopKeys.end()) return false;
        seenTopKeys.push_back(key);
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') return false;
        ++pos;
        pos = detail::SkipWs(json, pos);

        if (key == "schemaVersion") {
            int64_t v = -1;
            if (!detail::ParseJsonInt64(json, pos, v) || v < 0 || v > 0xFFFFFFFFLL) return false;
            m.schemaVersion = static_cast<uint32_t>(v);
            sawSchema = true;
        } else if (key == "activeUid") {
            std::string v;
            if (!detail::ParseJsonString(json, pos, v) || !IsStrictUid8Token(v)) return false;
            m.activeUid = SanitizeProfileUid8(v);
            sawActiveUid = true;
        } else if (key == "showBootPicker") {
            if (json.substr(pos, 4) == "true") { m.showBootPicker = true; pos += 4; }
            else if (json.substr(pos, 5) == "false") { m.showBootPicker = false; pos += 5; }
            else return false;
            sawBootPicker = true;
        } else if (key == "profiles") {
            if (pos >= json.size() || json[pos] != '[') return false;
            ++pos;
            sawProfiles = true;
            while (pos < json.size()) {
                pos = detail::SkipWs(json, pos);
                if (pos >= json.size()) return false;
                if (json[pos] == ']') { ++pos; break; }
                if (!m.profiles.empty()) {
                    if (json[pos] != ',') return false;
                    pos = detail::SkipWs(json, pos + 1);
                }
                const size_t itemStart = pos;
                UserProfile p;
                if (!ParseProfileJsonObject(json, pos, p)) return false;
                if (pos <= itemStart) return false;
                if (m.profiles.size() >= 8) {
                    return false;  // Reject >8 profiles rather than silently truncating before owner/active validation.
                }
                m.profiles.push_back(std::move(p));
            }
        } else {
            if (!detail::SkipJsonValue(json, pos)) return false;
        }
        if (pos <= beforePos) return false;
    }

    if (!sawCloseBrace) return false;
    pos = detail::SkipWs(json, pos);
    if (pos != json.size()) return false;

    if (!sawSchema || !sawActiveUid || !sawBootPicker || !sawProfiles ||
        m.schemaVersion != ProfilesManifest::kSchemaVersion || m.profiles.empty()) {
        return false;
    }
    int ownerCount = 0;
    bool foundActive = false;
    for (size_t i = 0; i < m.profiles.size(); ++i) {
        if (m.profiles[i].isOwner) ++ownerCount;
        if (m.profiles[i].uid8 == m.activeUid) foundActive = true;
        for (size_t j = i + 1; j < m.profiles.size(); ++j) {
            if (m.profiles[i].uid8 == m.profiles[j].uid8) return false;  // Duplicate UID rejected
        }
    }
    if (ownerCount != 1) return false;   // Strictly 1 owner required
    if (!foundActive) return false;      // Unknown/missing activeUid rejected cleanly
    out = std::move(m);
    return true;
}

}  // namespace aura
