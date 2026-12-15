<div align="center">

# Aura Core

**Shared portable C++20 design tokens, contrast math, physics, celebration sequences, and SD schemas for [Aura Lite](../aura-lite/README.md) (DS), Aura (3DS), and [Aura Lens](../aura-lens/README.md) (Mac).**

[![License: Apache 2.0](https://img.shields.io/badge/License-Apache_2.0-ff8db8.svg)](LICENSE)
[![C++20](https://img.shields.io/badge/Standard-C%2B%2B20-blue.svg)](#building--testing)

</div>

---

## Why `aura-core` Exists

Original Nintendo DS (`256×192`, 4 MB RAM, BlocksDS) and Nintendo 3DS (`400×240` + `320×240`, PICA200 GPU, `citro2d`/`citro3d`) use completely separate rendering engines — but share the same visual soul and user data.

`aura-core` keeps zero platform/GPU dependencies so both launchers stay native while sharing:
- **`include/aura/color.hpp`**: WCAG luminance/contrast math, contrast-safe Light/Dark accent ink, and cover-tinted `GlassPrismPalette` derivation.
- **`include/aura/theme.hpp` & `themes/`**: All 10 curated Aura 2.0 theme packs plus lightweight dependency-free JSON parsing/serialization.
- **`include/aura/physics.hpp`**: 60 fps `InertialScroller` with rubber-band overscroll + stereoscopic `SolveParallax3D` & moving glass edge highlight solver.
- **`include/aura/gift_unwrap.hpp`**: Deterministic 4-beat `GiftUnwrapSequence` state machine and 18-particle burst pattern.
- **`include/aura/metadata.hpp`**: Dual SD layout helpers (`/_aura/` primary on 3DS, `/_pico/` compatibility on DS), Title ID / ROM code helpers, settings clamping, and Activity Log anchor-date resolution.

---

## Building & Testing

```bash
# Run host C++20 unit tests with Address + UndefinedBehavior Sanitizers
make test
```

Licensed under **Apache License, Version 2.0** — see [`LICENSE`](LICENSE).
