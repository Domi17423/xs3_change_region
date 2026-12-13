# xs3_change_region

Two-function utility for the Xteink X4 Classic (`x4c`) and X4 Pro (`x4pro`)
e-paper readers, ESP32-S3:

1. **Region** — read and write the firmware region in NVS `hw_calib/region`
   (`0` unset, `1` CN, `2` Global).
2. **OTA slot** — point `otadata` at the other app slot and reboot.

Built only on the MIT [FreeInk SDK](https://github.com/Free-Ink/freeink-sdk),
pulled in as a submodule pinned to `e41f683`. See `THIRD_PARTY_NOTICES.md`.

## Tested on

| | |
|---|---|
| `x4c` | **yes, once, on a single unit.** |
| `x4pro` | no. The image builds; it has never run on hardware. |

**Please verify it on a Global X4C before relying on it** — ideally on a unit you
can reflash over USB if anything goes wrong, so the check costs nothing. The CN
path has been exercised, the Global path has not.

## Install

The image is an ordinary app image: no bootloader, no partition table. Both
routes write **the slot that is not running**, so the firmware you are on stays
intact and remains one `otadata` switch away.

### Licorice — System update → Flash from SD card (tested, the route used)

1. Copy `x4c_change_region.bin` to the **root** of the SD card, not into a folder.
2. On the device: **System update** → **Flash from SD card**.

The stock firmware calls `esp_ota_get_next_update_partition()` and writes
`otadata` by hand, so the app in the other slot is untouched.

### Power + Up + Down — ROM download mode (untested here)

Holds the chip in ROM download mode, with no firmware involved, so it works even
if the installed app is broken. On the X4C **Up is GPIO0**, the boot strap.

1. Power off. Hold **Power + Up + Down**, connect USB.
2. Release, then write the image at the app offset:

```
esptool.py --chip esp32s3 write_flash 0x10000 x4c_change_region.bin
```

Check the real partition table first if the exact offset matters — it varies
between batches (`app1` is `0x650000` on some units, `0x7F0000` on others).

### Other routes, untested

- **`/update.bin` on the SD card** — only works if the firmware currently
  installed is built on the FreeInk SDK and calls the `SdUpdateOptions` variant
  of `checkBootCombo()`. This image never reads `/update.bin`.
- **CrossPoint Reader unlock tool** — writes the image and repoints `otadata`.
  Not tested.

## What it writes

Nothing else, ever.

| When | Write |
|---|---|
| Install | the app slot that is not running |
| Install, and OTA slot screen on Confirm | the two `otadata` sectors |
| Region screen on Confirm | `hw_calib/region` (one u8 key) |

It never touches the bootloader at `0x0`, the partition table at `0x8000`, or any
eFuse, and never erases NVS — that would take the factory calibration with it.

## Getting back

- **OTA slot** screen → **Confirm**: boots the other slot.
- **Back + Down** held at power-on: same switch, done before the panel or NVS are
  touched, so it works even if the screen stays blank.
- With a cable: restore a full flash dump.

## Keys

**Up/Down** or **Left/Right** move the selection — on the X4C the four keys under
the screen are left/right/confirm/back, and up/down are the side keys.
**Confirm** acts, **Back** returns to the menu, with no effect from the menu.

The Region screen starts its target on `2` (Global) when the key is absent or
holds a value outside `0..2`. `0` stays selectable and writable: it is the
field's own "unset" state, shown as `0 (unset)` and distinct from an absent key,
which reads `not set`.

## Build

```
git clone --recurse-submodules https://github.com/Domi17423/xs3_change_region
# already cloned? git submodule update --init

tools/deliver.sh            # build both envs, publish dist/ + SHA256SUMS
tools/deliver.sh --no-build # republish existing binaries
tools/preview.sh            # render the 3 screens on the host -> build/*.png
```

The SDK is a submodule at `freeink-sdk/`, and `platformio.ini` resolves every
dependency through `symlink://freeink-sdk/...`, so the checkout must be
initialised. No sibling checkout, no absolute path: the publish script refuses to
ship an image that still embeds one.

Two builds of the same commit are not byte-identical — `esp_app_desc_t` embeds
`__DATE__` and `__TIME__`.

## License

MIT. See `LICENSE`; the SDK submodule keeps its own, in
`freeink-sdk/LICENSE`.
