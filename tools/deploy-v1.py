"""Flash the TouchDeck firmware onto any Waveshare ESP32-S3-Touch-LCD-5B plugged in over USB.

    python deploy-v1.py                 # the only board plugged in
    python deploy-v1.py --board B81F3F  # pick one of several (any part of its serial number)
    python deploy-v1.py --list          # show the boards that are plugged in

A board already running the TouchDeck firmware is switched into update mode over USB, so no buttons
are needed. A board with other firmware (e.g. Waveshare's demo) needs BOOT+RESET once.
Before the first flash of a board, its whole flash is saved to outputs/flash-backups/ so the
original firmware can be restored (skip with --no-backup).
"""
from pathlib import Path
import argparse
import json
import re
import subprocess
import sys
import time

import serial

workspace = Path(__file__).resolve().parent.parent
build = workspace / "work/touchdeck-v1/build"
backups = workspace / "outputs/flash-backups"
by_id = Path("/dev/serial/by-id")
FLASH_BYTES = 16 * 1024 * 1024
# The first board's original flash was saved before this script handled several boards.
LEGACY_BACKUPS = {"B81F3FBDEA80": workspace / "outputs/TouchDeck-original-flash.bin"}

# How a board shows up, by state. The serial number is its MAC address, written differently by each.
KINDS = (("touchdeck", "usb-TouchDeck_*"),               # running the TouchDeck firmware
         ("jtag", "usb-Espressif_USB_JTAG_serial_debug_unit_*"),  # ROM/boot, first seconds, recovery
         ("rom", "usb-Espressif_ESP32-S3_*"))            # ROM download mode entered from TouchDeck USB


def boards():
    found = {}
    for kind, pattern in KINDS:
        for path in by_id.glob(pattern):
            serial_part = re.sub(r"-if\d+$", "", path.name).rsplit("_", 1)[-1]
            board = re.sub(r"[^0-9A-F]", "", serial_part.upper())
            if len(board) == 12:
                found.setdefault(board, {})[kind] = str(path)
    return found


def describe(ports):
    if "touchdeck" in ports:
        return "running TouchDeck"
    if "rom" in ports:
        return "in update mode"
    return "in update mode or starting up"


def pick_board(wanted):
    found = boards()
    if wanted:
        wanted = re.sub(r"[^0-9A-F]", "", wanted.upper())
        if not wanted:
            raise SystemExit("--board takes the board's serial number (hex digits), see --list.")
        found = {b: p for b, p in found.items() if wanted in b}
    if len(found) == 1:
        return next(iter(found.items()))
    if not found:
        raise SystemExit(("No matching board found. " if wanted else "No board found. ") +
                         "Plug it in. If it doesn't run the TouchDeck firmware yet, hold BOOT, "
                         "press RESET, release BOOT, then run this again.")
    listing = "\n".join(f"  {b}  {describe(p)}" for b, p in sorted(found.items()))
    if sys.stdin.isatty():
        names = sorted(found)
        print("Several boards are plugged in:")
        for i, b in enumerate(names, 1):
            print(f"  {i}) {b}  {describe(found[b])}")
        choice = input("Which one? ").strip()
        if choice.isdigit() and 1 <= int(choice) <= len(names):
            board = names[int(choice) - 1]
            return board, found[board]
        raise SystemExit("No board chosen.")
    raise SystemExit(f"Several boards are plugged in; choose one with --board:\n{listing}")


def update_port(board):
    ports = boards().get(board, {})
    return ports.get("jtag") or ports.get("rom")


def enter_update_mode(board, ports):
    if update_port(board):
        return update_port(board)
    print("Asking the TouchDeck to restart into firmware update mode...")
    try:
        with serial.Serial(ports["touchdeck"], 115200, timeout=2) as deck:
            deck.reset_input_buffer()
            deck.write(b"BOOTLOADER\n")
            reply = deck.readline().decode(errors="replace").strip()
    except serial.SerialException as error:
        raise SystemExit(f"Could not talk to the TouchDeck ({error}). Close Studio and try again.")
    print(reply or "(no reply)")
    if not reply.startswith("OK"):
        raise SystemExit("This firmware can't switch to update mode by itself (it predates that "
                         "feature). Hold BOOT, press RESET, release BOOT, then run this again.")
    deadline = time.monotonic() + 15
    while not update_port(board) and time.monotonic() < deadline:
        time.sleep(0.2)
    time.sleep(0.5)
    port = update_port(board)
    if not port:
        raise SystemExit("The board did not come back in update mode. "
                         "Hold BOOT, press RESET, release BOOT, then run this again.")
    return port


def esptool(port, *args, after="no_reset"):
    subprocess.run([sys.executable, "-u", "-m", "esptool", "--chip", "esp32s3", "--port", port,
                    "--baud", "460800", "--before", "default_reset", "--after", after, *args],
                   cwd=build, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--board", help="serial number (or part of it) of the board to flash")
    parser.add_argument("--list", action="store_true", help="list the boards that are plugged in")
    parser.add_argument("--no-backup", action="store_true", help="don't save the original flash first")
    options = parser.parse_args()

    if options.list:
        found = boards()
        for b, p in sorted(found.items()):
            print(f"{b}  {describe(p)}")
        if not found:
            print("No board found.")
        return

    with (build / "flasher_args.json").open() as manifest_file:
        manifest = json.load(manifest_file)
    if manifest["flash_settings"]["flash_size"] != "16MB":
        raise SystemExit("Unexpected flash configuration")

    board, ports = pick_board(options.board)
    print(f"Board {board}: {describe(ports)}")
    backup = LEGACY_BACKUPS.get(board, backups / f"original-{board}.bin")
    if not options.no_backup and not (backup.exists() and backup.stat().st_size == FLASH_BYTES):
        if "touchdeck" in ports and "jtag" not in ports:
            print("Note: this board already runs TouchDeck, so the backup holds TouchDeck, not the "
                  "factory firmware.")
    port = enter_update_mode(board, ports)

    if not options.no_backup and not (backup.exists() and backup.stat().st_size == FLASH_BYTES):
        backups.mkdir(parents=True, exist_ok=True)
        partial = backup.with_suffix(".partial")
        print(f"First flash of this board: saving its whole flash to {backup} (a few minutes)...")
        esptool(port, "read_flash", "0", str(FLASH_BYTES), str(partial))
        partial.rename(backup)
        port = update_port(board) or port

    # watchdog_reset restarts into the new firmware; a USB-serial reset would land in download mode.
    args = ["write_flash", *manifest["write_flash_args"]]
    for offset, name in manifest["flash_files"].items():
        args.extend((offset, name))
    esptool(port, *args, after="watchdog_reset")

    # Show the first seconds of the boot log from the board's USB-Serial-JTAG port.
    deadline = time.monotonic() + 12
    capture = bytearray()
    while time.monotonic() < deadline:
        jtag = boards().get(board, {}).get("jtag")
        if not jtag:
            time.sleep(0.15)
            continue
        try:
            # Open with DTR/RTS released: asserting them on this port resets the chip into download mode.
            connection = serial.Serial()
            connection.port, connection.baudrate, connection.timeout = jtag, 115200, 0.5
            connection.dtr = connection.rts = False
            connection.open()
            with connection:
                while time.monotonic() < deadline:
                    capture.extend(connection.read(512))
        except serial.SerialException:
            time.sleep(0.15)
    print(capture.decode(errors="replace"))


if __name__ == "__main__":
    main()
