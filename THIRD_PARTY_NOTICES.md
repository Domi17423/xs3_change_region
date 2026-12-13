# Third-party notices — xs3_change_region

This project's own code is MIT (`LICENSE`), built on vendored, MIT-licensed
components listed below. The on-device functionality (edit the region key, boot
the other OTA slot) is implemented here against the public ESP-IDF API and the
FreeInk SDK.

## FreeInk SDK — `vendor/freeink-sdk/`

- Vendored copy of the FreeInk SDK (https://opencollective.com/freeink), pinned
  by the project at commit `e41f683`; see `vendor/freeink-sdk/README.md`.
- License: MIT, Copyright (c) 2026 FreeInk (`vendor/freeink-sdk/LICENSE`)
- Its own `NOTICE` carries the attribution required by the upstream it is
  derived from: the OpenX4 E-Paper Community SDK
  (https://github.com/open-x4-epaper/community-sdk, MIT) and its community
  device ports, in particular the SSD1677/UC8253 panel initialisation sequences
  and waveform LUTs by CidVonHighwind. Both files are kept verbatim.

Libraries used, all from that checkout:

| Library | Role |
|---|---|
| `BoardConfig` | Board profiles (pins, panel, buttons) for both targets |
| `EInkDisplay` (FreeInkDisplay) | Framebuffer + panel drivers, runtime controller probe |
| `InputManager` | Physical button edges |
| `FreeInkUI` | Screen builder, list/header/footer drawing, bundled bitmap font |
| `XteinkDetect` | Display-controller fingerprint |
| `RecoveryBoot` | `switchBootPartition()` (otadata writer) |
| `SDCardManager` | Pulled in by `RecoveryBoot`; not called by this firmware |

## SdFat

- Upstream: https://github.com/greiman/SdFat
- License: MIT
- Fetched by PlatformIO as a dependency of `SDCardManager`. Linked but unused.

## Arduino-ESP32 core / pioarduino platform

- Upstream: https://github.com/espressif/arduino-esp32
- License: LGPL-2.1 (core), Apache-2.0 (ESP-IDF components)
- Sources for the core and the build scripts needed to relink it are published
  upstream; `platformio.ini` pins the exact platform release used.

## Espressif toolchain

- `xtensa-esp-elf` GCC toolchain, built by Espressif from crosstool-NG, GPL with
  the standard GCC runtime exception for compiled output.

## What `LICENSE` covers

`LICENSE` is the plain MIT text and covers the code in this repository
(`src/`, `tools/`, `platformio.ini`). Vendored components under `vendor/` keep
their own licenses, reproduced in `vendor/freeink-sdk/LICENSE`.

## Scope of the vendored copy

`vendor/freeink-sdk/` is kept as a verbatim upstream snapshot: nothing under it
is edited by this project. Comments, metadata and sample configurations inside
that tree are upstream's own wording and are not part of this project's UI,
screen text or documentation.
