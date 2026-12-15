#pragma once

#include "color.hpp"

#include <array>
#include <cctype>
#include <cstdlib>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace aura {

/// @brief Portable theme definition shared across Aura (3DS), Aura Lite (DS), and Aura Lens.
struct AuraTheme {
    std::string id;
    std::string name;
    std::string description;
    std::string author = "Abel Santos";
    Rgb8 primaryColor;
    bool darkTheme = true;

    /// @brief Returns resolved text/surface tokens with guaranteed readable contrast.
    Rgb8 BackgroundTop() const { return darkTheme ? Rgb8(22, 17, 34) : Rgb8(251, 244, 248); }
    Rgb8 BackgroundBottom() const { return darkTheme ? Rgb8(18, 13, 28) : Rgb8(236, 217, 228); }
    Rgb8 TextPrimary() const { return darkTheme ? Rgb8(249, 243, 252) : Rgb8(38, 20, 32); }
    Rgb8 TextSecondary() const { return darkTheme ? Rgb8(215, 200, 230) : Rgb8(92, 62, 80); }
    Rgb8 AccentInk() const { return ContrastAccentInk(primaryColor, !darkTheme); }
};

/// @brief Returns the 10 curated Aura 2.0 themes shipped across all ecosystem apps.
inline const std::array<AuraTheme, 10>& CanonicalThemes() {
    static const std::array<AuraTheme, 10> kThemes = {{
        {"sakura", "Sakura Twilight", "M3 Sakura-inspired twilight theme with drifting sakura petals and kinetic touch UI.", "Abel Santos", Rgb8(255, 141, 184), true},
        {"sakura-light", "Sakura Blossom", "Soft sunlit sakura blossom light theme with warm stone contrast.", "Abel Santos", Rgb8(244, 104, 156), false},
        {"midnight-ocean", "Midnight Ocean", "Deep sapphire waters with luminous sea-glass cyan accents.", "Abel Santos", Rgb8(92, 176, 255), true},
        {"matcha-cream", "Matcha Cream", "Warm stone paper canvas paired with rich botanical matcha ink.", "Abel Santos", Rgb8(78, 152, 98), false},
        {"cyber-berry", "Cyber Berry", "Electric plum twilight lit with vibrant berry magenta highlights.", "Abel Santos", Rgb8(238, 102, 214), true},
        {"sunset-peach", "Sunset Peach", "Warm terracotta paper canvas with crisp burnt-tangerine ink.", "Abel Santos", Rgb8(218, 96, 48), false},
        {"lavender-mist", "Lavender Mist", "Soft violet twilight illuminated by iridescent periwinkle glass.", "Abel Santos", Rgb8(184, 146, 255), true},
        {"forest-moss", "Forest Moss", "Calm midnight cedar greens paired with fresh mint-emerald glows.", "Abel Santos", Rgb8(110, 227, 174), true},
        {"porcelain-mono", "Porcelain Mono", "Crisp gallery-grade porcelain paper with deep charcoal ink.", "Abel Santos", Rgb8(64, 72, 92), false},
        {"oled-pitch", "OLED Pitch", "Pure midnight pitch canvas with luminous cherry-rose highlights.", "Abel Santos", Rgb8(255, 142, 184), true},
    }};
    return kThemes;
}

inline std::optional<AuraTheme> FindCanonicalTheme(std::string_view id) {
    for (const auto& t : CanonicalThemes()) {
        if (t.id == id) {
            return t;
        }
    }
    if (id == "sakura-twilight") return CanonicalThemes()[0];
    if (id == "sakura-blossom") return CanonicalThemes()[1];
    return std::nullopt;
}

inline bool IsKnownLightThemeId(std::string_view id) {
    if (auto theme = FindCanonicalTheme(id)) {
        return !theme->darkTheme;
    }
    if (id == "light") return true;
    auto endsWith = [](std::string_view s, std::string_view suffix) {
        return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
    };
    return endsWith(id, "-light") || endsWith(id, "_light");
}

namespace detail {

inline size_t SkipWs(std::string_view s, size_t pos) {
    while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) {
        ++pos;
    }
    return pos;
}

inline bool ParseHex4(std::string_view s, size_t& pos, uint32_t& out) {
    if (pos + 4 > s.size()) return false;
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
        char ch = s[pos++];
        v <<= 4;
        if (ch >= '0' && ch <= '9') v |= static_cast<uint32_t>(ch - '0');
        else if (ch >= 'a' && ch <= 'f') v |= static_cast<uint32_t>(ch - 'a' + 10);
        else if (ch >= 'A' && ch <= 'F') v |= static_cast<uint32_t>(ch - 'A' + 10);
        else return false;
    }
    out = v;
    return true;
}

inline void AppendUtf8Codepoint(uint32_t cp, std::string& out) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

inline bool ParseJsonString(std::string_view s, size_t& pos, std::string& out) {
    pos = SkipWs(s, pos);
    if (pos >= s.size() || s[pos] != '"') return false;
    ++pos;
    out.clear();
    while (pos < s.size() && s[pos] != '"') {
        unsigned char rawCh = static_cast<unsigned char>(s[pos++]);
        if (rawCh < 0x20u) return false;
        if (rawCh == '\\') {
            if (pos >= s.size()) return false;
            char esc = s[pos++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    uint32_t u1 = 0;
                    if (!ParseHex4(s, pos, u1)) return false;
                    if (u1 >= 0xD800u && u1 <= 0xDBFFu) {
                        if (pos + 6 > s.size() || s[pos] != '\\' || s[pos + 1] != 'u') return false;
                        pos += 2;
                        uint32_t u2 = 0;
                        if (!ParseHex4(s, pos, u2) || u2 < 0xDC00u || u2 > 0xDFFFu) return false;
                        uint32_t cp = 0x10000u + (((u1 - 0xD800u) << 10) | (u2 - 0xDC00u));
                        AppendUtf8Codepoint(cp, out);
                    } else if (u1 >= 0xDC00u && u1 <= 0xDFFFu) {
                        return false;
                    } else {
                        AppendUtf8Codepoint(u1, out);
                    }
                    break;
                }
                default: return false;
            }
        } else {
            out.push_back(static_cast<char>(rawCh));
        }
    }
    if (pos >= s.size() || s[pos] != '"') return false;
    ++pos;
    return true;
}

inline bool ParseJsonInt64(std::string_view s, size_t& pos, int64_t& out) {
    pos = SkipWs(s, pos);
    if (pos >= s.size()) return false;
    size_t start = pos;
    bool neg = false;
    if (s[pos] == '-') {
        neg = true;
        ++pos;
    }
    size_t digitsStart = pos;
    uint64_t acc = 0;
    const uint64_t limit = neg
        ? (static_cast<uint64_t>(std::numeric_limits<int64_t>::max()) + 1ULL)
        : static_cast<uint64_t>(std::numeric_limits<int64_t>::max());
    while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
        uint64_t d = static_cast<uint64_t>(s[pos] - '0');
        if (acc > (limit - d) / 10ULL) return false;
        acc = acc * 10ULL + d;
        ++pos;
    }
    if (pos == digitsStart || pos == start) return false;
    if (neg && acc == limit) {
        out = std::numeric_limits<int64_t>::min();
    } else if (neg) {
        out = -static_cast<int64_t>(acc);
    } else {
        out = static_cast<int64_t>(acc);
    }
    return true;
}

inline bool ParseJsonInt(std::string_view s, size_t& pos, int& out) {
    int64_t v = 0;
    if (!ParseJsonInt64(s, pos, v)) return false;
    if (v < static_cast<int64_t>(std::numeric_limits<int>::min()) ||
        v > static_cast<int64_t>(std::numeric_limits<int>::max())) {
        return false;
    }
    out = static_cast<int>(v);
    return true;
}

inline bool SkipJsonValue(std::string_view s, size_t& pos) {
    pos = SkipWs(s, pos);
    if (pos >= s.size()) return false;
    char ch = s[pos];
    if (ch == '"') {
        std::string tmp;
        return ParseJsonString(s, pos, tmp);
    }
    if (ch == '{' || ch == '[') {
        char open = ch;
        char close = (ch == '{') ? '}' : ']';
        int depth = 1;
        ++pos;
        bool inStr = false;
        while (pos < s.size() && depth > 0) {
            char c = s[pos++];
            if (inStr) {
                if (c == '\\' && pos < s.size()) ++pos;
                else if (c == '"') inStr = false;
            } else {
                if (c == '"') inStr = true;
                else if (c == open) ++depth;
                else if (c == close) --depth;
            }
        }
        return depth == 0;
    }
    size_t startPos = pos;
    while (pos < s.size() && s[pos] != ',' && s[pos] != '}' && s[pos] != ']' && !std::isspace(static_cast<unsigned char>(s[pos]))) {
        ++pos;
    }
    return pos > startPos;
}

}  // namespace detail

/// @brief Parses an Aura / Pico theme.json payload without external JSON dependencies.
inline std::optional<AuraTheme> ParseThemeJson(std::string_view json, std::string_view themeId = "custom") {
    AuraTheme out;
    out.id = std::string(themeId);
    out.primaryColor = Rgb8(255, 141, 184);

    size_t pos = detail::SkipWs(json, 0);
    if (pos >= json.size() || json[pos] != '{') return std::nullopt;
    ++pos;

    bool hasName = false;
    while (pos < json.size()) {
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size()) return std::nullopt;
        if (json[pos] == '}') break;

        std::string key;
        if (!detail::ParseJsonString(json, pos, key)) return std::nullopt;
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') return std::nullopt;
        ++pos;
        pos = detail::SkipWs(json, pos);

        if (key == "name") {
            if (!detail::ParseJsonString(json, pos, out.name)) return std::nullopt;
            hasName = !out.name.empty();
        } else if (key == "description") {
            if (!detail::ParseJsonString(json, pos, out.description)) return std::nullopt;
        } else if (key == "author") {
            if (!detail::ParseJsonString(json, pos, out.author)) return std::nullopt;
        } else if (key == "darkTheme") {
            if (json.substr(pos).starts_with("true")) {
                out.darkTheme = true;
                pos += 4;
            } else if (json.substr(pos).starts_with("false")) {
                out.darkTheme = false;
                pos += 5;
            } else {
                return std::nullopt;
            }
        } else if (key == "primaryColor") {
            if (pos >= json.size() || json[pos] != '{') return std::nullopt;
            ++pos;
            int r = out.primaryColor.r;
            int g = out.primaryColor.g;
            int b = out.primaryColor.b;
            while (pos < json.size()) {
                pos = detail::SkipWs(json, pos);
                if (pos >= json.size()) return std::nullopt;
                if (json[pos] == '}') { ++pos; break; }
                std::string ck;
                if (!detail::ParseJsonString(json, pos, ck)) return std::nullopt;
                pos = detail::SkipWs(json, pos);
                if (pos >= json.size() || json[pos] != ':') return std::nullopt;
                ++pos;
                int v = 0;
                if (!detail::ParseJsonInt(json, pos, v)) return std::nullopt;
                v = std::clamp(v, 0, 255);
                if (ck == "r") r = v;
                else if (ck == "g") g = v;
                else if (ck == "b") b = v;
                pos = detail::SkipWs(json, pos);
                if (pos < json.size() && json[pos] == ',') ++pos;
            }
            out.primaryColor = Rgb8(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));
        } else {
            if (!detail::SkipJsonValue(json, pos)) return std::nullopt;
        }

        pos = detail::SkipWs(json, pos);
        if (pos < json.size() && json[pos] == ',') ++pos;
    }

    if (!hasName) out.name = out.id;
    return out;
}

/// @brief Serializes an AuraTheme back into canonical theme.json syntax.
inline std::string SerializeThemeJson(const AuraTheme& t) {
    auto esc = [](std::string_view sv) {
        std::string s;
        for (char c : sv) {
            if (c == '"' || c == '\\') s.push_back('\\');
            s.push_back(c);
        }
        return s;
    };
    std::ostringstream oss;
    oss << "{\n"
        << "    \"type\": \"sakura\",\n"
        << "    \"name\": \"" << esc(t.name) << "\",\n"
        << "    \"description\": \"" << esc(t.description) << "\",\n"
        << "    \"author\": \"" << esc(t.author) << "\",\n"
        << "    \"primaryColor\": {\n"
        << "        \"r\": " << static_cast<int>(t.primaryColor.r) << ",\n"
        << "        \"g\": " << static_cast<int>(t.primaryColor.g) << ",\n"
        << "        \"b\": " << static_cast<int>(t.primaryColor.b) << "\n"
        << "    },\n"
        << "    \"darkTheme\": " << (t.darkTheme ? "true" : "false") << "\n"
        << "}\n";
    return oss.str();
}

}  // namespace aura
