#pragma once

#include "color.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace aura {

/// @brief Virtual user-created collection referencing titles by persistence key (zero SD moving).
struct CustomShelf {
    std::string id;
    std::string name;
    Rgb8 accent{255, 141, 184};
    std::vector<std::string> itemKeys;
};

inline std::string SlugifyShelfId(std::string_view name) {
    std::string out;
    out.reserve(std::min<size_t>(name.size(), 32));
    for (unsigned char ch : name) {
        if (std::isalnum(ch)) {
            out.push_back(static_cast<char>(std::tolower(ch)));
        } else if ((ch == ' ' || ch == '-' || ch == '_') && !out.empty() && out.back() != '-') {
            out.push_back('-');
        }
        if (out.size() >= 32) break;
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    if (out.empty()) out = "shelf";
    return out;
}

inline bool ShelfContainsItem(const CustomShelf& shelf, std::string_view key) {
    for (const auto& k : shelf.itemKeys) {
        if (k == key) return true;
    }
    return false;
}

inline bool ToggleShelfItem(CustomShelf& shelf, std::string_view key) {
    if (key.empty()) return false;
    auto it = std::find(shelf.itemKeys.begin(), shelf.itemKeys.end(), key);
    if (it != shelf.itemKeys.end()) {
        shelf.itemKeys.erase(it);
        return false;
    }
    shelf.itemKeys.emplace_back(key);
    return true;
}

inline Rgb8 PickShelfAccent(size_t index) {
    static constexpr Rgb8 kAccents[6] = {
        Rgb8(255, 141, 184),
        Rgb8(108, 184, 255),
        Rgb8(110, 227, 174),
        Rgb8(255, 197, 107),
        Rgb8(184, 146, 255),
        Rgb8(255, 158, 138),
    };
    return kAccents[index % 6];
}

}  // namespace aura
