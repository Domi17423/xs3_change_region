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

The image is an ordinary app image: no bootloader, no partition table by this
project.

### SD card + Power + Up + Down — the tested route

1. Copy `x4c_change_region.bin` to the **root** of the SD card, not into a folder.
2. Power off. Hold **Power + Up + Down** and power on.

That combo is what makes the device read the image from the card and flash it.
There is no menu entry for this in Licorice — it is the key combo at power-on,
nothing else.

This is the **only route that has been tried**, and it is what a locked X4C gives
you without a cable.

### Unlock tool — the other route on a locked unit (untested)

The CrossPoint Reader unlock tool writes the image and repoints `otadata`. Not
tried here.

### USB — only if the unit is not locked (untested)

A unit whose serial download mode is not locked can be flashed with `esptool` at
the app offset. Read the unit's real partition table first: the offset varies
between batches (`app1` is `0x650000` on some units, `0x7F0000` on others).

## What it writes

Nothing else, ever.

| When | Write |
|---|---|
| Install | the app slot that is not running |
| Install, and OTA slot screen on Confirm | the two `otadata` sectors |
| Region screen on Confirm | `hw_calib/region` (one u8 key) |
| Boot guard (see below) | one u8 key in its own `xs3cr` namespace |

It never touches the bootloader at `0x0`, the partition table at `0x8000`, or any
eFuse, and never erases NVS — that would take the factory calibration with it.

## Getting back

- **OTA slot** screen → **Confirm**: boots the other slot.
- Held at power-on, the same switch, done before the panel or NVS are touched, so
  it works even if the screen stays blank:
  - X4C: **Back + Down**
  - X4 Pro: **Power + Down** (the right-hand side key)
- With a cable: restore a full flash dump.

### Boot guard

The image also gets itself out of a state the bootloader cannot: **four boots in
a row with no input at all**, and it points `otadata` at the other slot and
restarts. That covers an image that boots and paints but whose input does not
work — the failure mode this project shipped once on the X4 Pro.

- Any handled key press or tap resets the count, so a normal session disarms it.
- It only fires when the other slot holds a real app; otherwise nothing happens
  and the count stays.
- It fires **once**: the slot it moved into is recorded, so two unresponsive
  images cannot bounce the device back and forth. Press a key in a working
  session and the guard is armed again.
- It writes one `u8` in its own `xs3cr` NVS namespace. `hw_calib` is never
  touched, and nothing is erased.

Powering the unit off before pressing anything four times in a row is therefore
the one way to trip it by accident. That is deliberate: an image nobody can
drive is indistinguishable from one nobody wanted to drive.

## Keys

On the X4C the four keys under the screen are left/right/confirm/back, and the
side keys are up/down. On the X4 Pro there are only the two side keys
(**Up/Down**) and **Power**: Power confirms, and the capacitive **Home** key
below the screen goes back — there is no Confirm or Back button on that unit.

**Up/Down** or **Left/Right** move the selection. **Confirm** acts, **Back**
returns to the menu, with no effect from the menu.

On the X4 Pro every row and every footer label is also a touch target: tap a
menu row to open it, tap a Region row to select it, tap `Power: open`/`Home:
exit` at the bottom to act or go back. The touch path and the keys drive the same
handlers, so a tap can stand in for either key.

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
