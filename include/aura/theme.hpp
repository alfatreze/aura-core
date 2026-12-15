#pragma once

#include "color.hpp"

#include <array>
#include <cctype>
#include <cstdlib>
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

inline bool ParseJsonString(std::string_view s, size_t& pos, std::string& out) {
    pos = SkipWs(s, pos);
    if (pos >= s.size() || s[pos] != '"') return false;
    ++pos;
    out.clear();
    while (pos < s.size() && s[pos] != '"') {
        char c = s[pos++];
        if (c == '\\' && pos < s.size()) {
            char esc = s[pos++];
            switch (esc) {
                case 'n': c = '\n'; break;
                case 'r': c = '\r'; break;
                case 't': c = '\t'; break;
                default: c = esc; break;
            }
        }
        out.push_back(c);
    }
    if (pos >= s.size() || s[pos] != '"') return false;
    ++pos;
    return true;
}

inline bool ParseJsonInt(std::string_view s, size_t& pos, int& out) {
    pos = SkipWs(s, pos);
    if (pos >= s.size()) return false;
    size_t start = pos;
    if (s[pos] == '-') ++pos;
    while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
        ++pos;
    }
    if (pos == start || (pos == start + 1 && s[start] == '-')) return false;
    out = std::atoi(std::string(s.substr(start, pos - start)).c_str());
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
