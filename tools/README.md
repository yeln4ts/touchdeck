# Tools

- `build.sh`: builds the firmware in `firmware/build`.
- `deploy.sh`: flashes it. A board running the TouchDeck firmware is put into update
  mode over USB, so no BOOT/RESET buttons are needed. The first time a board is
  flashed, its whole original flash is saved to `backups/original-<serial>.bin`.
  `--list` shows connected boards, `--board <serial>` picks one, `--no-backup` skips
  the backup. Close Studio first: it holds the serial port.
- `70-touchdeck.rules`: Linux udev rule so the browser can open the TouchDeck port.

ESP-IDF 5.5 is not in the repository. Create `tools/local.env` (not committed):

```sh
TD_IDF=/path/to/esp-idf
TD_IDF_TOOLS=/path/to/idf-tools          # IDF_TOOLS_PATH, default ~/.espressif
TD_EXTRA_PATH=/dir/with/cmake            # optional, prepended to PATH
TD_PYTHON=/path/to/python-with-esptool   # Python with esptool and pyserial
```
