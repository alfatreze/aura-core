#pragma once

#include "color.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace aura {

enum class GiftBeat : uint8_t {
    Idle = 0,
    Charging = 1,
    Burst = 2,
    Reveal = 3,
    Done = 4,
};

struct GiftParticleSpec {
    float vx = 0.0f;
    float vy = 0.0f;
    float spinDeg = 0.0f;
    Rgb8 color;
};

struct GiftFrameState {
    GiftBeat beat = GiftBeat::Idle;
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    float shakeDeg = 0.0f;
    float glowRadius01 = 0.0f;
    float shockwaveScale = 0.0f;
    float shockwaveAlpha01 = 0.0f;
    float revealScale = 0.0f;
    bool revealVisible = false;
};

/// @brief Deterministic 4-beat celebration sequencer shared between DS (GX) and 3DS (citro3d).
class GiftUnwrapSequence {
public:
    static constexpr float kChargeDurationSec = 0.42f;
    static constexpr float kBurstDurationSec = 0.28f;
    static constexpr float kRevealDurationSec = 0.62f;

    void Reset() {
        _beat = GiftBeat::Idle;
        _elapsedInBeat = 0.0f;
    }

    void Start() {
        _beat = GiftBeat::Charging;
        _elapsedInBeat = 0.0f;
    }

    GiftBeat Beat() const { return _beat; }

    void Advance(float dtSec) {
        if (dtSec <= 0.0f || _beat == GiftBeat::Idle || _beat == GiftBeat::Done) {
            return;
        }
        _elapsedInBeat += dtSec;
        while (true) {
            if (_beat == GiftBeat::Charging && _elapsedInBeat >= kChargeDurationSec) {
                _elapsedInBeat -= kChargeDurationSec;
                _beat = GiftBeat::Burst;
            } else if (_beat == GiftBeat::Burst && _elapsedInBeat >= kBurstDurationSec) {
                _elapsedInBeat -= kBurstDurationSec;
                _beat = GiftBeat::Reveal;
            } else if (_beat == GiftBeat::Reveal && _elapsedInBeat >= kRevealDurationSec) {
                _elapsedInBeat = 0.0f;
                _beat = GiftBeat::Done;
                break;
            } else {
                break;
            }
        }
    }

    GiftFrameState Evaluate() const {
        GiftFrameState st;
        st.beat = _beat;

        switch (_beat) {
            case GiftBeat::Idle:
                return st;
            case GiftBeat::Charging: {
                float t = std::clamp(_elapsedInBeat / kChargeDurationSec, 0.0f, 1.0f);
                st.scaleX = 1.0f + 0.12f * std::sin(t * 9.4247f);
                st.scaleY = 1.0f - 0.10f * std::sin(t * 9.4247f);
                st.shakeDeg = 7.5f * std::sin(t * 18.8495f);
                st.glowRadius01 = 0.35f + 0.45f * t;
                return st;
            }
            case GiftBeat::Burst: {
                float t = std::clamp(_elapsedInBeat / kBurstDurationSec, 0.0f, 1.0f);
                st.glowRadius01 = 1.0f;
                st.shockwaveScale = 0.25f + t * 1.45f;
                st.shockwaveAlpha01 = 1.0f - 0.35f * t;
                st.revealVisible = t > 0.45f;
                st.revealScale = st.revealVisible ? 0.35f : 0.0f;
                return st;
            }
            case GiftBeat::Reveal: {
                float t = std::clamp(_elapsedInBeat / kRevealDurationSec, 0.0f, 1.0f);
                // Elastic overshoot curve settling smoothly onto 1.0.
                float inv = 1.0f - t;
                float elastic = 1.0f - std::pow(inv, 2.4f) * std::cos(t * 8.2f);
                st.glowRadius01 = 1.0f - 0.55f * t;
                st.shockwaveScale = 1.7f + t * 1.1f;
                st.shockwaveAlpha01 = std::max(0.0f, 0.65f * (1.0f - t));
                st.revealVisible = true;
                st.revealScale = std::max(0.25f, elastic);
                return st;
            }
            case GiftBeat::Done:
            default:
                st.glowRadius01 = 0.42f;
                st.revealVisible = true;
                st.revealScale = 1.0f;
                return st;
        }
    }

    /// @brief Deterministic 18-particle burst pattern scaled for cover accent + Sakura hues.
    static std::array<GiftParticleSpec, 18> BurstParticles(Rgb8 coverAccent) {
        static const Rgb8 kFestiveColors[5] = {
            Rgb8(255, 142, 184),
            Rgb8(108, 184, 255),
            Rgb8(110, 227, 174),
            Rgb8(255, 197, 107),
            Rgb8(184, 146, 255),
        };
        std::array<GiftParticleSpec, 18> out{};
        constexpr float kTwoPi = 6.283185307f;
        for (size_t i = 0; i < out.size(); ++i) {
            float angle = (kTwoPi * static_cast<float>(i)) / static_cast<float>(out.size());
            float speed = (i % 3 == 0) ? 72.0f : ((i % 3 == 1) ? 54.0f : 63.0f);
            out[i].vx = std::cos(angle) * speed;
            out[i].vy = std::sin(angle) * speed;
            out[i].spinDeg = (i % 2 == 0 ? 1.0f : -1.0f) * (35.0f + static_cast<float>((i * 19) % 120));
            out[i].color = (i % 4 == 0) ? coverAccent : kFestiveColors[i % 5];
        }
        return out;
    }

private:
    GiftBeat _beat = GiftBeat::Idle;
    float _elapsedInBeat = 0.0f;
};

}  // namespace aura
