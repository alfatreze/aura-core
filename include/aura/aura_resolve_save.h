#pragma once

#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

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

/// @brief Deterministic CRC-8 (SMBUS poly 0x07) over normalized ROM path bytes.
static inline uint8_t aura_crc8_path(const char* rawPath) {
    const char* p = aura_strip_drive_prefix(rawPath);
    uint8_t crc = 0x00u;
    for (; *p != '\0'; ++p) {
        uint8_t ch = (uint8_t)((*p == '\\') ? '/' : *p);
        crc ^= ch;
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

static inline void aura_sanitize_gamecode4(const char* rawCode, char outCode[5]) {
    size_t w = 0;
    if (rawCode) {
        for (size_t i = 0; rawCode[i] != '\0' && w < 4; ++i) {
            unsigned char c = (unsigned char)rawCode[i];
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

/// @brief Shared DS/DSi save path resolver:
///        - Owner profile: outSavePath is set empty ("") so .sav stays beside the ROM.
///        - Secondary profiles: pure-ASCII /_aura/p/<uid8>/nds/<GAMECODE4>_<crc8>.sav.
static inline bool aura_resolve_save(
    bool isOwner,
    const char* uid8,
    const char* gameCode4,
    const char* romPath,
    char* outSavePath,
    size_t outSize) {

    if (!outSavePath || outSize == 0) return false;
    if (isOwner) {
        outSavePath[0] = '\0';
        return true;
    }

    char cleanUid[9];
    aura_sanitize_uid8(uid8, cleanUid);
    char cleanCode[5];
    aura_sanitize_gamecode4(gameCode4, cleanCode);
    uint8_t hash8 = aura_crc8_path(romPath);

    int n = snprintf(
        outSavePath,
        outSize,
        "/_aura/p/%s/nds/%s_%02x.sav",
        cleanUid,
        cleanCode,
        (unsigned)hash8);
    return n > 0 && (size_t)n < outSize;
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

    if (!outFullPath || outSize == 0) return false;
    if (!isOwner) {
        return aura_resolve_save(false, uid8, gameCode4, romPath, outFullPath, outSize);
    }

    const char* stripped = aura_strip_drive_prefix(romPath);
    if (!stripped || stripped[0] == '\0') {
        outFullPath[0] = '\0';
        return false;
    }

    const char* lastSlash = strrchr(stripped, '/');
    const char* lastDot = strrchr(stripped, '.');
    size_t baseLen = strlen(stripped);
    if (lastDot && (!lastSlash || lastDot > lastSlash)) {
        baseLen = (size_t)(lastDot - stripped);
    }

    bool needSlash = (stripped[0] != '/');
    size_t needed = (needSlash ? 1u : 0u) + baseLen + 4u + 1u;
    if (needed > outSize) return false;

    size_t w = 0;
    if (needSlash) outFullPath[w++] = '/';
    memcpy(outFullPath + w, stripped, baseLen);
    w += baseLen;
    memcpy(outFullPath + w, ".sav", 5);
    return true;
}

#ifdef __cplusplus
}
#endif
