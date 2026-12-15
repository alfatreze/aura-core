#pragma once

#include "aura_atomic_fs.h"

#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char uid8[9];
    char romPath[256];
    char gameCode[8];
    char savePath[256];
    char loaderId[32];
    char sessionId[24];
    uint64_t launchedAtUtc;
    bool valid;
} AuraLaunchState;

static inline void aura_launch_copy_clean_str(char* dst, size_t dstSize, const char* src) {
    if (!dst || dstSize == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t w = 0;
    for (size_t i = 0; src[i] != '\0' && w + 1 < dstSize; ++i) {
        char c = src[i];
        if (c == '"' || c == '\\' || (unsigned char)c < 32) continue;
        dst[w++] = c;
    }
    dst[w] = '\0';
}

static inline bool aura_serialize_launch_state_json(
    const AuraLaunchState* st,
    char* outBuf,
    size_t outSize) {

    if (!st || !outBuf || outSize < 128) return false;
    char uid[9], rom[256], code[8], sav[256], ldr[32], sid[24];
    aura_launch_copy_clean_str(uid, sizeof(uid), st->uid8);
    aura_launch_copy_clean_str(rom, sizeof(rom), st->romPath);
    aura_launch_copy_clean_str(code, sizeof(code), st->gameCode);
    aura_launch_copy_clean_str(sav, sizeof(sav), st->savePath);
    aura_launch_copy_clean_str(ldr, sizeof(ldr), st->loaderId);
    aura_launch_copy_clean_str(sid, sizeof(sid), st->sessionId);

    int n = snprintf(
        outBuf,
        outSize,
        "{\n"
        "  \"uid8\": \"%s\",\n"
        "  \"romPath\": \"%s\",\n"
        "  \"gameCode\": \"%s\",\n"
        "  \"savePath\": \"%s\",\n"
        "  \"loaderId\": \"%s\",\n"
        "  \"sessionId\": \"%s\",\n"
        "  \"launchedAtUtc\": %llu\n"
        "}\n",
        uid[0] ? uid : "owner001",
        rom,
        code,
        sav,
        ldr[0] ? ldr : "rasalopa",
        sid,
        (unsigned long long)st->launchedAtUtc);
    return n > 0 && (size_t)n < outSize;
}

static inline void aura_extract_json_str_field(
    const char* json,
    const char* key,
    char* outVal,
    size_t outSize) {

    if (!outVal || outSize == 0) return;
    outVal[0] = '\0';
    if (!json || !key) return;

    char pat[48];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char* k = strstr(json, pat);
    if (!k) return;
    const char* col = strchr(k + strlen(pat), ':');
    if (!col) return;
    const char* q1 = strchr(col, '"');
    if (!q1) return;
    ++q1;
    size_t w = 0;
    while (q1[w] != '\0' && q1[w] != '"' && w + 1 < outSize) {
        outVal[w] = q1[w];
        ++w;
    }
    outVal[w] = '\0';
}

static inline uint64_t aura_extract_json_u64_field(const char* json, const char* key) {
    if (!json || !key) return 0;
    char pat[48];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char* k = strstr(json, pat);
    if (!k) return 0;
    const char* col = strchr(k + strlen(pat), ':');
    if (!col) return 0;
    ++col;
    while (*col == ' ' || *col == '\t') ++col;
    return (uint64_t)strtoull(col, NULL, 10);
}

static inline bool aura_parse_launch_state_json(const char* json, AuraLaunchState* out) {
    if (!json || !out) return false;
    memset(out, 0, sizeof(*out));
    aura_extract_json_str_field(json, "uid8", out->uid8, sizeof(out->uid8));
    aura_extract_json_str_field(json, "romPath", out->romPath, sizeof(out->romPath));
    aura_extract_json_str_field(json, "gameCode", out->gameCode, sizeof(out->gameCode));
    aura_extract_json_str_field(json, "savePath", out->savePath, sizeof(out->savePath));
    aura_extract_json_str_field(json, "loaderId", out->loaderId, sizeof(out->loaderId));
    aura_extract_json_str_field(json, "sessionId", out->sessionId, sizeof(out->sessionId));
    out->launchedAtUtc = aura_extract_json_u64_field(json, "launchedAtUtc");
    out->valid = (out->uid8[0] != '\0' && out->romPath[0] != '\0');
    return out->valid;
}

static inline bool aura_save_launch_state_atomic(const char* path, const AuraLaunchState* st) {
    char buf[1024];
    if (!aura_serialize_launch_state_json(st, buf, sizeof(buf))) return false;
    return aura_atomic_write_bytes(path, buf, strlen(buf));
}

static inline bool aura_peek_launch_state(const char* path, AuraLaunchState* out) {
    if (!path || !out) return false;
    memset(out, 0, sizeof(*out));
    aura_recover_atomic_file(path);

    FILE* f = fopen(path, "rb");
    if (!f) return false;
    char buf[1024];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';

    return aura_parse_launch_state_json(buf, out);
}

static inline bool aura_ack_launch_state(const char* path) {
    if (!path || path[0] == '\0') return false;
    char partPath[320];
    char bakPath[320];
    snprintf(partPath, sizeof(partPath), "%s.part", path);
    snprintf(bakPath, sizeof(bakPath), "%s.bak", path);
    remove(partPath);
    remove(bakPath);
    return remove(path) == 0 || !aura_fs_file_exists(path);
}

static inline bool aura_load_and_consume_launch_state(const char* path, AuraLaunchState* out) {
    if (!aura_peek_launch_state(path, out)) {
        if (path && aura_fs_file_exists(path)) {
            aura_ack_launch_state(path);
        }
        return false;
    }
    aura_ack_launch_state(path);
    return true;
}

/// @brief Extracts playframes=<N> from argv when returning from rasalopa/enhanced Pico-Loader.
static inline bool aura_parse_playframes_arg(int argc, const char* const* argv, uint32_t* outFrames) {
    if (!argv || !outFrames || argc <= 0) return false;
    for (int i = 0; i < argc; ++i) {
        const char* a = argv[i];
        if (!a) continue;
        if (strncmp(a, "playframes=", 11) == 0) {
            const char* num = a + 11;
            if (!isdigit((unsigned char)num[0])) continue;
            unsigned long val = strtoul(num, NULL, 10);
            *outFrames = (uint32_t)val;
            return true;
        }
    }
    return false;
}

#ifdef __cplusplus
}
#endif
