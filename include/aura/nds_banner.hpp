#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace aura {

struct NdsAnimStep {
    uint8_t bitmapIdx = 0;
    uint8_t paletteIdx = 0;
    uint8_t durationTicks = 1;
    bool hFlip = false;
    bool vFlip = false;
};

struct NdsBannerAnim {
    static constexpr size_t kIconWidth = 32;
    static constexpr size_t kIconHeight = 32;
    static constexpr size_t kMaxFrames = 8;
    static constexpr size_t kMaxSteps = 64;

    bool valid = false;
    bool animated = false;
    uint8_t frameCount = 0;  // 1..8 unique baked RGBA565 frames stored in frames[]
    uint8_t stepCount = 0;   // Animation steps if animated
    std::array<std::array<uint16_t, 32 * 32>, 8> frames{};
    std::array<uint8_t, 64> stepFrameIdx{};
    std::array<uint8_t, 64> stepDurations{};

    /// @brief Selects which pre-rendered frame index [0..frameCount-1] should display at 60Hz tick.
    uint8_t FrameIndexAtTick(uint32_t tick60Hz) const {
        if (!animated || stepCount == 0 || frameCount == 0) return 0;
        uint32_t totalDur = 0;
        for (uint8_t i = 0; i < stepCount; ++i) {
            totalDur += (stepDurations[i] == 0) ? 1u : static_cast<uint32_t>(stepDurations[i]);
        }
        if (totalDur == 0) return 0;
        uint32_t pos = tick60Hz % totalDur;
        uint32_t accum = 0;
        for (uint8_t i = 0; i < stepCount; ++i) {
            uint32_t dur = (stepDurations[i] == 0) ? 1u : static_cast<uint32_t>(stepDurations[i]);
            accum += dur;
            if (pos < accum) {
                return stepFrameIdx[i] < frameCount ? stepFrameIdx[i] : 0;
            }
        }
        return 0;
    }
};

inline uint16_t NdsBannerCrc16(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= static_cast<uint16_t>(data[i]);
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 1u) ? static_cast<uint16_t>((crc >> 1) ^ 0xA001u) : static_cast<uint16_t>(crc >> 1);
        }
    }
    return crc;
}

inline uint16_t Rgb555ToRgb565(uint16_t bgr555) {
    uint16_t r = bgr555 & 0x1Fu;
    uint16_t g = (bgr555 >> 5) & 0x1Fu;
    uint16_t b = (bgr555 >> 10) & 0x1Fu;
    return static_cast<uint16_t>((r << 11) | (g << 6) | b);
}

inline void Decode4bppTiles32(
    const uint8_t* tiles512,
    const uint8_t* pal32,
    bool hFlip,
    bool vFlip,
    uint16_t backdropRgb565,
    std::array<uint16_t, 32 * 32>& outRgb565) {

    uint16_t pal[16]{};
    for (int i = 0; i < 16; ++i) {
        uint16_t raw = static_cast<uint16_t>(pal32[i * 2] | (pal32[i * 2 + 1] << 8));
        pal[i] = (i == 0) ? backdropRgb565 : Rgb555ToRgb565(raw);
    }

    for (int ty = 0; ty < 4; ++ty) {
        for (int tx = 0; tx < 4; ++tx) {
            const uint8_t* tile = tiles512 + (ty * 4 + tx) * 32;
            for (int py = 0; py < 8; ++py) {
                for (int px = 0; px < 8; px += 2) {
                    uint8_t byte = tile[py * 4 + (px / 2)];
                    uint8_t idx0 = byte & 0x0Fu;
                    uint8_t idx1 = (byte >> 4) & 0x0Fu;

                    int sx0 = tx * 8 + px;
                    int sx1 = sx0 + 1;
                    int sy = ty * 8 + py;

                    int dx0 = hFlip ? (31 - sx0) : sx0;
                    int dx1 = hFlip ? (31 - sx1) : sx1;
                    int dy = vFlip ? (31 - sy) : sy;

                    outRgb565[static_cast<size_t>(dy * 32 + dx0)] = pal[idx0];
                    outRgb565[static_cast<size_t>(dy * 32 + dx1)] = pal[idx1];
                }
            }
        }
    }
}

/// @brief Decodes static (v0x0001..v0x0003) and DSi animated (v0x0103) 32x32 banner icons into RGB565 frames.
inline bool DecodeNdsBanner32(
    const uint8_t* bannerBytes,
    size_t len,
    NdsBannerAnim& outAnim,
    uint16_t backdropRgb565 = 0x1084u) {

    outAnim = NdsBannerAnim{};
    if (!bannerBytes || len < 0x0240) return false;

    uint16_t version = static_cast<uint16_t>(bannerBytes[0] | (bannerBytes[1] << 8));
    if (version == 0) return false;

    Decode4bppTiles32(bannerBytes + 0x0020, bannerBytes + 0x0220, false, false, backdropRgb565, outAnim.frames[0]);
    outAnim.valid = true;
    outAnim.frameCount = 1;

    if (version >= 0x0103 && len >= 0x23C0) {
        uint16_t expectedAnimCrc = static_cast<uint16_t>(bannerBytes[0x0008] | (bannerBytes[0x0009] << 8));
        uint16_t actualAnimCrc = NdsBannerCrc16(bannerBytes + 0x1240, 0x1180);
        if (expectedAnimCrc == actualAnimCrc) {
            struct SlotKey {
                uint8_t bmp; uint8_t pal; bool h; bool v;
            };
            SlotKey baked[8]{};
            uint8_t bakedCount = 0;

            const uint8_t* seqPtr = bannerBytes + 0x2340;
            for (size_t s = 0; s < 64; ++s) {
                uint16_t tok = static_cast<uint16_t>(seqPtr[s * 2] | (seqPtr[s * 2 + 1] << 8));
                if (tok == 0) break;
                uint8_t dur = static_cast<uint8_t>(tok & 0xFFu);
                if (dur == 0) break;  // Control token
                uint8_t bmpIdx = static_cast<uint8_t>((tok >> 8) & 0x07u);
                uint8_t palIdx = static_cast<uint8_t>((tok >> 11) & 0x07u);
                bool hFlip = (tok & (1u << 14)) != 0;
                bool vFlip = (tok & (1u << 15)) != 0;

                uint8_t foundSlot = 0xFF;
                for (uint8_t k = 0; k < bakedCount; ++k) {
                    if (baked[k].bmp == bmpIdx && baked[k].pal == palIdx &&
                        baked[k].h == hFlip && baked[k].v == vFlip) {
                        foundSlot = k;
                        break;
                    }
                }
                if (foundSlot == 0xFF) {
                    if (bakedCount >= 8) {
                        foundSlot = 0;
                    } else {
                        foundSlot = bakedCount++;
                        baked[foundSlot] = SlotKey{bmpIdx, palIdx, hFlip, vFlip};
                        Decode4bppTiles32(
                            bannerBytes + 0x1240 + static_cast<size_t>(bmpIdx) * 512,
                            bannerBytes + 0x2240 + static_cast<size_t>(palIdx) * 32,
                            hFlip,
                            vFlip,
                            backdropRgb565,
                            outAnim.frames[foundSlot]);
                    }
                }
                outAnim.stepFrameIdx[outAnim.stepCount] = foundSlot;
                outAnim.stepDurations[outAnim.stepCount] = dur;
                ++outAnim.stepCount;
            }
            if (outAnim.stepCount > 1 && bakedCount >= 1) {
                outAnim.frameCount = bakedCount;
                outAnim.animated = true;
            }
        }
    }
    return true;
}

}  // namespace aura
