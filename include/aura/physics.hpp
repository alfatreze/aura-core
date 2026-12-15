#pragma once

#include <algorithm>
#include <cmath>

namespace aura {

/// @brief 60 fps kinetic drag/flick scroller with rubber-band overscroll and spring snap-back.
class InertialScroller {
public:
    void SetBounds(float minOffset, float maxOffset) {
        _min = minOffset;
        _max = std::max(minOffset, maxOffset);
        _offset = std::clamp(_offset, _min - _maxOverscroll, _max + _maxOverscroll);
    }

    void SetMaxOverscroll(float px) { _maxOverscroll = std::max(0.0f, px); }

    void BeginDrag() {
        _dragging = true;
        _velocity = 0.0f;
    }

    void DragDelta(float deltaPx) {
        if (!_dragging) {
            BeginDrag();
        }
        // Apply progressive rubber-band resistance beyond bounds.
        float resistance = 1.0f;
        if (_offset < _min || _offset > _max) {
            resistance = 0.35f;
        }
        _offset += deltaPx * resistance;
        _offset = std::clamp(_offset, _min - _maxOverscroll, _max + _maxOverscroll);
        _velocity = deltaPx * 0.85f;
    }

    void EndDrag(float flickVelocityPxPerFrame) {
        _dragging = false;
        _velocity = std::clamp(flickVelocityPxPerFrame, -48.0f, 48.0f);
    }

    /// @brief Advances one 60 Hz frame. Returns true while motion remains active.
    bool UpdateFrame() {
        if (_dragging) {
            return false;
        }

        _offset += _velocity;

        // Spring back smoothly when outside bounds.
        if (_offset < _min) {
            float diff = _min - _offset;
            _offset += diff * 0.24f;
            _velocity *= 0.55f;
            if (std::fabs(diff) < 0.25f && std::fabs(_velocity) < 0.1f) {
                _offset = _min;
                _velocity = 0.0f;
            }
            return true;
        }
        if (_offset > _max) {
            float diff = _offset - _max;
            _offset -= diff * 0.24f;
            _velocity *= 0.55f;
            if (std::fabs(diff) < 0.25f && std::fabs(_velocity) < 0.1f) {
                _offset = _max;
                _velocity = 0.0f;
            }
            return true;
        }

        _velocity *= _friction;
        if (std::fabs(_velocity) < 0.08f) {
            _velocity = 0.0f;
            return false;
        }
        return true;
    }

    void JumpTo(float offset) {
        _dragging = false;
        _velocity = 0.0f;
        _offset = std::clamp(offset, _min, _max);
    }

    float Offset() const { return _offset; }
    float Velocity() const { return _velocity; }
    bool IsMoving() const { return !_dragging && (std::fabs(_velocity) >= 0.08f || _offset < _min || _offset > _max); }

private:
    float _offset = 0.0f;
    float _velocity = 0.0f;
    float _min = 0.0f;
    float _max = 0.0f;
    float _maxOverscroll = 36.0f;
    float _friction = 0.92f;
    bool _dragging = false;
};

/// @brief Stereoscopic 3D depth plane offsets driven by the hardware 3D slider and tilt.
struct Parallax3DState {
    float bgShiftX = 0.0f;
    float bgShiftY = 0.0f;
    float petalShiftX = 0.0f;
    float petalShiftY = 0.0f;
    float heroShiftX = 0.0f;
    float heroShiftY = 0.0f;
    float heroStereoPx = 0.0f;
};

/// @brief Computes stereoscopic Z-plane shifts cleanly flattening to 0 in 2D mode.
inline Parallax3DState SolveParallax3D(float sliderDepth01, float tiltXNorm, float tiltYNorm) {
    float d = std::clamp(sliderDepth01, 0.0f, 1.0f);
    float tx = std::clamp(tiltXNorm, -1.0f, 1.0f);
    float ty = std::clamp(tiltYNorm, -1.0f, 1.0f);
    return Parallax3DState{
        tx * d * -4.0f,
        ty * d * -2.0f,
        tx * d * 6.0f,
        ty * d * 3.0f,
        tx * d * 11.0f,
        ty * d * 4.5f,
        d * 7.5f,
    };
}

/// @brief Edge specular reflection coordinates for the top-screen floating glass prism.
struct GlassEdgeHighlight {
    float topRimOffsetPx = 0.0f;
    float sideRimOffsetPx = 0.0f;
    float sheenPhase01 = 0.0f;
    float specularAlpha01 = 0.45f;
};

inline GlassEdgeHighlight SolveGlassEdgeHighlight(float floatTimeSec, float tiltXNorm, float tiltYNorm) {
    float tx = std::clamp(tiltXNorm, -1.0f, 1.0f);
    float ty = std::clamp(tiltYNorm, -1.0f, 1.0f);
    float wave = 0.5f + 0.5f * std::sin(floatTimeSec * 1.65f);
    return GlassEdgeHighlight{
        tx * 14.0f + (wave - 0.5f) * 8.0f,
        ty * 12.0f + (wave - 0.5f) * 6.0f,
        wave,
        std::clamp(0.45f + 0.42f * wave + 0.12f * std::fabs(tx), 0.0f, 1.0f),
    };
}

}  // namespace aura
