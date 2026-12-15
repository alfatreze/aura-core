#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PICO_LOADER_API_VERSION  4
#define PLOAD_ENHANCED_MAGIC     0x31454C50u /* 'PLE1' little-endian */
#define PLOAD_ENHANCED_FLAG_QUICK_RETURN (1u << 0)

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

/// @brief Safely checks whether the picoLoader7 binary exposes a verified rasalopa PLE1 header block
///        whose entryPoint sits strictly past the end of pload_enhanced_t (zero ARM7 code overwrite risk).
static inline bool pload_has_safe_enhanced_block(const pload_header7_t* hdr) {
    if (!hdr) return false;
    if (hdr->enhanced.magic != PLOAD_ENHANCED_MAGIC) return false;
    uintptr_t ep = (uintptr_t)hdr->entryPoint;
    uintptr_t epRel = ep & 0x000FFFFFu;
    uintptr_t minEnd = offsetof(pload_header7_t, enhanced) + sizeof(pload_enhanced_t);
    return ep != 0 && epRel >= minEnd;
}

/// @brief Applies v4.gameLanguage (when apiVersion >= 4) and PLE1 extended flags/combo (only when PLE1
///        magic matches and entryPoint lies safely past offset 0x48C).
static inline bool pload_apply_extended_header(
    pload_header7_t* hdr,
    uint8_t gameLanguage,
    bool setLanguage,
    uint32_t enhancedFlags,
    uint16_t exitComboKeys) {

    if (!hdr) return false;
    bool appliedExtended = false;
    if (hdr->apiVersion >= 4 && setLanguage) {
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

#ifdef __cplusplus
}
#endif
