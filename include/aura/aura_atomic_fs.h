#pragma once

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef __cplusplus
extern "C" {
#endif

static inline bool aura_fs_file_exists(const char* path) {
    if (!path || path[0] == '\0') return false;
    struct stat st;
    memset(&st, 0, sizeof(st));
    return stat(path, &st) == 0 && !S_ISDIR(st.st_mode);
}

static inline void aura_fs_sync_file(FILE* f) {
    if (!f) return;
    fflush(f);
#if !defined(__NDS__) && !defined(__3DS__)
    int fd = fileno(f);
    if (fd >= 0) fsync(fd);
#endif
}

/// @brief Crash-safe file swap: dst -> dst.bak, part -> dst, unlink(dst.bak).
static inline bool aura_atomic_replace_file(const char* partPath, const char* dstPath) {
    if (!partPath || !dstPath || !aura_fs_file_exists(partPath)) return false;

    char bakPath[320];
    int bn = snprintf(bakPath, sizeof(bakPath), "%s.bak", dstPath);
    if (bn <= 0 || (size_t)bn >= sizeof(bakPath)) return false;

    bool hadOrig = aura_fs_file_exists(dstPath);
    if (hadOrig) {
        remove(bakPath);
        if (rename(dstPath, bakPath) != 0) {
            return false;
        }
    }

    if (rename(partPath, dstPath) != 0) {
        if (hadOrig) {
            rename(bakPath, dstPath);
        }
        return false;
    }

    if (hadOrig) {
        remove(bakPath);
    }
    return true;
}

/// @brief Atomically writes a buffer to dstPath via <dstPath>.part and .bak swap.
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
    aura_fs_sync_file(f);
    if (fclose(f) != 0) ok = false;

    if (!ok) {
        remove(partPath);
        return false;
    }
    if (!aura_atomic_replace_file(partPath, dstPath)) {
        remove(partPath);
        return false;
    }
    return true;
}

/// @brief Atomically copies srcPath to dstPath via <dstPath>.part and .bak swap.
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
    for (;;) {
        size_t n = fread(buf, 1, sizeof(buf), in);
        if (n > 0 && fwrite(buf, 1, n, out) != n) {
            ok = false;
            break;
        }
        if (n < sizeof(buf)) {
            if (ferror(in)) ok = false;
            break;
        }
    }
    fclose(in);
    aura_fs_sync_file(out);
    if (fclose(out) != 0) ok = false;

    if (!ok) {
        remove(partPath);
        return false;
    }
    if (!aura_atomic_replace_file(partPath, dstPath)) {
        remove(partPath);
        return false;
    }
    return true;
}

/// @brief Boot-time crash recovery for dstPath: restores dst.bak if dst is missing, cleans stale .bak/.part.
/// @return true if recovery modified or restored a file on disk, false if nothing needed recovery.
static inline bool aura_recover_atomic_file(const char* dstPath) {
    if (!dstPath || dstPath[0] == '\0') return false;

    char bakPath[320];
    char partPath[320];
    int bn = snprintf(bakPath, sizeof(bakPath), "%s.bak", dstPath);
    int pn = snprintf(partPath, sizeof(partPath), "%s.part", dstPath);
    if (bn <= 0 || (size_t)bn >= sizeof(bakPath) || pn <= 0 || (size_t)pn >= sizeof(partPath)) {
        return false;
    }

    bool changed = false;
    if (aura_fs_file_exists(partPath)) {
        remove(partPath);
        changed = true;
    }

    bool dstExists = aura_fs_file_exists(dstPath);
    bool bakExists = aura_fs_file_exists(bakPath);
    if (!dstExists && bakExists) {
        if (rename(bakPath, dstPath) == 0) {
            changed = true;
        }
    } else if (dstExists && bakExists) {
        remove(bakPath);
        changed = true;
    }
    return changed;
}

#ifdef __cplusplus
}
#endif
