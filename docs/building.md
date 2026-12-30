# Building and flashing

## What you need

- **ESP-IDF 5.5** (5.5.2 is the version used). It isn't included in this repository.
- A Python with **esptool** and **pyserial**.

Tell the scripts where they are in `tools/local.env` (this file is not committed):

```sh
TD_IDF=/path/to/esp-idf
TD_IDF_TOOLS=/path/to/idf-tools          # IDF_TOOLS_PATH, default ~/.espressif
TD_EXTRA_PATH=/dir/with/cmake            # optional, added to PATH
TD_PYTHON=/path/to/python-with-esptool
```

## Build and flash

```sh
tools/build.sh     # builds the firmware into firmware/build
tools/deploy.sh    # flashes the TouchDeck that's plugged in
```

Close Studio first: it holds the USB port.

A board already running TouchDeck doesn't need its buttons pressed. The script puts it
into update mode over USB, flashes it and restarts it.

Several boards plugged in? `tools/deploy.sh --list` shows them, and
`--board <part of the serial number>` picks one.

## First flash of a new board

A board that still runs Waveshare's demo firmware needs the buttons once:

1. Hold **BOOT**.
2. Press and release **RESET**.
3. Release **BOOT**, then run `tools/deploy.sh`.

Before that first flash, the script saves the board's whole original flash to
`backups/original-<serial>.bin` (not committed), so you can put the original firmware
back later. Add `--no-backup` to skip it.

## Recovery

- **Settings → Device → USB recovery** on the deck restarts it into programming mode.
- If the firmware is broken and the deck doesn't respond, use BOOT + RESET as above,
  then flash again.
- The saved `backups/original-<serial>.bin` is a complete copy of that board's
  original 16 MB flash.

## Technical notes

- The project started from Waveshare's `09_lvgl_v9_demo` for the ESP32-S3-Touch-LCD-5
  (commit 77252e5e). `firmware/components/` is their panel and touch driver, set to the
  1024 × 600 panel at a 30 MHz pixel clock.
- Built on LVGL 9 and TinyUSB.
- Flash layout: NVS at 0x9000 (the same place as the demo, so layouts survive updates),
  an 8 MB app, and a 4 MB `icons` partition with the icon fonts.
- `deploy.sh` works by sending `BOOTLOADER` over the deck's USB serial port. The
  firmware restarts into the chip's USB download mode, the script flashes it, then
  restarts the deck.
