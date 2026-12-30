# TouchDeck

| Folder | What |
|---|---|
| `firmware/` | ESP-IDF 5.5 project (LVGL 9, TinyUSB): `tools/build.sh` builds it here |
| `studio/studio.html` | TouchDeck Studio, the layout editor (Chrome/Edge, over USB) |
| `companion/windows/` | Windows mute-state companion |
| `enclosure/` | Case and stand (rev B "Slate"), STL files, renders, board STEP model |
| `tools/` | Build and flash scripts, Linux udev rule |

Hardware target is the 1024 × 600 Waveshare ESP32-S3-Touch-LCD-5B.
This build uses USB keyboard and consumer controls, a touch layout with
profile and page navigation, on-device label and confirmation editing,
sequence macros, configuration backup and import, and configurable
idle and USB suspend backlight behavior.

## Use

- Tap the profile name to choose a profile. Tabs and swipes select pages.
- USB controls start nine seconds after boot. Open Settings → USB recovery to reboot
  into programming mode. Enable USB switches back to the controls.
- Open Settings → Edit layout and choose a button to change its label or confirmation.
  Shortcut actions are paused while the editor is active.
- To edit the layout on a computer, open `studio/studio.html` in Chrome or Edge and click
  Connect (USB cable). There is no Wi-Fi mode.
- To set a shortcut in Studio: click a button (or an empty square to add one),
  set "When tapped" to Keyboard shortcut, press the keys, then Save to TouchDeck.
  Shortcuts the desktop grabs (such as Super+…) can be set with the Ctrl/Shift/
  Alt/Super toggles and the key list instead. F13–F24 are free keys you can bind
  in Hyprland. "Several actions" runs a list of actions with pauses.

## Studio over the USB cable (no install)

Open `studio/studio.html` in Chrome, Chromium, Edge or Brave on any computer, either as
a local file or from any web host, and click **Connect TouchDeck over USB**. The
page talks to the board's USB serial port directly (Web Serial), so no Python or
helper is needed. Firefox and Safari don't support this. Only one program can use
the port at a time (close Studio before flashing). After the first connection,
Chrome reconnects automatically when the page is reopened or the board is
plugged back in. Unsaved edits are kept if the cable is pulled.

Linux needs permission to open the port, once per computer:

```sh
sudo install -m 644 tools/70-touchdeck.rules /etc/udev/rules.d/
sudo udevadm control --reload && sudo udevadm trigger
```

Then unplug and replug the TouchDeck. Windows and macOS need no setup.

## Editing on the TouchDeck

In Edit layout, drag a tile to empty grid cells to move it, or onto another
tile in the same page or bottom bar to exchange their slots and sizes.
Tap to edit its label and confirmation.

## Settings and bottom bar

Tap Settings in the top right. The current profile has independent visibility
and compact, standard, or large bar height. Hiding the bar preserves its tiles
and expands the page grid. Work starts with meeting and volume controls.
Home starts with playback and volume controls. Studio edits the bar’s actions.
USB recovery, Studio and layout editing are accessible from Settings.

## Editing and sharing

Select a tile in Studio to choose its appearance, change its background,
or restore its theme color. An icon-only tile requires an icon. To reuse
a shortcut, choose Share tap action or Share long press action. Select
that name as the source on another tile in the same profile. Editing the
definition updates all its linked tiles.

Export profile saves one profile and the macro sequences it uses. Import
profile adds it to the current configuration. Links to other profiles
require a unique matching name on the receiving device. Save to TouchDeck
and apply the configuration on the board to use the imported layout.

## Build

Needs ESP-IDF 5.5 (5.5.2 used). Say where it is in `tools/local.env` (see
`tools/README.md`), then:

```sh
tools/build.sh            # firmware/build
tools/deploy.sh           # flash the connected TouchDeck (close Studio first)
```

The project started from Waveshare's `09_lvgl_v9_demo` (ESP32-S3-Touch-LCD-5,
commit 77252e5e); `firmware/components/` is their panel and touch port, set to the
1024 × 600 panel at a 30 MHz pixel clock. Partitions: NVS at 0x9000 (kept from the
demo, so layouts survive), an 8 MB app, and a 4 MB `icons` partition holding the
icon fonts.

## Controls and recovery

Studio supports snapped drag-and-drop, tile size fields, and PNG import as
12 × 12 monochrome icons. Sync clock sets the board clock from the browser.
Idle standby shows the time. Host USB suspend can turn the backlight off. When the deck has power but
no computer is connected (a port that stays powered after shutdown, a charger),
the backlight turns off after two minutes; a tap lights it for another two
minutes, and it comes back on when a computer connects.
The first tap wakes the display. Mouse activity moves the pointer one pixel and straight back every 15 seconds
while enabled and USB is active, which every common OS counts as activity
(zero-motion reports are discarded by Linux). It is one switch for the whole
deck: every button that toggles it shows ON, OFF or PAUSED (on, but USB is
not ready or the layout is being edited). The "Microphone mute" media key sends the
standard USB mic-mute control, the same as a laptop's mic-mute key.

## On-screen controls

- The profile button (name with ▾) opens a menu of profiles; tap outside to close it.
- Page tabs scroll sideways when there are many; dots at the bottom show the page.
- Header pills: "Awake" while mouse activity is on (tap to turn it off), and
  "Not connected" / "Enable USB" when shortcuts cannot be sent.
- "Sound muted" pill, and a MUTED / SOUND ON badge on buttons bound to the Mute
  speakers key, shown when the computer reports speaker mute through the standard
  USB Mute indicator. Computers that don't report it show nothing.
- "Mic muted" pill (tap to unmute), and a MUTED / LIVE badge on Microphone mute
  buttons. The state comes from the computer when it reports it through the
  standard USB headset Mute indicator. Computers that don't report it show nothing.
- "Put computer to sleep" action (Studio): sends the standard USB Sleep key, then
  pauses mouse activity and turns the deck's screen off so nothing wakes the
  computer. Tap the deck when you are back. Use it instead of the OS's own Sleep
  when mouse activity is on: on Windows Modern Standby, the USB link stays awake
  during sleep, so mouse activity would otherwise wake the computer.
- "Power off computer" action: sends the standard USB Power key, like pressing the
  computer's power button (the computer's power-button setting decides whether it
  shuts down or sleeps). Studio turns on confirmation for it by default.
- Several actions on one button: choose "Several actions" as a button's action and
  list the steps right in the button editor, with a pause after each. A step can be
  a keyboard shortcut, a media/system key, mouse activity (on, off or switch), Sleep,
  Power off, go to page or switch profile. Example: Mouse activity off, then Sleep.
  Duplicate gives the copy its own list; lists no button uses are dropped on save.
  Up to 24 lists of 12 steps.
- On-device Settings (gear in the header) has four tabs:
  - Layout: bottom bar, edit layout, rename page, and which page to show after a
    restart (last used, or a fixed profile and page).
  - Display: screen-off timer, whether the screen turns off when the computer
    sleeps, and the theme presets.
  - Device: mouse-activity interval (15 s to 4 min), USB recovery, restart, and
    firmware update mode (tap twice; unplug to cancel).
  - About: firmware build, computer connection, layout size, free memory, serial
    number and uptime.
  The header, page tabs, page dots and menus follow the theme.
- Theme: Studio → Device settings → Theme picks the screen colours (presets:
  Teal, Classic with soft-mint icons and highlighted large buttons, Midnight blue,
  Ember, Graphite) or custom colours for the page, buttons, labels, icons and large
  buttons. It is saved with the layout. A button with its own colour keeps it; its
  label and default icon switch between light and dark for contrast.
- Studio's **Duplicate** (or Ctrl+D) copies the selected button into the next free
  spot. A number at the end of its label counts up, and so does a number-row key in
  its shortcut: duplicating "Workspace 1" (Super+1) gives "Workspace 2" (Super+2).
- Icons: Studio's icon picker offers common icons and app logos, and a search over
  ~11,000: Material Design Icons 7.4.47 (the `mdi:` set Home Assistant uses,
  Pictogrammers Free License; includes Microsoft, Google and many other brands) and
  Simple Icons 16.40.0 (3,477 brand logos, CC0; logos remain their owners'
  trademarks). The firmware keeps both as TrueType fonts in their own flash
  partition and draws icons at a size that fits each button: on tall buttons the
  icon is centred above the label, on one-row buttons it sits beside the label,
  and "Icon only" shows a large centred icon. Each button can have its own icon
  colour; picking a brand logo applies the brand's colour when it is readable on
  the dark button. Short text and small PNGs still work as icons.
- A tapped button flashes teal when its shortcut is sent and red when it could not be.
- A dot in a button's corner means it has a long-press action; a bar fills while holding.

Use the included flash manifest for the deployed images. The separately
saved original 16 MB image is a complete backup of this particular board.
If USB recovery is inaccessible, hold BOOT, press and release RESET, then
release BOOT to enter the ESP32-S3 download loader.

## Enclosure

`enclosure/` holds the case and stand (rev B, "Slate"): two case styles, rim and
frameless, plus a separate 35° stand. See `enclosure/README.md` for printing,
fit tests and assembly. `touchdeck_enclosure.py` regenerates the STL files in
`enclosure/stl/`. `enclosure/board/` has Waveshare's STEP model of the board, the
source of every board dimension the design uses.

## Firmware updates without buttons

`tools/deploy.sh` sends `BOOTLOADER` over the TouchDeck's USB serial port; the
firmware restarts into the chip's USB download mode, the script flashes, then
restarts the deck with a watchdog reset. Close Studio first (it holds the port).

It works with any board of this model: `--list` shows the boards plugged in, and
`--board <part of serial>` picks one when several are. A board that doesn't run
TouchDeck yet (Waveshare's demo firmware) needs BOOT+RESET for its first flash;
before that first flash its whole flash is saved to `backups/` (not committed) so
the original firmware can be restored (`--no-backup` skips it). BOOT+RESET is
otherwise only needed if the firmware itself is broken.
