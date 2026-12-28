# Workspace scripts

Copies of the scripts used to build and flash. They expect the original workspace
layout, so copy them into its `work/` folder before running them:

- `work/esp-idf`, `work/idf-tools`: ESP-IDF 5.5
- `work/touchdeck-v1`: the project created by `prepare.py`
- `outputs/flash-backups`: per-board flash backups written by `deploy-v1.py`

`build-v1.sh` builds the firmware. `deploy-v1.py` puts a TouchDeck into update mode
over USB (no BOOT/RESET buttons needed), backs up a new board's flash once, and
flashes it. `--list` shows connected boards, `--board <serial>` picks one.
Close Studio first: it holds the serial port.
