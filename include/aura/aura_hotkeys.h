#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    AURA_KEY_A      = 1u << 0,
    AURA_KEY_B      = 1u << 1,
    AURA_KEY_SELECT = 1u << 2,
    AURA_KEY_START  = 1u << 3,
    AURA_KEY_RIGHT  = 1u << 4,
    AURA_KEY_LEFT   = 1u << 5,
    AURA_KEY_UP     = 1u << 6,
    AURA_KEY_DOWN   = 1u << 7,
    AURA_KEY_R      = 1u << 8,
    AURA_KEY_L      = 1u << 9,
    AURA_KEY_X      = 1u << 10,
    AURA_KEY_Y      = 1u << 11,
};

#define AURA_KEY_SDK_SOFT_RESET     (AURA_KEY_L | AURA_KEY_R | AURA_KEY_START | AURA_KEY_SELECT)
#define AURA_KEY_SLIPPERSTREE_RTS_A (AURA_KEY_L | AURA_KEY_R | AURA_KEY_DOWN | AURA_KEY_A)
#define AURA_KEY_SLIPPERSTREE_RTS_B (AURA_KEY_L | AURA_KEY_R | AURA_KEY_DOWN | AURA_KEY_B)
#define AURA_DEFAULT_QUICK_RETURN   (AURA_KEY_L | AURA_KEY_R | AURA_KEY_DOWN | AURA_KEY_Y)

static inline int aura_hotkey_popcount(uint16_t mask) {
    int count = 0;
    for (int i = 0; i < 12; ++i) {
        if (mask & (1u << i)) ++count;
    }
    return count;
}

/// @brief Validates non-colliding QuickReturn, IGM, and RTS hotkeys across Pico-Loader forks.
static inline bool aura_validate_hotkey_set(
    uint16_t quickReturnMask,
    uint16_t igmMask,
    uint16_t rtsMask,
    char* outErr,
    size_t errLen) {

    const uint16_t validMask = 0x0FFFu;
    if ((quickReturnMask & ~validMask) || (igmMask & ~validMask) || (rtsMask & ~validMask)) {
        if (outErr && errLen > 0) snprintf(outErr, errLen, "Hotkey bitmask uses unsupported key bits");
        return false;
    }

    if ((quickReturnMask && aura_hotkey_popcount(quickReturnMask) < 2) ||
        (igmMask && aura_hotkey_popcount(igmMask) < 2) ||
        (rtsMask && aura_hotkey_popcount(rtsMask) < 2)) {
        if (outErr && errLen > 0) snprintf(outErr, errLen, "Hotkeys require at least 2 simultaneous buttons");
        return false;
    }

    if (quickReturnMask == AURA_KEY_SDK_SOFT_RESET ||
        igmMask == AURA_KEY_SDK_SOFT_RESET ||
        rtsMask == AURA_KEY_SDK_SOFT_RESET) {
        if (outErr && errLen > 0) snprintf(outErr, errLen, "Combo collides with SDK Soft Reset (L+R+START+SELECT)");
        return false;
    }

    if ((quickReturnMask && igmMask && quickReturnMask == igmMask) ||
        (quickReturnMask && rtsMask && quickReturnMask == rtsMask) ||
        (igmMask && rtsMask && igmMask == rtsMask)) {
        if (outErr && errLen > 0) snprintf(outErr, errLen, "Duplicate hotkey combo across QuickReturn / IGM / RTS");
        return false;
    }

    if (quickReturnMask == AURA_KEY_SLIPPERSTREE_RTS_A ||
        quickReturnMask == AURA_KEY_SLIPPERSTREE_RTS_B ||
        igmMask == AURA_KEY_SLIPPERSTREE_RTS_A ||
        igmMask == AURA_KEY_SLIPPERSTREE_RTS_B) {
        if (outErr && errLen > 0) snprintf(outErr, errLen, "Combo conflicts with slipperstree RTS (L+R+Down+A/B)");
        return false;
    }

    if (outErr && errLen > 0) outErr[0] = '\0';
    return true;
}

#ifdef __cplusplus
}
#endif
