#pragma once

#include "aura_atomic_fs.h"
#include "theme.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

namespace aura {

/// @brief Unified v2 transaction protocol shared between `lumen` (DS) and `aura-lens` (Mac)
///        for atomic replacement of `/_pico/picoLoader9.bin` and `/_pico/picoLoader7.bin`.
///        NEVER rotates `/_pico` itself or deletes arbitrary user files inside `/_pico`.
struct PicoSwapPaths {
    static constexpr const char* Journal() { return "/_lumen/.pico_swap.json"; }
    static constexpr const char* TxRoot() { return "/_lumen/.pico_tx"; }
    static constexpr const char* NewDir() { return "/_lumen/.pico_tx/new"; }
    static constexpr const char* PrevDir() { return "/_lumen/.pico_tx/prev"; }
    static constexpr const char* ActiveLoader9() { return "/_pico/picoLoader9.bin"; }
    static constexpr const char* ActiveLoader7() { return "/_pico/picoLoader7.bin"; }
    static constexpr const char* PrevLoader9() { return "/_lumen/.pico_tx/prev/picoLoader9.bin"; }
    static constexpr const char* PrevLoader7() { return "/_lumen/.pico_tx/prev/picoLoader7.bin"; }
    static constexpr const char* NewLoader9() { return "/_lumen/.pico_tx/new/picoLoader9.bin"; }
    static constexpr const char* NewLoader7() { return "/_lumen/.pico_tx/new/picoLoader7.bin"; }
};

struct PicoSwapJournalV2 {
    uint32_t schemaVersion = 2;
    std::string txId;
    std::string writer;       // "lumen" | "aura-lens"
    std::string phase;        // "STAGING" | "BACKING_UP" | "COMMITTING" | "VERIFYING"
    std::string targetPackId; // [A-Za-z0-9_-]{1,32}
    bool hadPrev9 = false;
    bool hadPrev7 = false;
    std::string prevSha9;     // "" if !hadPrev9, else 64 hex chars
    std::string prevSha7;     // "" if !hadPrev7, else 64 hex chars
    std::string newSha9;      // 64 hex chars
    std::string newSha7;      // 64 hex chars
};

namespace pico_swap_detail {

inline bool IsHex64(std::string_view s) {
    if (s.size() != 64) return false;
    for (char c : s) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

inline std::string ToLowerHex(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    }
    return out;
}

inline bool IsSafePackId(std::string_view s) {
    if (s.empty() || s.size() > 32) return false;
    for (unsigned char c : s) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_')) {
            return false;
        }
    }
    return true;
}

inline bool IsValidSwapPhase(std::string_view p) {
    return p == "STAGING" || p == "BACKING_UP" || p == "COMMITTING" ||
           p == "VERIFYING" || p == "ROLLBACK_DONE";
}

}  // namespace pico_swap_detail

inline bool ParsePicoSwapJournalV2(std::string_view json, PicoSwapJournalV2& out) {
    size_t pos = detail::SkipWs(json, 0);
    if (pos >= json.size() || json[pos] != '{') return false;
    ++pos;

    PicoSwapJournalV2 j;
    j.schemaVersion = 0;
    bool sawHadPrev9 = false;
    bool sawHadPrev7 = false;
    bool sawClose = false;
    std::vector<std::string> seenKeys;

    while (pos < json.size()) {
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size()) return false;
        if (json[pos] == '}') { ++pos; sawClose = true; break; }
        if (json[pos] == ',') { ++pos; continue; }
        const size_t before = pos;

        std::string key;
        if (!detail::ParseJsonString(json, pos, key)) return false;
        if (std::find(seenKeys.begin(), seenKeys.end(), key) != seenKeys.end()) return false;
        seenKeys.push_back(key);
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') return false;
        ++pos;
        pos = detail::SkipWs(json, pos);

        if (key == "schemaVersion") {
            int64_t iv = -1;
            if (!detail::ParseJsonInt64(json, pos, iv) || iv < 0 || iv > 0xFFFFFFFFLL) return false;
            j.schemaVersion = static_cast<uint32_t>(iv);
        } else if (key == "hadPrev9" || key == "hadPrev7") {
            bool bv = false;
            if (json.substr(pos, 4) == "true") { bv = true; pos += 4; }
            else if (json.substr(pos, 5) == "false") { bv = false; pos += 5; }
            else return false;
            if (key == "hadPrev9") { j.hadPrev9 = bv; sawHadPrev9 = true; }
            else { j.hadPrev7 = bv; sawHadPrev7 = true; }
        } else if (pos < json.size() && json[pos] == '"') {
            std::string sv;
            if (!detail::ParseJsonString(json, pos, sv)) return false;
            if (key == "txId") j.txId = sv;
            else if (key == "writer") j.writer = sv;
            else if (key == "phase") j.phase = sv;
            else if (key == "targetPackId") j.targetPackId = sv;
            else if (key == "prevSha9") j.prevSha9 = sv;
            else if (key == "prevSha7") j.prevSha7 = sv;
            else if (key == "newSha9") j.newSha9 = sv;
            else if (key == "newSha7") j.newSha7 = sv;
            else return false;
        } else {
            return false;
        }
        if (pos <= before) return false;
    }

    if (!sawClose) return false;
    pos = detail::SkipWs(json, pos);
    if (pos != json.size()) return false;

    if (j.schemaVersion != 2) return false;
    if (!pico_swap_detail::IsSafePackId(j.txId)) return false;
    if (j.writer != "lumen" && j.writer != "aura-lens") return false;
    if (!pico_swap_detail::IsValidSwapPhase(j.phase)) return false;
    if (!pico_swap_detail::IsSafePackId(j.targetPackId)) return false;
    if (!sawHadPrev9 || !sawHadPrev7) return false;
    if (j.hadPrev9 && !pico_swap_detail::IsHex64(j.prevSha9)) return false;
    if (!j.hadPrev9 && !j.prevSha9.empty()) return false;
    if (j.hadPrev7 && !pico_swap_detail::IsHex64(j.prevSha7)) return false;
    if (!j.hadPrev7 && !j.prevSha7.empty()) return false;
    if (!pico_swap_detail::IsHex64(j.newSha9) || !pico_swap_detail::IsHex64(j.newSha7)) return false;

    j.prevSha9 = pico_swap_detail::ToLowerHex(j.prevSha9);
    j.prevSha7 = pico_swap_detail::ToLowerHex(j.prevSha7);
    j.newSha9 = pico_swap_detail::ToLowerHex(j.newSha9);
    j.newSha7 = pico_swap_detail::ToLowerHex(j.newSha7);
    out = std::move(j);
    return true;
}

inline std::string SerializePicoSwapJournalV2(const PicoSwapJournalV2& j) {
    char buf[1024];
    int n = std::snprintf(
        buf, sizeof(buf),
        "{\n"
        "  \"schemaVersion\": 2,\n"
        "  \"txId\": \"%s\",\n"
        "  \"writer\": \"%s\",\n"
        "  \"phase\": \"%s\",\n"
        "  \"targetPackId\": \"%s\",\n"
        "  \"hadPrev9\": %s,\n"
        "  \"hadPrev7\": %s,\n"
        "  \"prevSha9\": \"%s\",\n"
        "  \"prevSha7\": \"%s\",\n"
        "  \"newSha9\": \"%s\",\n"
        "  \"newSha7\": \"%s\"\n"
        "}\n",
        j.txId.c_str(),
        j.writer.c_str(),
        j.phase.c_str(),
        j.targetPackId.c_str(),
        j.hadPrev9 ? "true" : "false",
        j.hadPrev7 ? "true" : "false",
        pico_swap_detail::ToLowerHex(j.prevSha9).c_str(),
        pico_swap_detail::ToLowerHex(j.prevSha7).c_str(),
        pico_swap_detail::ToLowerHex(j.newSha9).c_str(),
        pico_swap_detail::ToLowerHex(j.newSha7).c_str());
    if (n <= 0 || static_cast<size_t>(n) >= sizeof(buf)) return {};
    return std::string(buf, static_cast<size_t>(n));
}

}  // namespace aura
