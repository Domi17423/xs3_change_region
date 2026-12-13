# Third-party notices — xs3_change_region

This project's own code is MIT (`LICENSE`), built on the MIT-licensed
components listed below. The on-device functionality (edit the region key, boot
the other OTA slot) is implemented here against the public ESP-IDF API and the
FreeInk SDK.

## FreeInk SDK — submodule `freeink-sdk/`

- Checked out from https://github.com/Free-Ink/freeink-sdk as a git submodule,
  pinned at commit `e41f683`; not copied into this repository.
- License: MIT, Copyright (c) 2026 FreeInk (`freeink-sdk/LICENSE`)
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
(`src/`, `tools/`, `platformio.ini`). The SDK submodule keeps its own license,
in `freeink-sdk/LICENSE`.

## Scope of the SDK submodule

`freeink-sdk/` is an unmodified checkout at the pinned commit: nothing under it
is edited by this project, and its pin is the only version this build supports.
Comments, metadata and sample configurations inside that tree are upstream's own
wording and are not part of this project's UI, screen text or documentation.
