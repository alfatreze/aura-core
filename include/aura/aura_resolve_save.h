#pragma once

#include "aura_atomic_fs.h"

#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define AURA_MAX_SAVE_PATH 256u

#ifdef __cplusplus
extern "C" {
#endif

static inline const char* aura_strip_drive_prefix(const char* rawPath) {
    if (!rawPath) return "";
    if ((rawPath[0] == 's' || rawPath[0] == 'S') &&
        (rawPath[1] == 'd' || rawPath[1] == 'D') &&
        (rawPath[2] == 'm' || rawPath[2] == 'M') &&
        (rawPath[3] == 'c' || rawPath[3] == 'C') &&
        rawPath[4] == ':') {
        return rawPath + 5;
    }
    if ((rawPath[0] == 's' || rawPath[0] == 'S') &&
        (rawPath[1] == 'd' || rawPath[1] == 'D') &&
        rawPath[2] == ':') {
        return rawPath + 3;
    }
    if ((rawPath[0] == 'f' || rawPath[0] == 'F') &&
        (rawPath[1] == 'a' || rawPath[1] == 'A') &&
        (rawPath[2] == 't' || rawPath[2] == 'T') &&
        rawPath[3] == ':') {
        return rawPath + 4;
    }
    return rawPath;
}

/// @brief Canonicalizes a DS ROM path: strips drive prefix, maps '\\' -> '/',
///        collapses duplicate slashes, and guarantees a single leading '/'.
///        Returns false if empty or truncated.
static inline bool aura_canonicalize_rom_path(const char* rawPath, char* outPath, size_t outSize) {
    if (!rawPath || !outPath || outSize < 2) return false;
    const char* p = aura_strip_drive_prefix(rawPath);
    if (!p || p[0] == '\0') {
        outPath[0] = '\0';
        return false;
    }

    size_t w = 0;
    outPath[w++] = '/';
    bool prevSlash = true;

    for (size_t i = 0; p[i] != '\0'; ++i) {
        char ch = (p[i] == '\\') ? '/' : p[i];
        if (ch == '/') {
            if (prevSlash) continue;
            prevSlash = true;
        } else {
            prevSlash = false;
        }
        if (w + 1 >= outSize) {
            outPath[0] = '\0';
            return false;
        }
        outPath[w++] = ch;
    }
    while (w > 1 && outPath[w - 1] == '/') {
        --w;
    }
    if (w <= 1) {
        outPath[0] = '\0';
        return false;
    }
    outPath[w] = '\0';
    return true;
}

static inline uint8_t aura_crc8_bytes(const char* s) {
    uint8_t crc = 0x00u;
    if (!s) return crc;
    for (; *s != '\0'; ++s) {
        crc ^= (uint8_t)(*s);
        for (int b = 0; b < 8; ++b) {
            if (crc & 0x80u) {
                crc = (uint8_t)((crc << 1) ^ 0x07u);
            } else {
                crc = (uint8_t)(crc << 1);
            }
        }
    }
    return crc;
}

/// @brief Deterministic CRC-8 (SMBUS poly 0x07) over canonicalized ROM path bytes.
static inline uint8_t aura_crc8_path(const char* rawPath) {
    char canon[512];
    if (aura_canonicalize_rom_path(rawPath, canon, sizeof(canon))) {
        return aura_crc8_bytes(canon);
    }
    const char* p = aura_strip_drive_prefix(rawPath);
    uint8_t crc = 0x00u;
    if (!p) return crc;
    for (; *p != '\0'; ++p) {
        uint8_t ch = (uint8_t)((*p == '\\') ? '/' : *p);
        crc ^= ch;
        for (int b = 0; b < 8; ++b) {
            if (crc & 0x80u) crc = (uint8_t)((crc << 1) ^ 0x07u);
            else crc = (uint8_t)(crc << 1);
        }
    }
    return crc;
}

/// @brief Deterministic FNV-1a 32-bit digest over canonicalized ROM path bytes (eliminates CRC-8 collisions).
static inline uint32_t aura_fnv32_path(const char* rawPath) {
    char canon[512];
    const char* p = canon;
    if (!aura_canonicalize_rom_path(rawPath, canon, sizeof(canon))) {
        p = aura_strip_drive_prefix(rawPath);
    }
    uint32_t h = 2166136261u;
    if (!p) return h;
    for (; *p != '\0'; ++p) {
        uint8_t ch = (uint8_t)((*p == '\\') ? '/' : *p);
        h ^= (uint32_t)ch;
        h *= 16777619u;
    }
    return h;
}

static inline void aura_sanitize_uid8(const char* rawUid, char outUid[9]) {
    size_t w = 0;
    if (rawUid) {
        for (size_t i = 0; rawUid[i] != '\0' && w < 8; ++i) {
            unsigned char c = (unsigned char)rawUid[i];
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                outUid[w++] = (char)c;
            } else if (c >= 'A' && c <= 'Z') {
                outUid[w++] = (char)(c - 'A' + 'a');
            }
        }
    }
    if (w == 0) {
        memcpy(outUid, "guest001", 9);
    } else {
        outUid[w] = '\0';
    }
}

static inline bool aura_is_prefix4_dash(const char* s) {
    if (!s || !s[0] || !s[1] || !s[2] || s[3] != '-') return false;
    char a = (char)toupper((unsigned char)s[0]);
    char b = (char)toupper((unsigned char)s[1]);
    char c = (char)toupper((unsigned char)s[2]);
    return (a == 'N' && b == 'T' && c == 'R') ||
           (a == 'T' && b == 'W' && c == 'L') ||
           (a == 'C' && b == 'T' && c == 'R') ||
           (a == 'K' && b == 'T' && c == 'R');
}

/// @brief Canonicalizes a DS/3DS product/game code: strips NTR-/TWL-/CTR-/KTR- prefix before extracting 4 raw ASCII chars.
static inline void aura_sanitize_gamecode4(const char* rawCode, char outCode[5]) {
    const char* p = rawCode;
    if (p && aura_is_prefix4_dash(p)) {
        p += 4;
    }
    size_t w = 0;
    if (p) {
        for (size_t i = 0; p[i] != '\0' && w < 4; ++i) {
            unsigned char c = (unsigned char)p[i];
            if (c >= '0' && c <= '9') {
                outCode[w++] = (char)c;
            } else if (c >= 'A' && c <= 'Z') {
                outCode[w++] = (char)c;
            } else if (c >= 'a' && c <= 'z') {
                outCode[w++] = (char)(c - 'a' + 'A');
            }
        }
    }
    while (w < 4) outCode[w++] = 'X';
    outCode[4] = '\0';
}

static inline void aura_raw_prefix4(const char* rawCode, char outCode[5]) {
    size_t w = 0;
    if (rawCode) {
        for (size_t i = 0; rawCode[i] != '\0' && w < 4; ++i) {
            unsigned char c = (unsigned char)rawCode[i];
            if (c >= '0' && c <= '9') outCode[w++] = (char)c;
            else if (c >= 'A' && c <= 'Z') outCode[w++] = (char)c;
            else if (c >= 'a' && c <= 'z') outCode[w++] = (char)(c - 'a' + 'A');
        }
    }
    while (w < 4) outCode[w++] = 'X';
    outCode[4] = '\0';
}

/// @brief Legacy v1 CRC-8 save path resolver (`/_aura/p/<uid8>/nds/<GAMECODE4>_<crc8>.sav`) for conflict discovery & migration.
static inline bool aura_resolve_legacy_crc8_save(
    const char* uid8,
    const char* gameCode4,
    const char* romPath,
    char* outSavePath,
    size_t outSize) {

    if (!outSavePath || outSize == 0) return false;
    char canon[512];
    if (!aura_canonicalize_rom_path(romPath, canon, sizeof(canon))) {
        outSavePath[0] = '\0';
        return false;
    }
    char cleanUid[9];
    aura_sanitize_uid8(uid8, cleanUid);
    char cleanCode[5];
    aura_sanitize_gamecode4(gameCode4, cleanCode);
    uint8_t hash8 = aura_crc8_bytes(canon);

    int n = snprintf(
        outSavePath,
        outSize,
        "/_aura/p/%s/nds/%s_%02x.sav",
        cleanUid,
        cleanCode,
        (unsigned)hash8);
    if (n <= 0 || (size_t)n >= outSize) {
        outSavePath[0] = '\0';
        return false;
    }
    return true;
}

/// @brief Enumerates all historical v1 CRC-8 save aliases (`CODE_crcRoot`, `NTR-prefix_crcRoot`,
///        `CODE_crcNoRoot`, `NTR-prefix_crcNoRoot`) deduplicated in priority order (`P0-10`).
static inline bool aura_enumerate_legacy_crc8_saves(
    const char* uid8,
    const char* rawGameCode,
    const char* romPath,
    char (*outPaths)[AURA_MAX_SAVE_PATH],
    size_t maxPaths,
    size_t* outCount) {

    if (outCount) *outCount = 0;
    if (!outPaths || maxPaths == 0 || !outCount) return false;

    char canon[512];
    if (!aura_canonicalize_rom_path(romPath, canon, sizeof(canon))) return false;
    const char* unrooted = (canon[0] == '/' && canon[1] != '\0') ? (canon + 1) : canon;

    char cleanUid[9];
    aura_sanitize_uid8(uid8, cleanUid);
    char strippedCode[5];
    aura_sanitize_gamecode4(rawGameCode, strippedCode);
    char rawCode[5];
    aura_raw_prefix4(rawGameCode, rawCode);

    const uint8_t crcRoot = aura_crc8_bytes(canon);
    const uint8_t crcNoRoot = aura_crc8_bytes(unrooted);

    const char* codes[2] = { strippedCode, rawCode };
    const uint8_t crcs[2] = { crcRoot, crcNoRoot };

    size_t count = 0;
    for (int ci = 0; ci < 2 && count < maxPaths; ++ci) {
        for (int ki = 0; ki < 2 && count < maxPaths; ++ki) {
            char candidate[AURA_MAX_SAVE_PATH];
            int n = snprintf(
                candidate,
                sizeof(candidate),
                "/_aura/p/%s/nds/%s_%02x.sav",
                cleanUid,
                codes[ki],
                (unsigned)crcs[ci]);
            if (n <= 0 || (size_t)n >= sizeof(candidate)) continue;
            bool dup = false;
            for (size_t j = 0; j < count; ++j) {
                if (strcmp(outPaths[j], candidate) == 0) {
                    dup = true;
                    break;
                }
            }
            if (!dup) {
                memcpy(outPaths[count], candidate, (size_t)n + 1u);
                ++count;
            }
        }
    }
    *outCount = count;
    return count > 0;
}

typedef enum {
    AURA_BIND_OK_NEW = 0,
    AURA_BIND_OK_MATCH = 1,
    AURA_BIND_COLLISION = 2,
    AURA_BIND_ERROR = 3
} AuraSaveBindResult;

/// @brief Binds or checks a canonical ROM path sidecar (`<saveFsPath>.meta`) so FNV-32 collisions are detected (`P0-10`).
static inline AuraSaveBindResult aura_check_or_bind_ds_save_rom(
    const char* saveFsPath,
    const char* rawRomPath,
    bool writeIfMissing) {

    if (!saveFsPath || saveFsPath[0] == '\0') return AURA_BIND_ERROR;
    char canon[512];
    if (!aura_canonicalize_rom_path(rawRomPath, canon, sizeof(canon))) {
        return AURA_BIND_ERROR;
    }

    char metaPath[320];
    int mn = snprintf(metaPath, sizeof(metaPath), "%s.meta", saveFsPath);
    if (mn <= 0 || (size_t)mn >= sizeof(metaPath)) return AURA_BIND_ERROR;

    const AuraProbeStatus metaProbe = aura_fs_probe_file(metaPath);
    if (metaProbe == AURA_PROBE_ERROR) return AURA_BIND_ERROR;

    if (metaProbe == AURA_PROBE_REGULAR) {
        FILE* f = fopen(metaPath, "rb");
        if (!f) return AURA_BIND_ERROR;
        char stored[sizeof(canon) + 8];
        size_t n = fread(stored, 1, sizeof(stored) - 1, f);
        bool err = ferror(f) != 0 || !feof(f) || memchr(stored, '\0', n) != NULL;
        fclose(f);
        if (err) return AURA_BIND_ERROR;
        stored[n] = '\0';
        while (n > 0 && (stored[n - 1] == '\n' || stored[n - 1] == '\r')) {
            stored[--n] = '\0';
        }
        if (stored[0] == '\0') return AURA_BIND_ERROR;
        return (strcmp(stored, canon) == 0) ? AURA_BIND_OK_MATCH : AURA_BIND_COLLISION;
    }

    const AuraProbeStatus savProbe = aura_fs_probe_file(saveFsPath);
    if (savProbe == AURA_PROBE_ERROR) return AURA_BIND_ERROR;
    if (!writeIfMissing) return AURA_BIND_OK_NEW;

    char line[sizeof(canon) + 4];
    int ln = snprintf(line, sizeof(line), "%s\n", canon);
    if (ln <= 0 || (size_t)ln >= sizeof(line)) return AURA_BIND_ERROR;
    return aura_atomic_write_bytes(metaPath, line, (size_t)ln) ? AURA_BIND_OK_NEW : AURA_BIND_ERROR;
}

/// @brief Shared DS/DSi save path resolver (FNV-32 collision-resistant identity):
///        - Owner profile: outSavePath is set empty ("") so .sav stays beside the ROM.
///        - Secondary profiles: pure-ASCII /_aura/p/<uid8>/nds/<GAMECODE4>_<fnv32_8hex>.sav.
static inline bool aura_resolve_save(
    bool isOwner,
    const char* uid8,
    const char* gameCode4,
    const char* romPath,
    char* outSavePath,
    size_t outSize) {

    if (!outSavePath || outSize == 0) return false;
    char canon[512];
    if (!aura_canonicalize_rom_path(romPath, canon, sizeof(canon))) {
        outSavePath[0] = '\0';
        return false;
    }
    if (isOwner) {
        outSavePath[0] = '\0';
        return true;
    }

    char cleanUid[9];
    aura_sanitize_uid8(uid8, cleanUid);
    char cleanCode[5];
    aura_sanitize_gamecode4(gameCode4, cleanCode);
    uint32_t hash32 = aura_fnv32_path(canon);

    int n = snprintf(
        outSavePath,
        outSize,
        "/_aura/p/%s/nds/%s_%08x.sav",
        cleanUid,
        cleanCode,
        (unsigned)hash32);
    if (n <= 0 || (size_t)n >= outSize) {
        outSavePath[0] = '\0';
        return false;
    }
    return true;
}

/// @brief Resolves effective DS .sav (or slot 1..3 .sav1..3) path for Owner or Secondary profiles.
static inline bool aura_resolve_ds_slot_save_path(
    bool isOwner,
    const char* uid8,
    const char* gameCode4,
    const char* romPath,
    uint8_t saveSlot,
    char* outFullPath,
    size_t outSize) {

    if (!outFullPath || outSize == 0) return false;
    char canon[512];
    if (!aura_canonicalize_rom_path(romPath, canon, sizeof(canon))) {
        outFullPath[0] = '\0';
        return false;
    }

    char ext[8];
    if (saveSlot > 0 && saveSlot <= 3) {
        snprintf(ext, sizeof(ext), ".sav%u", (unsigned)saveSlot);
    } else {
        memcpy(ext, ".sav", 5);
    }

    if (!isOwner) {
        char cleanUid[9];
        aura_sanitize_uid8(uid8, cleanUid);
        char cleanCode[5];
        aura_sanitize_gamecode4(gameCode4, cleanCode);
        uint32_t hash32 = aura_fnv32_path(canon);
        int n = snprintf(
            outFullPath,
            outSize,
            "/_aura/p/%s/nds/%s_%08x%s",
            cleanUid,
            cleanCode,
            (unsigned)hash32,
            ext);
        if (n <= 0 || (size_t)n >= outSize) {
            outFullPath[0] = '\0';
            return false;
        }
        return true;
    }

    const char* lastSlash = strrchr(canon, '/');
    const char* lastDot = strrchr(canon, '.');
    size_t baseLen = strlen(canon);
    if (lastDot && (!lastSlash || lastDot > lastSlash)) {
        baseLen = (size_t)(lastDot - canon);
    }

    size_t extLen = strlen(ext);
    if (baseLen + extLen + 1u > outSize) {
        outFullPath[0] = '\0';
        return false;
    }

    memcpy(outFullPath, canon, baseLen);
    memcpy(outFullPath + baseLen, ext, extLen + 1u);
    return true;
}

/// @brief Returns the actual filesystem .sav path (relative to SD root, without drive prefix)
///        used for backup, restore, copy, and nds-bootstrap SAV_PATH= generation.
static inline bool aura_resolve_effective_ds_sav_path(
    bool isOwner,
    const char* uid8,
    const char* gameCode4,
    const char* romPath,
    char* outFullPath,
    size_t outSize) {

    return aura_resolve_ds_slot_save_path(isOwner, uid8, gameCode4, romPath, 0, outFullPath, outSize);
}

#ifdef __cplusplus
}
#endif
