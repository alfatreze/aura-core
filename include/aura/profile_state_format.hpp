#pragma once

#include "profiles.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace aura {

inline bool ParseProfileFavoritesJson(std::string_view raw, std::vector<std::string>& outKeys) {
    outKeys.clear();
    size_t pos = detail::SkipWs(raw, 0);
    if (pos >= raw.size()) return false;

    auto pushUnique = [&](std::string item) {
        if (item.empty()) return;
        if (std::find(outKeys.begin(), outKeys.end(), item) == outKeys.end()) {
            outKeys.push_back(std::move(item));
        }
    };

    if (raw[pos] == '[') {
        ++pos;
        bool sawClose = false;
        while (pos < raw.size()) {
            pos = detail::SkipWs(raw, pos);
            if (pos >= raw.size()) return false;
            if (raw[pos] == ']') { ++pos; sawClose = true; break; }
            if (raw[pos] == ',') { ++pos; continue; }
            std::string item;
            if (!detail::ParseJsonString(raw, pos, item)) return false;
            pushUnique(std::move(item));
        }
        if (!sawClose) return false;
        pos = detail::SkipWs(raw, pos);
        return pos == raw.size();
    }

    if (raw[pos] != '{') return false;
    ++pos;
    bool sawClose = false;
    bool sawKeysArray = false;
    while (pos < raw.size()) {
        pos = detail::SkipWs(raw, pos);
        if (pos >= raw.size()) return false;
        if (raw[pos] == '}') { ++pos; sawClose = true; break; }
        if (raw[pos] == ',') { ++pos; continue; }
        const size_t beforePos = pos;
        std::string key;
        if (!detail::ParseJsonString(raw, pos, key)) return false;
        pos = detail::SkipWs(raw, pos);
        if (pos >= raw.size() || raw[pos] != ':') return false;
        ++pos;
        pos = detail::SkipWs(raw, pos);

        if (key == "keys") {
            if (pos >= raw.size() || raw[pos] != '[') return false;
            sawKeysArray = true;
            ++pos;
            bool arrClose = false;
            while (pos < raw.size()) {
                pos = detail::SkipWs(raw, pos);
                if (pos >= raw.size()) return false;
                if (raw[pos] == ']') { ++pos; arrClose = true; break; }
                if (raw[pos] == ',') { ++pos; continue; }
                std::string item;
                if (!detail::ParseJsonString(raw, pos, item)) return false;
                pushUnique(std::move(item));
            }
            if (!arrClose) return false;
        } else {
            if (!detail::SkipJsonValue(raw, pos)) return false;
        }
        if (pos <= beforePos) return false;
    }

    if (!sawClose || !sawKeysArray) return false;
    pos = detail::SkipWs(raw, pos);
    return pos == raw.size();
}

inline std::string SerializeProfileFavoritesJson(std::string_view uid8, const std::vector<std::string>& keys) {
    std::string cleanUid = SanitizeProfileUid8(uid8);
    std::vector<std::string> unique;
    unique.reserve(keys.size());
    for (const auto& k : keys) {
        if (k.empty()) continue;
        if (std::find(unique.begin(), unique.end(), k) == unique.end()) {
            unique.push_back(k);
        }
    }

    std::string out = "{\n";
    out += "  \"schemaVersion\": 1,\n";
    out += "  \"uid8\": \"" + EscapeJsonString(cleanUid) + "\",\n";
    out += "  \"keys\": [";
    for (size_t i = 0; i < unique.size(); ++i) {
        if (i != 0) out += ", ";
        out += "\"" + EscapeJsonString(unique[i]) + "\"";
    }
    out += "]\n}\n";
    return out;
}

struct ProfilePlaytimeEntry {
    std::string id;
    uint32_t playCount = 0;
    uint32_t playMinutes = 0;
};

struct ProfilePlaytimeDoc {
    static constexpr uint32_t kSchemaVersion = 1;
    static constexpr size_t kMaxAppliedSessions = 64;

    uint32_t schemaVersion = kSchemaVersion;
    std::string uid8 = "owner001";
    std::vector<std::string> appliedSessions;
    std::vector<ProfilePlaytimeEntry> entries;
};

inline bool ParseProfilePlaytimeJson(std::string_view raw, ProfilePlaytimeDoc& outDoc) {
    outDoc = ProfilePlaytimeDoc{};
    size_t pos = detail::SkipWs(raw, 0);
    if (pos >= raw.size() || raw[pos] != '{') return false;
    ++pos;

    bool sawClose = false;
    bool sawEntries = false;
    while (pos < raw.size()) {
        pos = detail::SkipWs(raw, pos);
        if (pos >= raw.size()) return false;
        if (raw[pos] == '}') { ++pos; sawClose = true; break; }
        if (raw[pos] == ',') { ++pos; continue; }
        const size_t beforePos = pos;
        std::string key;
        if (!detail::ParseJsonString(raw, pos, key)) return false;
        pos = detail::SkipWs(raw, pos);
        if (pos >= raw.size() || raw[pos] != ':') return false;
        ++pos;
        pos = detail::SkipWs(raw, pos);

        if (key == "schemaVersion") {
            int iv = 1;
            if (!detail::ParseJsonInt(raw, pos, iv) || iv < 1) return false;
            outDoc.schemaVersion = static_cast<uint32_t>(iv);
        } else if (key == "uid8") {
            std::string u;
            if (!detail::ParseJsonString(raw, pos, u)) return false;
            outDoc.uid8 = SanitizeProfileUid8(u);
        } else if (key == "appliedSessions") {
            if (pos >= raw.size() || raw[pos] != '[') return false;
            ++pos;
            bool arrClose = false;
            while (pos < raw.size()) {
                pos = detail::SkipWs(raw, pos);
                if (pos >= raw.size()) return false;
                if (raw[pos] == ']') { ++pos; arrClose = true; break; }
                if (raw[pos] == ',') { ++pos; continue; }
                std::string sid;
                if (!detail::ParseJsonString(raw, pos, sid)) return false;
                if (!sid.empty() &&
                    std::find(outDoc.appliedSessions.begin(), outDoc.appliedSessions.end(), sid) ==
                        outDoc.appliedSessions.end()) {
                    outDoc.appliedSessions.push_back(std::move(sid));
                }
            }
            if (!arrClose) return false;
        } else if (key == "entries") {
            if (pos >= raw.size() || raw[pos] != '[') return false;
            sawEntries = true;
            ++pos;
            bool arrClose = false;
            while (pos < raw.size()) {
                pos = detail::SkipWs(raw, pos);
                if (pos >= raw.size()) return false;
                if (raw[pos] == ']') { ++pos; arrClose = true; break; }
                if (raw[pos] == ',') { ++pos; continue; }
                if (raw[pos] != '{') return false;
                ++pos;
                ProfilePlaytimeEntry rec;
                bool itemClose = false;
                while (pos < raw.size()) {
                    pos = detail::SkipWs(raw, pos);
                    if (pos >= raw.size()) return false;
                    if (raw[pos] == '}') { ++pos; itemClose = true; break; }
                    if (raw[pos] == ',') { ++pos; continue; }
                    const size_t itemBefore = pos;
                    std::string ek;
                    if (!detail::ParseJsonString(raw, pos, ek)) return false;
                    pos = detail::SkipWs(raw, pos);
                    if (pos >= raw.size() || raw[pos] != ':') return false;
                    ++pos;
                    pos = detail::SkipWs(raw, pos);
                    if (ek == "id" || ek == "gameCode" || ek == "code") {
                        std::string v;
                        if (!detail::ParseJsonString(raw, pos, v)) return false;
                        if (rec.id.empty() || ek == "id") rec.id = std::move(v);
                    } else if (ek == "playCount") {
                        int v = 0;
                        if (!detail::ParseJsonInt(raw, pos, v)) return false;
                        rec.playCount = static_cast<uint32_t>(std::max(0, v));
                    } else if (ek == "playMinutes" || ek == "minutes") {
                        int v = 0;
                        if (!detail::ParseJsonInt(raw, pos, v)) return false;
                        rec.playMinutes = static_cast<uint32_t>(std::max(0, v));
                    } else {
                        if (!detail::SkipJsonValue(raw, pos)) return false;
                    }
                    if (pos <= itemBefore) return false;
                }
                if (!itemClose) return false;
                if (!rec.id.empty()) {
                    outDoc.entries.push_back(std::move(rec));
                }
            }
            if (!arrClose) return false;
        } else {
            if (!detail::SkipJsonValue(raw, pos)) return false;
        }
        if (pos <= beforePos) return false;
    }

    if (!sawClose || !sawEntries) return false;
    pos = detail::SkipWs(raw, pos);
    return pos == raw.size();
}

inline bool ParseLegacyPlaytimeTxt(std::string_view raw, std::string_view uid8, ProfilePlaytimeDoc& outDoc) {
    outDoc = ProfilePlaytimeDoc{};
    outDoc.uid8 = SanitizeProfileUid8(uid8);
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t end = raw.find('\n', pos);
        if (end == std::string_view::npos) end = raw.size();
        std::string_view line = raw.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        size_t eq = line.find('=');
        if (eq != std::string_view::npos && eq > 0) {
            std::string code(line.substr(0, eq));
            std::string valStr(line.substr(eq + 1));
            uint32_t mins = static_cast<uint32_t>(std::strtoul(valStr.c_str(), nullptr, 10));
            bool merged = false;
            for (auto& e : outDoc.entries) {
                if (e.id == code) {
                    e.playMinutes = std::max(e.playMinutes, mins);
                    merged = true;
                    break;
                }
            }
            if (!merged) {
                outDoc.entries.push_back(ProfilePlaytimeEntry{std::move(code), mins > 0 ? 1u : 0u, mins});
            }
        }
        pos = end + 1;
    }
    return true;
}

inline bool CreditPlaytimeSessionIdempotent(
    ProfilePlaytimeDoc& doc,
    std::string_view id,
    uint32_t addMinutes,
    std::string_view sessionId) {

    if (id.empty()) return false;
    if (!sessionId.empty()) {
        if (std::find(doc.appliedSessions.begin(), doc.appliedSessions.end(), sessionId) !=
            doc.appliedSessions.end()) {
            return false;  // Already durably credited; replay is an exact no-op.
        }
    }

    bool updated = false;
    for (auto& e : doc.entries) {
        if (e.id == id) {
            ++e.playCount;
            e.playMinutes += addMinutes;
            updated = true;
            break;
        }
    }
    if (!updated) {
        doc.entries.push_back(ProfilePlaytimeEntry{std::string(id), 1u, addMinutes});
    }

    if (!sessionId.empty()) {
        doc.appliedSessions.emplace_back(sessionId);
        while (doc.appliedSessions.size() > ProfilePlaytimeDoc::kMaxAppliedSessions) {
            doc.appliedSessions.erase(doc.appliedSessions.begin());
        }
    }
    return true;
}

inline uint32_t LookupPlaytimeMinutes(const ProfilePlaytimeDoc& doc, std::string_view id) {
    for (const auto& e : doc.entries) {
        if (e.id == id) return e.playMinutes;
    }
    return 0u;
}

inline std::string SerializeProfilePlaytimeJson(const ProfilePlaytimeDoc& doc) {
    std::string cleanUid = SanitizeProfileUid8(doc.uid8);
    std::string out = "{\n";
    out += "  \"schemaVersion\": 1,\n";
    out += "  \"uid8\": \"" + EscapeJsonString(cleanUid) + "\",\n";
    out += "  \"appliedSessions\": [";
    for (size_t i = 0; i < doc.appliedSessions.size(); ++i) {
        if (i != 0) out += ", ";
        out += "\"" + EscapeJsonString(doc.appliedSessions[i]) + "\"";
    }
    out += "],\n";
    out += "  \"entries\": [\n";
    bool first = true;
    for (const auto& e : doc.entries) {
        if (e.id.empty() || (e.playCount == 0 && e.playMinutes == 0)) continue;
        if (!first) out += ",\n";
        first = false;
        out += "    { \"id\": \"" + EscapeJsonString(e.id) + "\", \"playCount\": " +
               std::to_string(static_cast<unsigned long>(e.playCount)) + ", \"playMinutes\": " +
               std::to_string(static_cast<unsigned long>(e.playMinutes)) + " }";
    }
    if (!first) out += "\n";
    out += "  ]\n}\n";
    return out;
}

}  // namespace aura
