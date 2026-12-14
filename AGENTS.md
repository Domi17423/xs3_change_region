# AGENTS.md — xs3_change_region

Minimal ESP32-S3 firmware for X4 Classic (`x4c`) / X4 Pro (`x4pro`): edit the
region key (NVS `hw_calib/region`, u8) and boot the other OTA slot. Built only
on the MIT FreeInk SDK, a submodule at `freeink-sdk/` pinned to `e41f683`.

## Build

```sh
tools/deliver.sh            # build x4c + x4pro, publish dist/ + SHA256SUMS
tools/deliver.sh --no-build # republish existing binaries
tools/preview.sh            # render the 3 screens on host -> build/preview-*.png
```

Toolchain resolution: `$PIO`, then `.pio-venv/bin/pio`, then
`~/.platformio/penv/bin/pio`, then `pio` from PATH. Core dir: `$PLATFORMIO_CORE_DIR`,
else `.pio-core` when present. No sibling-checkout paths anywhere.

The SDK is a submodule (`https://github.com/Free-Ink/freeink-sdk`, pinned
`e41f683`), so a checkout needs `git submodule update --init` before building;
`platformio.ini` uses `symlink://freeink-sdk/...` into it. Its one nested
submodule (`libs/assets/Icons/lucide`) is not needed by this build and stays
uninitialised.

Output names: `dist/x4c_change_region.bin`, `dist/x4pro_change_region.bin`. The
script refuses to publish an image that still embeds `/home/` or `/projects/`.

## Constraints learned the hard way

- `RecoveryBoot.cpp` includes `SDCardManager.h`, so `SDCardManager` must be a
  `lib_dep` even though this firmware never calls it.
- Keep the SDK as a submodule, not a vendored copy: the upstream tree duplicates
  8 MB in this repository and goes stale silently. Bumping the pin is then a
  one-line `cd freeink-sdk && git checkout <sha>` plus a rebuild.
- SdFat 2.x needs `-DUSE_BLOCK_DEVICE_INTERFACE=1` for the SDK's
  `SdmmcBlockDevice` path, on both envs.
- `file_prefix_map.py` must run as `pre:` (not `post:`), or the flags arrive
  after the sources are already compiled.
- `project_name` and `version` are stable across builds, but `date`/`time` in
  `esp_app_desc_t` are `__DATE__`/`__TIME__` of the compile and DO differ between
  builds: two clean builds minutes apart were 68 bytes apart (4 bytes of clock
  string, the descriptor SHA-256, and the image trailer). So images are not
  byte-reproducible as-is, and the descriptor cannot distinguish two builds of
  the same day. The OTA-slot screen shows partition offsets instead. Pinning
  `SOURCE_DATE_EPOCH` would make builds reproducible if that is ever needed.
- Never call `nvs_flash_erase()` on a failure path: it wipes the factory
  calibration namespace the region key lives in.
- The Region screen cycles all three stored values, `0` included, and `0` is
  writable like the others. `0` is the field's own "unset" state, not a gap in
  the UI: do not narrow the cycle to 1..2. When the key is absent or holds a
  value outside 0..2, the target starts at `kRegionDefault` = `2` (Global): the
  units this is used on are CN and the job is to move them to Global.
- No partition table is shipped: `board_build.flash_size = 16MB` makes the core
  pick its own `default_16MB.csv` (compact, `app1 0x650000`). Nothing of it
  reaches the image — adding or removing it changes only the timestamp and
  checksum bytes. The app reads the live table at runtime via
  `esp_ota_get_running_partition()` / `esp_ota_get_next_update_partition()`, and
  flashing writes an app image only. The build-time layout is not authoritative
  either: some units ship an OEM table with `app1 0x7F0000`, so never publish an
  offset as fact — read it from a `read_flash 0x8000 0x1000` dump, which needs an
  unlocked unit anyway.
- Input is sampled by `input.beginAsync()`; once that task is running the main
  loop must drain with `popPress()` and never call `update()`/`wasPressed()` (the
  task owns edge state). A blocking `present()` is then harmless: presses land in
  the queue. The one exception is the pre-`beginAsync()` boot-combo probe, which
  polls `update()` itself before the task exists.
- The two input profiles differ, and the app must not assume the X4C layout:
  - **X4C** (`XTEINK_X4_CLASSIC`, `InputStyle::DigitalButtons`): back=GPIO9,
    confirm=GPIO8, left/right=GPIO5/2, up/down=GPIO0/7, power=GPIO3, no touch.
    BTN_BACK/BTN_CONFIRM exist; BTN_POWER is left inert here.
  - **X4 Pro** (`XTEINK_X4_PRO`): up=GPIO0 (Left), down=GPIO7 (Right),
    power=GPIO3, no back/confirm GPIO, GT911 touch with
    `synthesizeConfirm=false`, capacitive Home key present. So only BTN_UP,
    BTN_DOWN and BTN_POWER ever arrive; **Power must confirm**
    (`powerActsAsConfirm()`) and **Home tap must act as Back**
    (`wasHomeKeyTapped()`, debounced). A screen with only "Confirm/Back" in its
    footer is a bug on this unit: the footer must say Power/Home instead.
  - The Home-key tap flag is a per-update one-shot owned by the async task, so
    read it with a debounce like the reference app does.
  - Touch is a first-class path, not a bonus: rows carry `actionValue`, footer
    labels carry an `action` (`ACT_MENU_ROW`, `ACT_REGION_ROW`, `ACT_CONFIRM`,
    `ACT_BACK`), `loop()` drains `popTouchTap()` through `App::route()` and
    dispatches to the same `onConfirm()`/`onBack()`/`move()` handlers the keys
    use, then calls `clearTapFlash()`. Without this a touch-only unit is stuck
    even though Power and Home work, and that was the v1.0.0 x4pro bug.
- Only the first paint of a boot is `RefreshHint::Full` (it seeds the panel's
  differential base); every later screen uses `Fast`.
- No deep sleep and no power management on purpose: this firmware runs once to
  set the region, then the operator switches back to the other slot. Do not add
  battery/rail work here.
- The boot combo is Back+Down on the X4C and **Power+Down on the X4 Pro** (it
  has no Back GPIO), implemented locally (`bootOtherSlotIfComboHeld`) and called
  first in `setup()`: it switches to the other OTA slot. Never put Left (GPIO0)
  in a boot chord: it is the ESP32-S3 boot strap, so holding it at reset enters
  ROM download mode and `setup()` never runs. It does NOT use
  `freeink::recovery::checkBootCombo()`, which hardcodes Back+Up -> ota_0, and it
  never reads `/update.bin`.
- Install route on X4C is the SD card: raw `.bin` at the card root, then
  **Power + Up + Down** held at power-on. That combo is what makes the device
  read the card and flash the image. There is NO "System update -> Flash from SD
  card" menu entry in Licorice; do not describe one. The write goes to the idle
  slot, so the OEM app survives and recovery stays an otadata switch.
- Because the OEM app stays in the other slot, recovery is an otadata switch,
  not a reflash: our OTA-slot screen, or Back+Down at boot (targets whichever
  slot is not running).
- The boot guard (`guardBootCheck()`) is the only thing that acts without the
  user: `kGuardBootLimit` = 4 boots with no input, then `otadata` -> other slot.
  Keep its state in the `xs3cr` namespace only; `hw_calib` belongs to the
  factory. `settle` (the slot it moved into) suppresses one return trip so two
  dead images cannot ping-pong; any input clears both keys. The guard runs after
  `nvs_flash_init()` and before the panel, so a firing costs no paint. Note the
  2nd-stage bootloader has **no** `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`
  (`esp_ota_mark_app_valid_cancel_rollback()` is effectively a no-op), which is
  why this exists at all.
- Never run `pio run -t upload`: that target also flashes the bootloader and the
  table at `0x8000`. `tools/deliver.sh` builds only; flashing is esptool at the
  app offset.
- On the X4C, **Up = GPIO0**, an ESP32-S3 boot strap, which invites the
  conclusion that Up at power-on means ROM download mode and an SD-based
  installer is impossible. Measured on the device, that conclusion is wrong:
  Power + Up + Down with a `.bin` at the card root DOES flash from the card.
  Install behaviour here comes from what was observed, not from strapping-pin
  reasoning; several earlier notes in this file were wrong for exactly that
  reason.
- Routes that exist, in the order they should be presented: SD card + Power +
  Up + Down (the only one tested); the CrossPoint unlock tool (the other route
  on a locked unit, untested); USB `esptool` (only for units whose serial
  download mode is not locked, untested). The `.xota` package under
  `/sdcard/XTCache/ota/` is a separate channel and is not interchangeable with a
  raw `.bin`.

## Repository state

Public at https://github.com/Domi17423/xs3_change_region, MIT, single commit on
`main`. History was squashed once on purpose: the initial import had committed
815 vendor files, and the squash dropped them. Old SHAs stay fetchable on
GitHub until their garbage collection runs, so do not treat anything from the
pre-squash history as private. Do not re-add a vendored SDK.

Release `v1.0.0` carries the two images plus `SHA256SUMS`, built from `main`.
Builds are not byte-reproducible (the app descriptor embeds date and time), so a
local rebuild will not match the published `SHA256SUMS` — that is expected, not
a corruption.

## Naming

UI and docs use FreeInk/ESP-IDF vocabulary (`region`, `hw_calib`, `otadata`,
`OTA slot`, `Confirm`/`Back`). Do not copy labels, menu names or wording from
third-party firmware packages; this project is distributed under its own name,
`xs3_change_region`, and its own screen text.

## Layout

- `src/main.cpp` — bring-up, NVS read/write, OTA slot switching.
- `src/view.cpp|h` — drawing only, free of Arduino/ESP-IDF includes so it
  compiles on the host for `tools/preview.sh`.
