#pragma once

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#if !defined(__NDS__) && !defined(__3DS__)
#include <fcntl.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef bool (*aura_fs_validator_fn)(const char* path, void* ctx);

typedef enum {
    AURA_RECOVER_CLEAN = 0,
    AURA_RECOVER_RESTORED_BAK = 1,
    AURA_RECOVER_PROMOTED_PART = 2,
    AURA_RECOVER_BLOCKED_CORRUPT = 3
} AuraAtomicRecoverStatus;

typedef struct {
    const void* data;
    size_t len;
} AuraByteSpan;

typedef struct {
    uint64_t fnv64;
    uint64_t size;
} AuraHashExpect;

static inline bool aura_fs_file_exists(const char* path) {
    if (!path || path[0] == '\0') return false;
    struct stat st;
    memset(&st, 0, sizeof(st));
    return stat(path, &st) == 0 && !S_ISDIR(st.st_mode);
}

static inline bool aura_fs_sync_file(FILE* f) {
    if (!f) return false;
    if (fflush(f) != 0) return false;
#if !defined(__NDS__) && !defined(__3DS__)
    int fd = fileno(f);
    if (fd >= 0 && fsync(fd) != 0) {
        if (errno != EINVAL && errno != EROFS && errno != ENOTSUP) {
            return false;
        }
    }
#endif
    return true;
}

static inline void aura_fs_sync_parent_dir(const char* path) {
#if !defined(__NDS__) && !defined(__3DS__)
    if (!path || path[0] == '\0') return;
    const char* slash = strrchr(path, '/');
    char dirBuf[320];
    if (!slash) {
        snprintf(dirBuf, sizeof(dirBuf), ".");
    } else if (slash == path) {
        snprintf(dirBuf, sizeof(dirBuf), "/");
    } else {
        size_t len = (size_t)(slash - path);
        if (len >= sizeof(dirBuf)) return;
        memcpy(dirBuf, path, len);
        dirBuf[len] = '\0';
    }
    int dfd = open(dirBuf, O_RDONLY);
    if (dfd >= 0) {
        (void)fsync(dfd);
        close(dfd);
    }
#else
    (void)path;
#endif
}

static inline bool aura_validate_nonempty_file(const char* path, void* ctx) {
    (void)ctx;
    if (!path || path[0] == '\0') return false;
    struct stat st;
    memset(&st, 0, sizeof(st));
    if (stat(path, &st) != 0 || S_ISDIR(st.st_mode) || st.st_size <= 0) {
        return false;
    }
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    unsigned char b = 0;
    bool ok = fread(&b, 1, 1, f) == 1;
    fclose(f);
    return ok;
}

static inline bool aura_validate_json_object_file(const char* path, void* ctx) {
    (void)ctx;
    if (!path || path[0] == '\0') return false;
    struct stat st;
    memset(&st, 0, sizeof(st));
    if (stat(path, &st) != 0 || S_ISDIR(st.st_mode) || st.st_size < 2 || st.st_size > (2 * 1024 * 1024)) {
        return false;
    }

    FILE* f = fopen(path, "rb");
    if (!f) return false;

    bool started = false;
    bool closedRoot = false;
    bool inString = false;
    bool escaped = false;
    int depth = 0;
    bool valid = true;

    unsigned char buf[1024];
    for (;;) {
        size_t n = fread(buf, 1, sizeof(buf), f);
        for (size_t i = 0; i < n && valid; ++i) {
            unsigned char c = buf[i];
            if (!started) {
                if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
                if (c != '{') {
                    valid = false;
                    break;
                }
                started = true;
                depth = 1;
                continue;
            }
            if (closedRoot) {
                if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
                valid = false;
                break;
            }
            if (inString) {
                if (escaped) {
                    escaped = false;
                } else if (c == '\\') {
                    escaped = true;
                } else if (c == '"') {
                    inString = false;
                }
                continue;
            }
            if (c == '"') {
                inString = true;
            } else if (c == '{') {
                ++depth;
            } else if (c == '}') {
                --depth;
                if (depth < 0) {
                    valid = false;
                    break;
                }
                if (depth == 0) {
                    closedRoot = true;
                }
            }
        }
        if (!valid || n < sizeof(buf)) {
            if (ferror(f)) valid = false;
            break;
        }
    }
    fclose(f);
    return valid && started && closedRoot && !inString && !escaped && depth == 0;
}

static inline bool aura_validate_exact_bytes(const char* path, void* ctx) {
    const AuraByteSpan* expected = (const AuraByteSpan*)ctx;
    if (!path || !expected || (!expected->data && expected->len > 0)) return false;

    struct stat st;
    memset(&st, 0, sizeof(st));
    if (stat(path, &st) != 0 || S_ISDIR(st.st_mode) || (uint64_t)st.st_size != (uint64_t)expected->len) {
        return false;
    }

    FILE* f = fopen(path, "rb");
    if (!f) return false;

    const unsigned char* expBytes = (const unsigned char*)expected->data;
    unsigned char buf[1024];
    size_t offset = 0;
    bool ok = true;
    while (offset < expected->len) {
        size_t want = expected->len - offset;
        if (want > sizeof(buf)) want = sizeof(buf);
        size_t got = fread(buf, 1, want, f);
        if (got != want || memcmp(buf, expBytes + offset, got) != 0) {
            ok = false;
            break;
        }
        offset += got;
    }
    if (ok) {
        unsigned char extra = 0;
        if (fread(&extra, 1, 1, f) != 0 || ferror(f)) {
            ok = false;
        }
    }
    fclose(f);
    return ok && offset == expected->len;
}

static inline uint64_t aura_fnv64_step(uint64_t h, const void* data, size_t len) {
    const unsigned char* p = (const unsigned char*)data;
    for (size_t i = 0; i < len; ++i) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static inline bool aura_validate_fnv64_size(const char* path, void* ctx) {
    const AuraHashExpect* expected = (const AuraHashExpect*)ctx;
    if (!path || !expected) return false;

    struct stat st;
    memset(&st, 0, sizeof(st));
    if (stat(path, &st) != 0 || S_ISDIR(st.st_mode) || (uint64_t)st.st_size != expected->size) {
        return false;
    }

    FILE* f = fopen(path, "rb");
    if (!f) return false;

    uint64_t h = 14695981039346656037ULL;
    uint64_t total = 0;
    unsigned char buf[4096];
    bool ok = true;
    for (;;) {
        size_t n = fread(buf, 1, sizeof(buf), f);
        if (n > 0) {
            h = aura_fnv64_step(h, buf, n);
            total += (uint64_t)n;
        }
        if (n < sizeof(buf)) {
            if (ferror(f)) ok = false;
            break;
        }
    }
    fclose(f);
    return ok && total == expected->size && h == expected->fnv64;
}

/// @brief Validated crash-safe replacement: verifies staging -> swaps dst to .bak -> commits part -> reopens & validates dst -> deletes .bak.
static inline bool aura_atomic_replace_file_validated(
    const char* partPath,
    const char* dstPath,
    aura_fs_validator_fn validator,
    void* ctx) {
    if (!partPath || !dstPath || !aura_fs_file_exists(partPath)) return false;

    if (validator && !validator(partPath, ctx)) {
        return false;
    }

    char bakPath[320];
    int bn = snprintf(bakPath, sizeof(bakPath), "%s.bak", dstPath);
    if (bn <= 0 || (size_t)bn >= sizeof(bakPath)) return false;

    bool dstExists = aura_fs_file_exists(dstPath);
    bool bakExists = aura_fs_file_exists(bakPath);
    bool createdOrKeptBak = false;

    if (dstExists) {
        if (bakExists && validator && !validator(dstPath, ctx) && validator(bakPath, ctx)) {
            // Preserve valid .bak rather than clobbering it with an already-corrupt dst.
            if (remove(dstPath) != 0) {
                return false;
            }
            createdOrKeptBak = true;
        } else {
            if (bakExists && remove(bakPath) != 0) {
                return false;
            }
            if (rename(dstPath, bakPath) != 0) {
                return false;
            }
            createdOrKeptBak = true;
        }
    } else if (bakExists) {
        if (!validator || validator(bakPath, ctx)) {
            createdOrKeptBak = true;
        } else {
            remove(bakPath);
        }
    }

    if (rename(partPath, dstPath) != 0) {
        if (createdOrKeptBak && !aura_fs_file_exists(dstPath) && aura_fs_file_exists(bakPath)) {
            rename(bakPath, dstPath);
        }
        return false;
    }

    bool verified = validator ? validator(dstPath, ctx) : aura_fs_file_exists(dstPath);
    if (!verified) {
        remove(dstPath);
        if (createdOrKeptBak && aura_fs_file_exists(bakPath)) {
            rename(bakPath, dstPath);
        }
        return false;
    }

    if (createdOrKeptBak && aura_fs_file_exists(bakPath)) {
        remove(bakPath);
    }
    aura_fs_sync_parent_dir(dstPath);
    return true;
}

/// @brief Backwards-compatible atomic file swap.
static inline bool aura_atomic_replace_file(const char* partPath, const char* dstPath) {
    return aura_atomic_replace_file_validated(partPath, dstPath, NULL, NULL);
}

/// @brief Atomically writes a buffer to dstPath via <dstPath>.part, sync+close check, and reopened exact-byte validation.
static inline bool aura_atomic_write_bytes(const char* dstPath, const void* data, size_t len) {
    if (!dstPath || (!data && len > 0)) return false;

    char partPath[320];
    int pn = snprintf(partPath, sizeof(partPath), "%s.part", dstPath);
    if (pn <= 0 || (size_t)pn >= sizeof(partPath)) return false;

    FILE* f = fopen(partPath, "wb");
    if (!f) return false;

    bool ok = true;
    if (len > 0 && fwrite(data, 1, len, f) != len) {
        ok = false;
    }
    if (ok && !aura_fs_sync_file(f)) {
        ok = false;
    }
    if (fclose(f) != 0) {
        ok = false;
    }

    if (!ok) {
        remove(partPath);
        return false;
    }
    aura_fs_sync_parent_dir(partPath);

    AuraByteSpan span;
    span.data = data;
    span.len = len;
    if (!aura_atomic_replace_file_validated(partPath, dstPath, aura_validate_exact_bytes, &span)) {
        remove(partPath);
        return false;
    }
    return true;
}

/// @brief Atomically copies srcPath to dstPath with FNV-1a + size verification on reopened destination.
static inline bool aura_atomic_copy_file(const char* srcPath, const char* dstPath) {
    if (!srcPath || !dstPath) return false;

    char partPath[320];
    int pn = snprintf(partPath, sizeof(partPath), "%s.part", dstPath);
    if (pn <= 0 || (size_t)pn >= sizeof(partPath)) return false;

    FILE* in = fopen(srcPath, "rb");
    if (!in) return false;

    FILE* out = fopen(partPath, "wb");
    if (!out) {
        fclose(in);
        return false;
    }

    unsigned char buf[8192];
    bool ok = true;
    uint64_t fnv = 14695981039346656037ULL;
    uint64_t totalBytes = 0;
    for (;;) {
        size_t n = fread(buf, 1, sizeof(buf), in);
        if (n > 0) {
            fnv = aura_fnv64_step(fnv, buf, n);
            totalBytes += (uint64_t)n;
            if (fwrite(buf, 1, n, out) != n) {
                ok = false;
                break;
            }
        }
        if (n < sizeof(buf)) {
            if (ferror(in)) ok = false;
            break;
        }
    }
    fclose(in);
    if (ok && !aura_fs_sync_file(out)) {
        ok = false;
    }
    if (fclose(out) != 0) {
        ok = false;
    }

    if (!ok) {
        remove(partPath);
        return false;
    }
    aura_fs_sync_parent_dir(partPath);

    AuraHashExpect expectHash;
    expectHash.fnv64 = fnv;
    expectHash.size = totalBytes;
    if (!aura_atomic_replace_file_validated(partPath, dstPath, aura_validate_fnv64_size, &expectHash)) {
        remove(partPath);
        return false;
    }
    return true;
}

/// @brief Boot-time crash recovery selecting a validated generation instead of trusting file existence.
static inline AuraAtomicRecoverStatus aura_recover_atomic_file_validated(
    const char* dstPath,
    aura_fs_validator_fn validator,
    void* ctx) {
    if (!dstPath || dstPath[0] == '\0') return AURA_RECOVER_CLEAN;

    char bakPath[320];
    char partPath[320];
    int bn = snprintf(bakPath, sizeof(bakPath), "%s.bak", dstPath);
    int pn = snprintf(partPath, sizeof(partPath), "%s.part", dstPath);
    if (bn <= 0 || (size_t)bn >= sizeof(bakPath) || pn <= 0 || (size_t)pn >= sizeof(partPath)) {
        return AURA_RECOVER_CLEAN;
    }

    bool dstExists = aura_fs_file_exists(dstPath);
    bool bakExists = aura_fs_file_exists(bakPath);
    bool partExists = aura_fs_file_exists(partPath);

    aura_fs_validator_fn genCheck = validator ? validator : aura_validate_nonempty_file;
    bool dstValid = dstExists && genCheck(dstPath, ctx);
    bool bakValid = bakExists && genCheck(bakPath, ctx);
    bool partValid = partExists && (validator != NULL && validator(partPath, ctx));

    if (dstValid) {
        if (bakExists) remove(bakPath);
        if (partExists) remove(partPath);
        return AURA_RECOVER_CLEAN;
    }

    if (bakValid) {
        if (dstExists && remove(dstPath) != 0) {
            return AURA_RECOVER_BLOCKED_CORRUPT;
        }
        if (rename(bakPath, dstPath) != 0) {
            return AURA_RECOVER_BLOCKED_CORRUPT;
        }
        if (partExists) remove(partPath);
        aura_fs_sync_parent_dir(dstPath);
        return AURA_RECOVER_RESTORED_BAK;
    }

    if (partValid) {
        if (dstExists && remove(dstPath) != 0) {
            return AURA_RECOVER_BLOCKED_CORRUPT;
        }
        if (rename(partPath, dstPath) != 0) {
            return AURA_RECOVER_BLOCKED_CORRUPT;
        }
        if (bakExists) remove(bakPath);
        aura_fs_sync_parent_dir(dstPath);
        return AURA_RECOVER_PROMOTED_PART;
    }

    if (dstExists || bakExists || partExists) {
        // Every generation is corrupt/unvalidated — block cleanly without deleting evidence!
        return AURA_RECOVER_BLOCKED_CORRUPT;
    }

    return AURA_RECOVER_CLEAN;
}

/// @brief Legacy boolean wrapper for boot recovery; restores non-empty .bak if dst is missing or zero-byte/corrupt.
static inline bool aura_recover_atomic_file(const char* dstPath) {
    char bakPath[320];
    char partPath[320];
    bool hadBakOrPart = false;
    if (dstPath && snprintf(bakPath, sizeof(bakPath), "%s.bak", dstPath) > 0 && aura_fs_file_exists(bakPath)) {
        hadBakOrPart = true;
    }
    if (dstPath && snprintf(partPath, sizeof(partPath), "%s.part", dstPath) > 0 && aura_fs_file_exists(partPath)) {
        hadBakOrPart = true;
    }
    AuraAtomicRecoverStatus st = aura_recover_atomic_file_validated(dstPath, NULL, NULL);
    if (st == AURA_RECOVER_RESTORED_BAK || st == AURA_RECOVER_PROMOTED_PART) {
        return true;
    }
    return (st == AURA_RECOVER_CLEAN && hadBakOrPart);
}

#ifdef __cplusplus
}
#endif
