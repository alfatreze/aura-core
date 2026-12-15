#pragma once

#include "metadata.hpp"

#include <string_view>

namespace aura {

inline bool JsonHasKey(std::string_view json, std::string_view key) {
    return json.find("\"" + std::string(key) + "\"") != std::string_view::npos;
}

inline bool ValidateSettingsJsonKeys(std::string_view json) {
    return JsonHasKey(json, "themeId") &&
           JsonHasKey(json, "darkModeOverride") &&
           JsonHasKey(json, "accentPreset") &&
           JsonHasKey(json, "petalDensity") &&
           JsonHasKey(json, "depth3dPercent") &&
           JsonHasKey(json, "kioskMode") &&
           JsonHasKey(json, "guestPin") &&
           JsonHasKey(json, "locale");
}

inline bool ValidateThemeJsonKeys(std::string_view json) {
    return JsonHasKey(json, "name") &&
           JsonHasKey(json, "primaryColor") &&
           JsonHasKey(json, "darkTheme");
}

inline bool ValidateBacklogJsonKeys(std::string_view json) {
    return JsonHasKey(json, "version") &&
           JsonHasKey(json, "entries");
}

inline bool ValidateEffectJsonKeys(std::string_view json) {
    return JsonHasKey(json, "schemaVersion") &&
           JsonHasKey(json, "id") &&
           JsonHasKey(json, "name") &&
           JsonHasKey(json, "layers");
}

}  // namespace aura
