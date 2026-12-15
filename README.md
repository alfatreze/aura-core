<div align="center">

# Aura Core

**Shared dependency-free C++20 / C11 contracts, design tokens, crash-safe storage primitives, save-swap engine, and golden parity schemas for the Aura DS + 3DS ecosystem.**

[![License: Apache 2.0](https://img.shields.io/badge/License-Apache_2.0-ff8db8.svg)](LICENSE)
[![C++20 / C11](https://img.shields.io/badge/Standard-C%2B%2B20%20%2F%20C11-blue.svg)](#building--testing)

</div>

---

## Ecosystem Repositories

| Repository | Platform | Role | Link |
| --- | --- | --- | --- |
| **Aura Core** | Shared C++20 / C11 | Single source of truth for UI tokens, atomic FS, save swap, DS save identity & schemas | [github.com/alfatreze/aura-core](https://github.com/alfatreze/aura-core) |
| **Aura** | Nintendo 3DS / 2DS | Native 3DS launcher, CIA / QR / Push v2 installer & Aura TWL Bridge | [github.com/alfatreze/aura](https://github.com/alfatreze/aura) |
| **Aura Lite** | Nintendo DS / DSi / 3DS | 60 fps Sakura-inspired flashcart launcher (`LAUNCHER.nds`) | [github.com/alfatreze/aura-lite](https://github.com/alfatreze/aura-lite) |
| **Lumen** | Nintendo DS / DSi / 3DS | Minimal multi-shell flashcart bootloader switcher (`LUMEN_SWITCHER.nds`) | [github.com/alfatreze/lumen](https://github.com/alfatreze/lumen) |
| **Aura Lens** | macOS (Rust + Tauri 2) | Desktop & CLI companion for CFW migration, flashcart provisioning, backups & Push v2 | [github.com/alfatreze/aura-lens](https://github.com/alfatreze/aura-lens) |

---

## Shared Modules & Safety Contracts

### Visual, Kinetic & Effect Primitives
- **`include/aura/color.hpp`**: WCAG luminance/contrast math, contrast-safe Light/Dark accent ink, and cover-tinted `GlassPrismPalette` derivation.
- **`include/aura/theme.hpp` & `themes/`**: All 10 curated Aura 2.0 theme packs plus lightweight dependency-free JSON parsing/serialization.
- **`include/aura/physics.hpp`**: 60 fps `InertialScroller` with rubber-band overscroll, stereoscopic `SolveParallax3D`, and moving glass edge highlight solver.
- **`include/aura/gift_unwrap.hpp`**: Deterministic 4-beat `GiftUnwrapSequence` state machine and 18-particle burst pattern.
- **`include/aura/backdrop_fx.hpp` & `effects/`**: Schema-validated, tiered modular Backdrop FX engine (`prism-rays`, `sakura-drift`, `silk-wave`, `aurora-mesh`, `starlight-bokeh`, `calm`).
- **`include/aura/nds_banner.hpp`, `i18n.hpp`, `shelves.hpp`**: Static & animated DSi `32×32` banner decoder, 5-language UI strings (`En`, `Es`, `Ja`, `Fr`, `De`), and custom virtual shelves.

### Crash-Safe Storage, Multi-User Profiles & Save Swap Engine
- **`include/aura/aura_atomic_fs.h`**: Pure C99/C11 atomic `.part`/`.bak` writes, `fsync` propagation, and validated multi-generation recovery preserving corrupt evidence.
- **`include/aura/aura_resolve_save.h`**: Canonical DS save identity across shells (`sdmc:`/`sd:`/`fat:` stripping, `NTR-`/`TWL-`/`CTR-`/`KTR-` prefix stripping, `FNV-1a 32-bit` suffix, legacy CRC-8 migration).
- **`include/aura/save_swap_engine.hpp`**: 6-step crash-safe Checkpoint-grade 3DS User SaveData swap engine (`PREPARING` -> `STAGED_A` -> `COMMITTING_B` -> `COMMITTED_B` -> `FINALIZING`), sequential heap-bounded transfers, external modification quarantine, and recovery.
- **`include/aura/profiles.hpp` & `profile_state_format.hpp`**: Multi-user manifest validation, UTF-8 24-byte name clamping, unified Favorites v1 (`keys` + legacy array), and idempotent Playtime v1 (`appliedSessions` + legacy `.txt` migration).

### Loader Handoffs & Wire Schemas
- **`include/aura/aura_launch_state.h`**: Peek/acknowledge `launch.json` session handoff preventing lost or duplicated playtime attribution.
- **`include/aura/aura_hotkeys.h`**: Centralized QuickReturn / IGM / RTS button collision checks (`L+R+START+SELECT` & `L+R+Down+A/B` conflict guards).
- **`include/aura/pico_loader_header.h`, `pico_swap_protocol.hpp`, `nds_bootstrap_tx.hpp`**: `PLE1` header/DLDI bounds validation, v2 `/_lumen/.pico_swap.json` protocol, and atomic `nds-bootstrap.ini` staging/rollback.
- **`schemas/` & `schemas/golden/`**: Shared JSON schemas and deterministic golden parity vectors enforced across C++ and Rust (`aura-lens`).

---

## Capability & Verification Status

- **Host Unit & Golden Parity Suite (`make test`)**: **Verified (17/17 passed)** under macOS C++20 `AddressSanitizer` + `UndefinedBehaviorSanitizer` (`-Wall -Wextra -Werror`), covering `P2-08` save-tree SHA-256 parity, `P0-10` canonical DS save identity, `P0-01`..`P0-07` crash recovery across Steps 1–6, `P1-08` memory budget guards, `P2-01`/`P2-02` launch state & profile formats, and `P2-11` golden hotkey vectors.
- **Physical Console Gates**: Exercised on real hardware through [Aura](https://github.com/alfatreze/aura) and [Aura Lite](https://github.com/alfatreze/aura-lite) (physical device verification checklist pending in release gates).

---

## Building & Testing

```bash
# Run native C++20 unit tests with Address + UndefinedBehavior Sanitizers
make test
```

Licensed under **Apache License, Version 2.0** — see [`LICENSE`](LICENSE).
