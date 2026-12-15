#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PICO_LOADER_API_VERSION  4
#define PLOAD_ENHANCED_MAGIC     0x31454C50u /* 'PLE1' little-endian */
#define PLOAD_ENHANCED_FLAG_QUICK_RETURN (1u << 0)

#define PLOAD_MIN_ARM9_SIZE      512u
#define PLOAD_MAX_ARM9_SIZE      (256u * 1024u)
#define PLOAD_MAX_ARM7_SIZE      (256u * 1024u)
#define PLOAD_ARM7_VRAM_BASE     0x06000000u
#define PLOAD_MAX_SUPPORTED_API  16u
#define PLOAD_DLDI_MAGIC         0xBF8DA5EDu

#if defined(__NDS__)
typedef void* pload_ptr32_t;
typedef const void* pload_cptr32_t;
#else
typedef uint32_t pload_ptr32_t;
typedef uint32_t pload_cptr32_t;
#endif

typedef enum {
    PLOAD_BOOT_DRIVE_DLDI = 0,
    PLOAD_BOOT_DRIVE_DSI_SD = 1,
    PLOAD_BOOT_DRIVE_AGB_SEMIHOSTING = 2,
    PLOAD_BOOT_DRIVE_MULTIBOOT_FLAG = 1u << 15
} PicoLoaderBootDrive;

typedef struct {
    char romPath[256];
    char savePath[256];
    uint32_t argumentsLength;
    char arguments[256];
} pload_params_t;

typedef struct {
    char launcherPath[256];
} pload_header7_v2_t;

typedef struct {
    pload_cptr32_t cheats;
} pload_header7_v3_t;

typedef struct {
    uint8_t gameLanguage;
    uint8_t reserved[3];
} pload_header7_v4_t;

typedef struct {
    uint32_t magic;         /* Must equal PLOAD_ENHANCED_MAGIC ('PLE1') */
    uint32_t flags;         /* Enhanced loader feature flags */
    uint16_t exitComboKeys; /* NDS KEY_* bitmask for QuickReturn soft-exit */
    uint16_t reserved;
} pload_enhanced_t;

typedef struct {
    pload_ptr32_t entryPoint;      /* 0x000 */
    pload_ptr32_t dldiDriver;      /* 0x004 */
    uint16_t bootDrive;            /* 0x008 */
    uint16_t apiVersion;           /* 0x00A */
    pload_params_t loadParams;     /* 0x00C (772 bytes -> 0x310) */
    pload_header7_v2_t v2;         /* 0x310 (256 bytes -> 0x410) */
    pload_header7_v3_t v3;         /* 0x410 (4 bytes   -> 0x414) */
    pload_header7_v4_t v4;         /* 0x414 (4 bytes   -> 0x418) */
    uint8_t reservedGap[0x480 - 0x418];
    pload_enhanced_t enhanced;     /* 0x480 (12 bytes  -> 0x48C) */
} pload_header7_t;

#ifdef __cplusplus
static_assert(offsetof(pload_header7_t, loadParams) == 0x00C, "pload_header7_t loadParams offset");
static_assert(offsetof(pload_header7_t, v2) == 0x310, "pload_header7_t v2 offset");
static_assert(offsetof(pload_header7_t, v3) == 0x410, "pload_header7_t v3 offset");
static_assert(offsetof(pload_header7_t, v4) == 0x414, "pload_header7_t v4 offset");
static_assert(offsetof(pload_header7_t, enhanced) == 0x480, "pload_header7_t enhanced PLE1 offset");
#else
_Static_assert(offsetof(pload_header7_t, enhanced) == 0x480, "pload_header7_t enhanced PLE1 offset");
#endif

static inline size_t pload_min_header_bytes_for_api(uint16_t apiVersion) {
    if (apiVersion <= 1u) return offsetof(pload_header7_t, v2);
    if (apiVersion == 2u) return offsetof(pload_header7_t, v3);
    if (apiVersion == 3u) return offsetof(pload_header7_t, v4);
    return offsetof(pload_header7_t, enhanced);
}

static inline uint32_t pload_read_le32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline uint16_t pload_read_le16(const uint8_t* p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

/// @brief Safely checks whether the picoLoader7 binary exposes a verified rasalopa PLE1 header block
///        whose entryPoint sits strictly past offset 0x48C without masked wrap-around.
static inline bool pload_has_safe_enhanced_block(const pload_header7_t* hdr) {
    if (!hdr) return false;
    if (hdr->apiVersion < 4u || hdr->apiVersion > PLOAD_MAX_SUPPORTED_API) return false;
    const uint8_t* raw = (const uint8_t*)hdr;
    uint32_t magic = pload_read_le32(raw + offsetof(pload_header7_t, enhanced));
    if (magic != PLOAD_ENHANCED_MAGIC) return false;
    uint32_t ep = pload_read_le32(raw + 0);
    uint32_t minEnd = PLOAD_ARM7_VRAM_BASE + (uint32_t)sizeof(pload_header7_t);
    uint32_t maxEnd = PLOAD_ARM7_VRAM_BASE + PLOAD_MAX_ARM7_SIZE;
    return ep >= minEnd && ep < maxEnd && ((ep & 1u) == 0u);
}

/// @brief Validates complete ARM9 + ARM7 Pico-Loader binaries before blanking video or patching headers.
static inline bool pload_validate_images(
    const void* loader9,
    size_t size9,
    const void* loader7,
    size_t size7,
    bool* outHasSafePle1,
    char* outErr,
    size_t outErrLen) {

    if (outHasSafePle1) *outHasSafePle1 = false;
    if (!loader9 || size9 < PLOAD_MIN_ARM9_SIZE || size9 > PLOAD_MAX_ARM9_SIZE) {
        if (outErr && outErrLen > 0) snprintf(outErr, outErrLen, "Invalid picoLoader9.bin size");
        return false;
    }
    const uint8_t* raw9 = (const uint8_t*)loader9;
    bool hasNonZero9 = false;
    size_t probeLen9 = (size9 < 256u) ? size9 : 256u;
    for (size_t i = 0; i < probeLen9; ++i) {
        if (raw9[i] != 0u) {
            hasNonZero9 = true;
            break;
        }
    }
    if (!hasNonZero9) {
        if (outErr && outErrLen > 0) snprintf(outErr, outErrLen, "Blank picoLoader9.bin payload");
        return false;
    }
    if (!loader7 || size7 < offsetof(pload_header7_t, v2) || size7 > PLOAD_MAX_ARM7_SIZE) {
        if (outErr && outErrLen > 0) snprintf(outErr, outErrLen, "Invalid picoLoader7.bin size");
        return false;
    }

    const uint8_t* raw7 = (const uint8_t*)loader7;
    uint32_t entryPoint = pload_read_le32(raw7 + 0);
    uint16_t apiVer = pload_read_le16(raw7 + 10);
    if (apiVer < 1u || apiVer > PLOAD_MAX_SUPPORTED_API) {
        if (outErr && outErrLen > 0) snprintf(outErr, outErrLen, "Unsupported picoLoader7 apiVersion (%u)", (unsigned)apiVer);
        return false;
    }

    size_t minHdr = pload_min_header_bytes_for_api(apiVer);
    if (size7 < minHdr) {
        if (outErr && outErrLen > 0) snprintf(outErr, outErrLen, "Truncated picoLoader7 header");
        return false;
    }

    if ((entryPoint & 3u) != 0u) {
        if (outErr && outErrLen > 0) snprintf(outErr, outErrLen, "Unaligned picoLoader7 ARM entryPoint");
        return false;
    }

    uint32_t minEp = PLOAD_ARM7_VRAM_BASE + (uint32_t)minHdr;
    uint32_t maxEp = PLOAD_ARM7_VRAM_BASE + (uint32_t)size7 - 4u;
    if (entryPoint < minEp || entryPoint > maxEp) {
        if (outErr && outErrLen > 0) snprintf(outErr, outErrLen, "picoLoader7 entryPoint outside mapped binary");
        return false;
    }

    if (size7 >= sizeof(pload_header7_t) && apiVer >= 4u) {
        uint32_t pleMagic = pload_read_le32(raw7 + offsetof(pload_header7_t, enhanced));
        uint32_t pleMinEp = PLOAD_ARM7_VRAM_BASE + (uint32_t)sizeof(pload_header7_t);
        if (pleMagic == PLOAD_ENHANCED_MAGIC) {
            if (entryPoint < pleMinEp) {
                if (outErr && outErrLen > 0) snprintf(outErr, outErrLen, "picoLoader7 entryPoint overlaps PLE1 block");
                return false;
            }
            if (outHasSafePle1) *outHasSafePle1 = true;
        }
    }
    return true;
}

/// @brief Applies v4.gameLanguage (when apiVersion >= 4) and PLE1 extended flags/combo (only when PLE1
///        magic matches and entryPoint lies safely past offset 0x48C).
static inline bool pload_apply_extended_header(
    pload_header7_t* hdr,
    uint8_t gameLanguage,
    bool setLanguage,
    uint32_t enhancedFlags,
    uint16_t exitComboKeys) {

    if (!hdr || hdr->apiVersion < 1u || hdr->apiVersion > PLOAD_MAX_SUPPORTED_API) return false;
    bool appliedExtended = false;
    if (hdr->apiVersion >= 4u && setLanguage) {
        hdr->v4.gameLanguage = gameLanguage;
        appliedExtended = true;
    }
    if (pload_has_safe_enhanced_block(hdr)) {
        hdr->enhanced.flags = enhancedFlags;
        hdr->enhanced.exitComboKeys = exitComboKeys;
        appliedExtended = true;
    }
    return appliedExtended;
}

/// @brief Validates DLDI driver metadata against ARM9 stub allocation & ARM7 IWRAM capacity together (`P1-07`).
static inline bool pload_validate_dldi_bounds(
    const uint8_t* dldiHeader,
    size_t arm9StubCapacity,
    size_t arm7IwramCapacity,
    size_t* outCopyBytes) {

    if (outCopyBytes) *outCopyBytes = 0;
    if (!dldiHeader) return false;
    if (pload_read_le32(dldiHeader) != PLOAD_DLDI_MAGIC) return false;

    uint8_t driverShift = dldiHeader[0x0D];
    uint8_t allocShift = dldiHeader[0x0F];
    if (driverShift < 10u || driverShift > 15u) return false;  /* 1 KiB .. 32 KiB */
    if (allocShift < driverShift || allocShift > 16u) return false;

    size_t copyBytes = (size_t)1u << driverShift;
    if (copyBytes > arm9StubCapacity || copyBytes > arm7IwramCapacity) {
        return false;
    }
    if (outCopyBytes) *outCopyBytes = copyBytes;
    return true;
}

#ifdef __cplusplus
}
#endif
