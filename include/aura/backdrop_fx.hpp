#pragma once

#include "color.hpp"
#include "theme.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace aura {

enum class FxTarget : uint8_t {
    N3ds = 0,
    O3ds = 1,
    Ds = 2,
};

enum class FxLayerKind : uint8_t {
    Gradient = 0,
    CaseRefraction = 1,
    Particles = 2,
    Ribbons = 3,
    MeshGrid = 4,
};

enum class FxColorSource : uint8_t {
    ThemeBg = 0,
    ThemeAccent = 1,
    CoverAccent = 2,
    MixThemeCover = 3,
    CustomRgb = 4,
};

enum class FxParticleShape : uint8_t {
    Petal = 0,
    Starlight = 1,
    BokehOrb = 2,
    Sprite = 3,
};

struct FxColorRef {
    FxColorSource source = FxColorSource::ThemeAccent;
    float mixT = 0.5f;
    Rgb8 custom{255, 141, 184};

    Rgb8 Resolve(Rgb8 themeBg, Rgb8 themeAccent, Rgb8 coverAccent) const {
        switch (source) {
            case FxColorSource::ThemeBg:     return themeBg;
            case FxColorSource::ThemeAccent: return themeAccent;
            case FxColorSource::CoverAccent: return coverAccent;
            case FxColorSource::MixThemeCover:
                return MixColor(themeAccent, coverAccent, std::clamp(mixT, 0.0f, 1.0f));
            case FxColorSource::CustomRgb:   return custom;
        }
        return themeAccent;
    }
};

struct FxTierCaps {
    uint16_t count = 0;
    uint16_t secondary = 0;
    float amplitude = 0.0f;
    float opacityScale = 1.0f;
    bool extraCaustic = false;
};

struct FxLayerSpec {
    FxLayerKind kind = FxLayerKind::Gradient;
    FxColorRef primaryColor{FxColorSource::ThemeAccent, 0.5f, {255, 141, 184}};
    FxColorRef secondaryColor{FxColorSource::CoverAccent, 0.5f, {108, 184, 255}};
    float opacity = 0.25f;
    float crestOpacity = 0.20f;
    float speed = 0.5f;
    float amplitude = 8.0f;
    float spread = 0.5f;
    float gustReactivity = 0.0f;
    FxParticleShape shape = FxParticleShape::Petal;
    std::string spriteFile;
    uint16_t spriteMaxW = 64;
    uint16_t spriteMaxH = 64;
    FxTierCaps n3ds;
    FxTierCaps o3ds;
    FxTierCaps ds;

    const FxTierCaps& CapsFor(FxTarget target) const {
        switch (target) {
            case FxTarget::N3ds: return n3ds;
            case FxTarget::O3ds: return o3ds;
            case FxTarget::Ds:   return ds;
        }
        return o3ds;
    }
};

struct BackdropEffectSpec {
    static constexpr uint32_t kSchemaVersion = 1;
    static constexpr size_t kMaxLayers = 4;
    static constexpr uint16_t kMaxSpriteDim = 64;

    uint32_t schemaVersion = kSchemaVersion;
    std::string id;
    std::string name;
    std::string description;
    bool supportsN3ds = true;
    bool supportsO3ds = true;
    bool supportsDs = false;
    std::string dsFallback = "sakura-drift";
    std::vector<FxLayerSpec> layers;
};

namespace fx_detail {

inline bool EqualsIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

inline std::string SanitizeEffectId(std::string_view raw) {
    std::string out;
    out.reserve(std::min<size_t>(raw.size(), 40));
    for (char c : raw) {
        if (out.size() >= 40) break;
        unsigned char uc = static_cast<unsigned char>(c);
        if (std::isalnum(uc)) {
            out.push_back(static_cast<char>(std::tolower(uc)));
        } else if ((c == '-' || c == '_') && !out.empty()) {
            out.push_back(c);
        }
    }
    while (!out.empty() && (out.back() == '-' || out.back() == '_')) {
        out.pop_back();
    }
    return out;
}

inline std::string SanitizeSpriteFilename(std::string_view raw) {
    if (raw.empty() || raw.size() > 48) return {};
    if (raw.front() == '.') return {};
    for (char c : raw) {
        unsigned char uc = static_cast<unsigned char>(c);
        if (uc < 32 || uc >= 127) return {};
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            return {};
        }
    }
    if (raw.find("..") != std::string_view::npos) return {};
    return std::string(raw);
}

inline float ClampFinite(float v, float lo, float hi, float fallback) {
    if (!std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}

inline uint16_t ClampU16(int v, int lo, int hi) {
    if (v < lo) return static_cast<uint16_t>(lo);
    if (v > hi) return static_cast<uint16_t>(hi);
    return static_cast<uint16_t>(v);
}

inline bool ParseJsonFloat(std::string_view s, size_t& pos, float& out) {
    pos = detail::SkipWs(s, pos);
    if (pos >= s.size()) return false;
    size_t start = pos;
    if (s[pos] == '-' || s[pos] == '+') ++pos;
    bool sawDigit = false;
    bool sawDot = false;
    while (pos < s.size()) {
        char ch = s[pos];
        if (std::isdigit(static_cast<unsigned char>(ch))) {
            sawDigit = true;
            ++pos;
        } else if (ch == '.' && !sawDot) {
            sawDot = true;
            ++pos;
        } else if ((ch == 'e' || ch == 'E') && sawDigit) {
            ++pos;
            if (pos < s.size() && (s[pos] == '+' || s[pos] == '-')) ++pos;
            while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) ++pos;
            break;
        } else {
            break;
        }
    }
    if (!sawDigit) return false;
    std::string numStr(s.substr(start, pos - start));
    char* endPtr = nullptr;
    double parsed = std::strtod(numStr.c_str(), &endPtr);
    if (endPtr == numStr.c_str() || !std::isfinite(parsed)) return false;
    out = static_cast<float>(parsed);
    return true;
}

inline bool ParseJsonBool(std::string_view s, size_t& pos, bool& out) {
    pos = detail::SkipWs(s, pos);
    if (s.substr(pos, 4) == "true") {
        out = true;
        pos += 4;
        return true;
    }
    if (s.substr(pos, 5) == "false") {
        out = false;
        pos += 5;
        return true;
    }
    return false;
}

inline FxColorRef ParseColorSpecString(std::string_view val) {
    FxColorRef ref;
    if (EqualsIgnoreCase(val, "theme_bg") || EqualsIgnoreCase(val, "themeBg")) {
        ref.source = FxColorSource::ThemeBg;
    } else if (EqualsIgnoreCase(val, "theme_accent") || EqualsIgnoreCase(val, "themeAccent") ||
               EqualsIgnoreCase(val, "theme")) {
        ref.source = FxColorSource::ThemeAccent;
    } else if (EqualsIgnoreCase(val, "cover_accent") || EqualsIgnoreCase(val, "coverAccent") ||
               EqualsIgnoreCase(val, "cover")) {
        ref.source = FxColorSource::CoverAccent;
    } else if (val.size() > 4 && (val.substr(0, 4) == "mix(" || val.substr(0, 4) == "MIX(")) {
        ref.source = FxColorSource::MixThemeCover;
        ref.mixT = 0.5f;
        size_t lastComma = val.rfind(',');
        size_t closeParen = val.rfind(')');
        if (lastComma != std::string_view::npos && closeParen != std::string_view::npos && closeParen > lastComma) {
            std::string numStr(val.substr(lastComma + 1, closeParen - lastComma - 1));
            float t = static_cast<float>(std::strtod(numStr.c_str(), nullptr));
            ref.mixT = ClampFinite(t, 0.0f, 1.0f, 0.5f);
        }
    }
    return ref;
}

inline bool ParseColorRefValue(std::string_view s, size_t& pos, FxColorRef& out) {
    pos = detail::SkipWs(s, pos);
    if (pos >= s.size()) return false;
    if (s[pos] == '"') {
        std::string str;
        if (!detail::ParseJsonString(s, pos, str)) return false;
        out = ParseColorSpecString(str);
        return true;
    }
    if (s[pos] == '{') {
        ++pos;
        FxColorRef ref;
        while (pos < s.size()) {
            pos = detail::SkipWs(s, pos);
            if (pos >= s.size()) return false;
            if (s[pos] == '}') {
                ++pos;
                out = ref;
                return true;
            }
            if (s[pos] == ',') { ++pos; continue; }
            std::string key;
            if (!detail::ParseJsonString(s, pos, key)) return false;
            pos = detail::SkipWs(s, pos);
            if (pos >= s.size() || s[pos] != ':') return false;
            ++pos;
            pos = detail::SkipWs(s, pos);
            if (key == "source") {
                std::string src;
                if (!detail::ParseJsonString(s, pos, src)) return false;
                if (EqualsIgnoreCase(src, "custom") || EqualsIgnoreCase(src, "custom_rgb")) {
                    ref.source = FxColorSource::CustomRgb;
                } else if (EqualsIgnoreCase(src, "mix") || EqualsIgnoreCase(src, "mix_theme_cover")) {
                    ref.source = FxColorSource::MixThemeCover;
                } else {
                    ref.source = ParseColorSpecString(src).source;
                }
            } else if (key == "t" || key == "mixT") {
                float t = 0.5f;
                if (!ParseJsonFloat(s, pos, t)) return false;
                ref.mixT = ClampFinite(t, 0.0f, 1.0f, 0.5f);
            } else if (key == "r") {
                int v = 255;
                if (!detail::ParseJsonInt(s, pos, v)) return false;
                ref.custom.r = static_cast<uint8_t>(std::clamp(v, 0, 255));
                if (ref.source == FxColorSource::ThemeAccent) ref.source = FxColorSource::CustomRgb;
            } else if (key == "g") {
                int v = 255;
                if (!detail::ParseJsonInt(s, pos, v)) return false;
                ref.custom.g = static_cast<uint8_t>(std::clamp(v, 0, 255));
                if (ref.source == FxColorSource::ThemeAccent) ref.source = FxColorSource::CustomRgb;
            } else if (key == "b") {
                int v = 255;
                if (!detail::ParseJsonInt(s, pos, v)) return false;
                ref.custom.b = static_cast<uint8_t>(std::clamp(v, 0, 255));
                if (ref.source == FxColorSource::ThemeAccent) ref.source = FxColorSource::CustomRgb;
            } else {
                if (!detail::SkipJsonValue(s, pos)) return false;
            }
        }
        return false;
    }
    return detail::SkipJsonValue(s, pos);
}

inline bool ParseTierCapsObject(std::string_view s, size_t& pos, FxTierCaps& out) {
    pos = detail::SkipWs(s, pos);
    if (pos >= s.size() || s[pos] != '{') return detail::SkipJsonValue(s, pos);
    ++pos;
    while (pos < s.size()) {
        pos = detail::SkipWs(s, pos);
        if (pos >= s.size()) return false;
        if (s[pos] == '}') {
            ++pos;
            return true;
        }
        if (s[pos] == ',') { ++pos; continue; }
        std::string key;
        if (!detail::ParseJsonString(s, pos, key)) return false;
        pos = detail::SkipWs(s, pos);
        if (pos >= s.size() || s[pos] != ':') return false;
        ++pos;
        if (key == "count") {
            int v = 0;
            if (!detail::ParseJsonInt(s, pos, v)) return false;
            out.count = ClampU16(v, 0, 1024);
        } else if (key == "secondary" || key == "segments" || key == "rows") {
            int v = 0;
            if (!detail::ParseJsonInt(s, pos, v)) return false;
            out.secondary = ClampU16(v, 0, 1024);
        } else if (key == "amplitude") {
            float v = 0.0f;
            if (!ParseJsonFloat(s, pos, v)) return false;
            out.amplitude = ClampFinite(v, 0.0f, 32.0f, 0.0f);
        } else if (key == "opacityScale") {
            float v = 1.0f;
            if (!ParseJsonFloat(s, pos, v)) return false;
            out.opacityScale = ClampFinite(v, 0.0f, 1.0f, 1.0f);
        } else if (key == "extraCaustic") {
            bool b = false;
            if (!ParseJsonBool(s, pos, b)) return false;
            out.extraCaustic = b;
        } else {
            if (!detail::SkipJsonValue(s, pos)) return false;
        }
    }
    return false;
}

inline bool ParseLayerKind(std::string_view raw, FxLayerKind& out) {
    if (EqualsIgnoreCase(raw, "gradient")) { out = FxLayerKind::Gradient; return true; }
    if (EqualsIgnoreCase(raw, "case_refraction") || EqualsIgnoreCase(raw, "caseRefraction")) {
        out = FxLayerKind::CaseRefraction;
        return true;
    }
    if (EqualsIgnoreCase(raw, "particles")) { out = FxLayerKind::Particles; return true; }
    if (EqualsIgnoreCase(raw, "ribbons")) { out = FxLayerKind::Ribbons; return true; }
    if (EqualsIgnoreCase(raw, "mesh_grid") || EqualsIgnoreCase(raw, "meshGrid")) {
        out = FxLayerKind::MeshGrid;
        return true;
    }
    return false;
}

inline FxParticleShape ParseParticleShape(std::string_view raw) {
    if (EqualsIgnoreCase(raw, "starlight")) return FxParticleShape::Starlight;
    if (EqualsIgnoreCase(raw, "bokeh_orb") || EqualsIgnoreCase(raw, "bokeh")) return FxParticleShape::BokehOrb;
    if (EqualsIgnoreCase(raw, "sprite")) return FxParticleShape::Sprite;
    return FxParticleShape::Petal;
}

inline bool ParseLayerObject(std::string_view s, size_t& pos, FxLayerSpec& out, bool& validKind) {
    pos = detail::SkipWs(s, pos);
    if (pos >= s.size() || s[pos] != '{') return false;
    ++pos;
    validKind = false;
    FxLayerSpec layer;
    while (pos < s.size()) {
        pos = detail::SkipWs(s, pos);
        if (pos >= s.size()) return false;
        if (s[pos] == '}') {
            ++pos;
            out = std::move(layer);
            return true;
        }
        if (s[pos] == ',') { ++pos; continue; }
        std::string key;
        if (!detail::ParseJsonString(s, pos, key)) return false;
        pos = detail::SkipWs(s, pos);
        if (pos >= s.size() || s[pos] != ':') return false;
        ++pos;
        if (key == "kind") {
            std::string val;
            if (!detail::ParseJsonString(s, pos, val)) return false;
            validKind = ParseLayerKind(val, layer.kind);
        } else if (key == "primaryColor") {
            if (!ParseColorRefValue(s, pos, layer.primaryColor)) return false;
        } else if (key == "secondaryColor") {
            if (!ParseColorRefValue(s, pos, layer.secondaryColor)) return false;
        } else if (key == "opacity") {
            float v = 0.25f;
            if (!ParseJsonFloat(s, pos, v)) return false;
            layer.opacity = v;
        } else if (key == "crestOpacity") {
            float v = 0.20f;
            if (!ParseJsonFloat(s, pos, v)) return false;
            layer.crestOpacity = v;
        } else if (key == "speed") {
            float v = 0.5f;
            if (!ParseJsonFloat(s, pos, v)) return false;
            layer.speed = v;
        } else if (key == "amplitude") {
            float v = 8.0f;
            if (!ParseJsonFloat(s, pos, v)) return false;
            layer.amplitude = v;
        } else if (key == "spread") {
            float v = 0.5f;
            if (!ParseJsonFloat(s, pos, v)) return false;
            layer.spread = v;
        } else if (key == "gustReactivity") {
            float v = 0.0f;
            if (!ParseJsonFloat(s, pos, v)) return false;
            layer.gustReactivity = v;
        } else if (key == "shape") {
            std::string val;
            if (!detail::ParseJsonString(s, pos, val)) return false;
            layer.shape = ParseParticleShape(val);
        } else if (key == "sprite") {
            std::string val;
            if (!detail::ParseJsonString(s, pos, val)) return false;
            layer.spriteFile = SanitizeSpriteFilename(val);
        } else if (key == "spriteMaxW") {
            int v = 64;
            if (!detail::ParseJsonInt(s, pos, v)) return false;
            layer.spriteMaxW = ClampU16(v, 1, BackdropEffectSpec::kMaxSpriteDim);
        } else if (key == "spriteMaxH") {
            int v = 64;
            if (!detail::ParseJsonInt(s, pos, v)) return false;
            layer.spriteMaxH = ClampU16(v, 1, BackdropEffectSpec::kMaxSpriteDim);
        } else if (key == "tiers") {
            pos = detail::SkipWs(s, pos);
            if (pos >= s.size() || s[pos] != '{') return false;
            ++pos;
            while (pos < s.size()) {
                pos = detail::SkipWs(s, pos);
                if (pos >= s.size()) return false;
                if (s[pos] == '}') { ++pos; break; }
                if (s[pos] == ',') { ++pos; continue; }
                std::string tierKey;
                if (!detail::ParseJsonString(s, pos, tierKey)) return false;
                pos = detail::SkipWs(s, pos);
                if (pos >= s.size() || s[pos] != ':') return false;
                ++pos;
                if (tierKey == "n3ds") {
                    if (!ParseTierCapsObject(s, pos, layer.n3ds)) return false;
                } else if (tierKey == "o3ds") {
                    if (!ParseTierCapsObject(s, pos, layer.o3ds)) return false;
                } else if (tierKey == "ds") {
                    if (!ParseTierCapsObject(s, pos, layer.ds)) return false;
                } else {
                    if (!detail::SkipJsonValue(s, pos)) return false;
                }
            }
        } else {
            if (!detail::SkipJsonValue(s, pos)) return false;
        }
    }
    return false;
}

}  // namespace fx_detail

/// @brief Strictly clamps all layer counts, tier caps, opacities, and sprite limits for Old 3DS & DS safety.
inline void ClampBackdropEffectSpec(BackdropEffectSpec& spec) {
    spec.id = fx_detail::SanitizeEffectId(spec.id);
    spec.dsFallback = fx_detail::SanitizeEffectId(spec.dsFallback);
    if (spec.dsFallback.empty()) spec.dsFallback = "sakura-drift";

    if (spec.layers.size() > BackdropEffectSpec::kMaxLayers) {
        spec.layers.resize(BackdropEffectSpec::kMaxLayers);
    }

    auto clampTier = [](FxTierCaps& t, uint16_t maxCount, uint16_t maxSec) {
        if (t.count > maxCount) t.count = maxCount;
        if (t.secondary > maxSec) t.secondary = maxSec;
        t.amplitude = fx_detail::ClampFinite(t.amplitude, 0.0f, 32.0f, 0.0f);
        t.opacityScale = fx_detail::ClampFinite(t.opacityScale, 0.0f, 1.0f, 1.0f);
    };

    for (auto& layer : spec.layers) {
        layer.primaryColor.mixT = fx_detail::ClampFinite(layer.primaryColor.mixT, 0.0f, 1.0f, 0.5f);
        layer.secondaryColor.mixT = fx_detail::ClampFinite(layer.secondaryColor.mixT, 0.0f, 1.0f, 0.5f);
        layer.opacity = fx_detail::ClampFinite(layer.opacity, 0.0f, 1.0f, 0.2f);
        layer.crestOpacity = fx_detail::ClampFinite(layer.crestOpacity, 0.0f, 1.0f, 0.2f);
        layer.speed = fx_detail::ClampFinite(layer.speed, 0.0f, 4.0f, 0.5f);
        layer.amplitude = fx_detail::ClampFinite(layer.amplitude, 0.0f, 32.0f, 8.0f);
        layer.spread = fx_detail::ClampFinite(layer.spread, 0.0f, 1.0f, 0.5f);
        layer.gustReactivity = fx_detail::ClampFinite(layer.gustReactivity, 0.0f, 2.0f, 0.0f);
        layer.spriteFile = fx_detail::SanitizeSpriteFilename(layer.spriteFile);
        layer.spriteMaxW = std::clamp<uint16_t>(layer.spriteMaxW, 1, BackdropEffectSpec::kMaxSpriteDim);
        layer.spriteMaxH = std::clamp<uint16_t>(layer.spriteMaxH, 1, BackdropEffectSpec::kMaxSpriteDim);

        switch (layer.kind) {
            case FxLayerKind::Gradient:
                clampTier(layer.n3ds, 6, 0);
                clampTier(layer.o3ds, 4, 0);
                clampTier(layer.ds, 4, 0);
                break;
            case FxLayerKind::CaseRefraction:
                clampTier(layer.n3ds, 6, 4);
                clampTier(layer.o3ds, 4, 2);
                clampTier(layer.ds, 0, 0);
                layer.ds.extraCaustic = false;
                break;
            case FxLayerKind::Particles:
                clampTier(layer.n3ds, 48, 8);
                clampTier(layer.o3ds, 24, 4);
                clampTier(layer.ds, 16, 4);
                break;
            case FxLayerKind::Ribbons:
                clampTier(layer.n3ds, 4, 64);
                clampTier(layer.o3ds, 3, 32);
                clampTier(layer.ds, 2, 20);
                break;
            case FxLayerKind::MeshGrid:
                clampTier(layer.n3ds, 10, 8);
                clampTier(layer.o3ds, 6, 5);
                clampTier(layer.ds, 0, 0);
                break;
        }
    }
}

/// @brief Parses and strictly validates/clamps an effect.json specification.
inline bool ParseBackdropEffectJson(
    std::string_view json,
    std::string_view fallbackId,
    BackdropEffectSpec& out,
    std::string* errOut = nullptr) {

    size_t pos = detail::SkipWs(json, 0);
    if (pos >= json.size() || json[pos] != '{') {
        if (errOut) *errOut = "Root must be a JSON object";
        return false;
    }
    ++pos;

    BackdropEffectSpec spec;
    spec.id = fx_detail::SanitizeEffectId(fallbackId);
    spec.supportsN3ds = false;
    spec.supportsO3ds = false;
    spec.supportsDs = false;
    bool sawSchema = false;
    bool sawTargets = false;

    while (pos < json.size()) {
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size()) {
            if (errOut) *errOut = "Unexpected end of JSON";
            return false;
        }
        if (json[pos] == '}') break;
        if (json[pos] == ',') { ++pos; continue; }

        std::string key;
        if (!detail::ParseJsonString(json, pos, key)) {
            if (errOut) *errOut = "Invalid property key";
            return false;
        }
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') {
            if (errOut) *errOut = "Expected ':' after property key";
            return false;
        }
        ++pos;
        pos = detail::SkipWs(json, pos);

        if (key == "schemaVersion") {
            int ver = 0;
            if (!detail::ParseJsonInt(json, pos, ver)) {
                if (errOut) *errOut = "schemaVersion must be an integer";
                return false;
            }
            spec.schemaVersion = static_cast<uint32_t>(std::max(0, ver));
            sawSchema = true;
        } else if (key == "id") {
            std::string val;
            if (!detail::ParseJsonString(json, pos, val)) return false;
            spec.id = fx_detail::SanitizeEffectId(val);
        } else if (key == "name") {
            if (!detail::ParseJsonString(json, pos, spec.name)) return false;
        } else if (key == "description") {
            if (!detail::ParseJsonString(json, pos, spec.description)) return false;
        } else if (key == "dsFallback") {
            std::string val;
            if (!detail::ParseJsonString(json, pos, val)) return false;
            spec.dsFallback = fx_detail::SanitizeEffectId(val);
        } else if (key == "targets") {
            if (pos >= json.size() || json[pos] != '[') return false;
            ++pos;
            sawTargets = true;
            while (pos < json.size()) {
                pos = detail::SkipWs(json, pos);
                if (pos >= json.size()) return false;
                if (json[pos] == ']') { ++pos; break; }
                if (json[pos] == ',') { ++pos; continue; }
                std::string t;
                if (!detail::ParseJsonString(json, pos, t)) return false;
                if (fx_detail::EqualsIgnoreCase(t, "n3ds")) spec.supportsN3ds = true;
                else if (fx_detail::EqualsIgnoreCase(t, "o3ds")) spec.supportsO3ds = true;
                else if (fx_detail::EqualsIgnoreCase(t, "ds")) spec.supportsDs = true;
            }
        } else if (key == "layers") {
            if (pos >= json.size() || json[pos] != '[') return false;
            ++pos;
            while (pos < json.size()) {
                pos = detail::SkipWs(json, pos);
                if (pos >= json.size()) return false;
                if (json[pos] == ']') { ++pos; break; }
                if (json[pos] == ',') { ++pos; continue; }
                FxLayerSpec layer;
                bool validKind = false;
                if (!fx_detail::ParseLayerObject(json, pos, layer, validKind)) {
                    if (errOut) *errOut = "Malformed layer object";
                    return false;
                }
                if (validKind && spec.layers.size() < BackdropEffectSpec::kMaxLayers) {
                    spec.layers.push_back(std::move(layer));
                }
            }
        } else {
            if (!detail::SkipJsonValue(json, pos)) return false;
        }
    }

    if (!sawSchema || spec.schemaVersion != BackdropEffectSpec::kSchemaVersion) {
        if (errOut) *errOut = "Unsupported or missing schemaVersion (expected 1)";
        return false;
    }
    if (spec.id.empty() || spec.name.empty()) {
        if (errOut) *errOut = "Effect id and name must be non-empty";
        return false;
    }
    if (!sawTargets) {
        spec.supportsN3ds = true;
        spec.supportsO3ds = true;
    }
    if (spec.layers.empty()) {
        if (errOut) *errOut = "Effect must contain at least one valid layer";
        return false;
    }

    ClampBackdropEffectSpec(spec);
    out = std::move(spec);
    return true;
}

/// @brief Returns whether the given effect can execute natively on the requested hardware target.
inline bool IsEffectCompatibleWithTarget(const BackdropEffectSpec& spec, FxTarget target) {
    switch (target) {
        case FxTarget::N3ds: return spec.supportsN3ds;
        case FxTarget::O3ds: return spec.supportsO3ds;
        case FxTarget::Ds: {
            if (!spec.supportsDs) return false;
            if (spec.id == "calm") return true;
            for (const auto& layer : spec.layers) {
                if (layer.kind == FxLayerKind::Particles || layer.kind == FxLayerKind::Ribbons) {
                    if (layer.ds.count > 0) return true;
                }
            }
            for (const auto& layer : spec.layers) {
                if (layer.kind == FxLayerKind::Gradient) return true;
            }
            return false;
        }
    }
    return false;
}

/// @brief Resolves the active effect spec, handling Reduce Motion and DS fallback gracefully.
inline const BackdropEffectSpec* ResolveEffectForTarget(
    const std::vector<BackdropEffectSpec>& specs,
    std::string_view requestedId,
    FxTarget target,
    bool reducedMotion) {

    auto findById = [&](std::string_view id) -> const BackdropEffectSpec* {
        for (const auto& s : specs) {
            if (s.id == id) return &s;
        }
        return nullptr;
    };

    if (reducedMotion) {
        if (const auto* calm = findById("calm")) {
            if (IsEffectCompatibleWithTarget(*calm, target)) return calm;
        }
    }

    if (const auto* req = findById(requestedId)) {
        if (IsEffectCompatibleWithTarget(*req, target)) return req;
        if (!req->dsFallback.empty()) {
            if (const auto* fb = findById(req->dsFallback)) {
                if (IsEffectCompatibleWithTarget(*fb, target)) return fb;
            }
        }
    }

    if (target == FxTarget::Ds) {
        if (const auto* sak = findById("sakura-drift")) {
            if (IsEffectCompatibleWithTarget(*sak, target)) return sak;
        }
    }
    if (const auto* calm = findById("calm")) {
        if (IsEffectCompatibleWithTarget(*calm, target)) return calm;
    }
    for (const auto& s : specs) {
        if (IsEffectCompatibleWithTarget(s, target)) return &s;
    }
    return specs.empty() ? nullptr : &specs[0];
}

inline std::string_view BuiltInEffectJson(std::string_view id) {
    if (id == "prism-rays") {
        return R"fx({
  "schemaVersion": 1,
  "id": "prism-rays",
  "name": "Prism Rays",
  "description": "Soft grazing dispersion sheets refracting off the beveled glass case.",
  "targets": ["n3ds", "o3ds"],
  "dsFallback": "sakura-drift",
  "layers": [
    {
      "kind": "gradient",
      "primaryColor": "theme_bg",
      "secondaryColor": "mix(theme,cover,0.32)",
      "opacity": 0.92,
      "tiers": {
        "n3ds": { "count": 5, "opacityScale": 1.0 },
        "o3ds": { "count": 3, "opacityScale": 0.9 },
        "ds":   { "count": 0, "opacityScale": 0.0 }
      }
    },
    {
      "kind": "case_refraction",
      "primaryColor": "cover_accent",
      "secondaryColor": "theme_accent",
      "opacity": 0.28,
      "crestOpacity": 0.36,
      "speed": 0.42,
      "spread": 0.56,
      "tiers": {
        "n3ds": { "count": 5, "extraCaustic": true,  "opacityScale": 1.0 },
        "o3ds": { "count": 3, "extraCaustic": false, "opacityScale": 0.85 },
        "ds":   { "count": 0, "extraCaustic": false, "opacityScale": 0.0 }
      }
    }
  ]
})fx";
    }
    if (id == "sakura-drift") {
        return R"fx({
  "schemaVersion": 1,
  "id": "sakura-drift",
  "name": "Sakura Drift",
  "description": "Dual-plane drifting sakura petals with margin starlight glints and switch breeze.",
  "targets": ["n3ds", "o3ds", "ds"],
  "dsFallback": "sakura-drift",
  "layers": [
    {
      "kind": "gradient",
      "primaryColor": "theme_bg",
      "secondaryColor": "cover_accent",
      "opacity": 0.90,
      "tiers": {
        "n3ds": { "count": 5, "opacityScale": 1.0 },
        "o3ds": { "count": 3, "opacityScale": 0.9 },
        "ds":   { "count": 3, "opacityScale": 0.85 }
      }
    },
    {
      "kind": "particles",
      "shape": "petal",
      "primaryColor": "theme_accent",
      "secondaryColor": "cover_accent",
      "opacity": 0.60,
      "speed": 0.62,
      "amplitude": 14.0,
      "gustReactivity": 1.0,
      "tiers": {
        "n3ds": { "count": 32, "amplitude": 14.0, "opacityScale": 1.0 },
        "o3ds": { "count": 16, "amplitude": 11.0, "opacityScale": 0.92 },
        "ds":   { "count": 12, "amplitude": 8.0,  "opacityScale": 0.85 }
      }
    },
    {
      "kind": "particles",
      "shape": "starlight",
      "primaryColor": "mix(theme,cover,0.45)",
      "secondaryColor": "theme_accent",
      "opacity": 0.34,
      "speed": 0.38,
      "amplitude": 4.0,
      "gustReactivity": 0.25,
      "tiers": {
        "n3ds": { "count": 10, "opacityScale": 1.0 },
        "o3ds": { "count": 6,  "opacityScale": 0.85 },
        "ds":   { "count": 4,  "opacityScale": 0.80 }
      }
    }
  ]
})fx";
    }
    if (id == "silk-wave") {
        return R"fx({
  "schemaVersion": 1,
  "id": "silk-wave",
  "name": "Silk Wave",
  "description": "Whisper-soft gossamer wave ribbons blending theme tint gently into cover hue.",
  "targets": ["n3ds", "o3ds", "ds"],
  "dsFallback": "silk-wave",
  "layers": [
    {
      "kind": "gradient",
      "primaryColor": "theme_bg",
      "secondaryColor": "cover_accent",
      "opacity": 0.92,
      "tiers": {
        "n3ds": { "count": 5, "opacityScale": 1.0 },
        "o3ds": { "count": 3, "opacityScale": 0.9 },
        "ds":   { "count": 3, "opacityScale": 0.85 }
      }
    },
    {
      "kind": "ribbons",
      "primaryColor": "theme_accent",
      "secondaryColor": "mix(theme,cover,0.45)",
      "opacity": 0.07,
      "crestOpacity": 0.20,
      "speed": 0.34,
      "amplitude": 8.0,
      "tiers": {
        "n3ds": { "count": 3, "secondary": 48, "amplitude": 8.5, "opacityScale": 1.0 },
        "o3ds": { "count": 2, "secondary": 24, "amplitude": 7.5, "opacityScale": 0.95 },
        "ds":   { "count": 2, "secondary": 16, "amplitude": 6.5, "opacityScale": 0.90 }
      }
    }
  ]
})fx";
    }
    if (id == "aurora-mesh") {
        return R"fx({
  "schemaVersion": 1,
  "id": "aurora-mesh",
  "name": "Aurora Mesh",
  "description": "Slow-orbiting Gouraud vertex-colored mesh curtains blending theme and cover tones.",
  "targets": ["n3ds", "o3ds"],
  "dsFallback": "sakura-drift",
  "layers": [
    {
      "kind": "gradient",
      "primaryColor": "theme_bg",
      "secondaryColor": "cover_accent",
      "opacity": 0.88,
      "tiers": {
        "n3ds": { "count": 5, "opacityScale": 1.0 },
        "o3ds": { "count": 3, "opacityScale": 0.9 },
        "ds":   { "count": 0, "opacityScale": 0.0 }
      }
    },
    {
      "kind": "mesh_grid",
      "primaryColor": "theme_accent",
      "secondaryColor": "cover_accent",
      "opacity": 0.24,
      "speed": 0.28,
      "amplitude": 10.0,
      "tiers": {
        "n3ds": { "count": 8, "secondary": 6, "opacityScale": 1.0 },
        "o3ds": { "count": 6, "secondary": 4, "opacityScale": 0.88 },
        "ds":   { "count": 0, "secondary": 0, "opacityScale": 0.0 }
      }
    }
  ]
})fx";
    }
    if (id == "starlight-bokeh") {
        return R"fx({
  "schemaVersion": 1,
  "id": "starlight-bokeh",
  "name": "Starlight Bokeh",
  "description": "Soft radial-falloff additive depth orbs rising gently across three planes.",
  "targets": ["n3ds", "o3ds", "ds"],
  "dsFallback": "starlight-bokeh",
  "layers": [
    {
      "kind": "gradient",
      "primaryColor": "theme_bg",
      "secondaryColor": "cover_accent",
      "opacity": 0.90,
      "tiers": {
        "n3ds": { "count": 5, "opacityScale": 1.0 },
        "o3ds": { "count": 3, "opacityScale": 0.9 },
        "ds":   { "count": 3, "opacityScale": 0.85 }
      }
    },
    {
      "kind": "particles",
      "shape": "bokeh_orb",
      "primaryColor": "theme_accent",
      "secondaryColor": "mix(theme,cover,0.50)",
      "opacity": 0.24,
      "speed": 0.45,
      "amplitude": 6.0,
      "gustReactivity": 0.35,
      "tiers": {
        "n3ds": { "count": 18, "opacityScale": 1.0 },
        "o3ds": { "count": 10, "opacityScale": 0.9 },
        "ds":   { "count": 8,  "opacityScale": 0.85 }
      }
    }
  ]
})fx";
    }
    if (id == "calm") {
        return R"fx({
  "schemaVersion": 1,
  "id": "calm",
  "name": "Calm / Static",
  "description": "Pure static Aura radial gradient for minimal distraction and Reduce Motion.",
  "targets": ["n3ds", "o3ds", "ds"],
  "dsFallback": "calm",
  "layers": [
    {
      "kind": "gradient",
      "primaryColor": "theme_bg",
      "secondaryColor": "cover_accent",
      "opacity": 0.88,
      "tiers": {
        "n3ds": { "count": 4, "opacityScale": 0.9 },
        "o3ds": { "count": 3, "opacityScale": 0.85 },
        "ds":   { "count": 2, "opacityScale": 0.80 }
      }
    }
  ]
})fx";
    }
    return {};
}

inline std::vector<BackdropEffectSpec> LoadBuiltInBackdropEffects() {
    static constexpr const char* kIds[] = {
        "prism-rays",
        "sakura-drift",
        "silk-wave",
        "aurora-mesh",
        "starlight-bokeh",
        "calm",
    };
    std::vector<BackdropEffectSpec> list;
    list.reserve(6);
    for (const char* id : kIds) {
        BackdropEffectSpec spec;
        if (ParseBackdropEffectJson(BuiltInEffectJson(id), id, spec)) {
            list.push_back(std::move(spec));
        }
    }
    return list;
}

}  // namespace aura
