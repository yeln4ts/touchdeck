# User guide

![The TouchDeck screen](images/screen.png)

## The screen

- **Profile** (top left, for example "Work ▾"): tap it to switch profiles.
- **Page tabs** (top): tap a tab, or swipe, to change page. The dots at the bottom
  show which page you're on.
- **Buttons** fill the middle. A button with **›** opens another page.
- **Bottom bar**: buttons that stay on every page of the profile.
- **Settings** (top right).

When you tap a button:

- It flashes **teal** when the shortcut was sent, **red** when it couldn't be.
- A **dot in the corner** means it also does something when you hold it. A bar fills
  while you hold.
- Some buttons (like Lock PC) ask you to confirm first.

The first tap after the screen turns off only wakes it.

### Status pills in the header

- **Awake**: mouse activity is on (see below). Tap to turn it off.
- **Not connected** / **Enable USB**: shortcuts can't be sent right now.
- **Sound muted** / **Mic muted**: shown when the computer reports it. Tap Mic muted
  to unmute.

Buttons for Mute speakers and Microphone mute also show **MUTED** / **SOUND ON** /
**LIVE**, when the computer reports it. On Windows, run the
[mute sync helper](../companion/windows/README.md) to get this.

## Setting up buttons with Studio

1. Open `studio/studio.html` in **Chrome, Edge, Chromium or Brave** (Firefox and Safari
   can't talk to USB devices). It works as a local file; nothing to install.
2. Plug in the TouchDeck and click **Connect TouchDeck over USB**.
3. Click a button (or an empty square to add one) and choose what it does.
4. Click **Save to TouchDeck**.

**Linux only, once per computer:** allow the browser to open the TouchDeck, then
unplug and replug it:

```sh
sudo install -m 644 tools/70-touchdeck.rules /etc/udev/rules.d/
sudo udevadm control --reload && sudo udevadm trigger
```

Good to know:

- Only one program can use the TouchDeck's USB port at a time. Close Studio before
  flashing.
- Studio reconnects by itself the next time you open it. Unsaved edits survive a
  pulled cable.

### What a button can do

- **Keyboard shortcut**: press the keys in Studio. For shortcuts your desktop grabs
  (like Super+…), use the Ctrl / Shift / Alt / Super toggles and the key list
  instead. F13–F24 are free keys you can bind to anything (for example in Hyprland).
- **Media or system key**: volume, play/pause, mic mute and more.
- **Several actions**: a list of steps with a pause after each (up to 24 lists of 12
  steps). A step can be a shortcut, a media key, mouse activity, Sleep, Power off, go
  to a page or switch profile.
- **Go to page** or **switch profile**.
- **Mouse activity** (on, off or switch): keeps the computer awake (see below).
- **Put computer to sleep**: sends Sleep, then pauses mouse activity and turns the
  deck's screen off so nothing wakes the computer. Tap the deck when you're back.
- **Power off computer**: like pressing the computer's power button. It asks you to
  confirm by default.

A button can do one thing when tapped and another when held.

### Making it look right

- **Icons**: pick from common icons and app logos, or search about 11,000 (Material
  Design Icons and Simple Icons brand logos). You can also import a small PNG.
- **Colours**: give a button its own background or icon colour, or reset it to the
  theme.
- **Theme**: Device settings → Theme. Presets: Teal, Classic, Midnight blue, Ember,
  Graphite, or your own colours.
- **Layout**: drag buttons around; they snap to the grid. Set sizes in the fields.

### Saving time

- **Duplicate** (Ctrl+D) copies a button into the next free spot and counts up a
  number at the end: "Workspace 1" (Super+1) becomes "Workspace 2" (Super+2).
- **Share an action**: choose "Share tap action" on one button, then pick it on other
  buttons in the same profile. Change it once and they all update.
- **Export profile / Import profile** to back up or copy a profile to another deck.
- **Sync clock** sets the deck's clock from your computer.

## Changing things on the deck itself

- **Settings → Edit layout**: drag a button to empty space to move it, or onto another
  button to swap them. Tap a button to change its label or whether it asks to confirm.
  Shortcuts are paused while you edit.
- **Settings** has four tabs:
  - **Layout**: bottom bar (on/off, compact/standard/large), edit layout, rename page,
    and which page shows after a restart.
  - **Display**: screen-off timer, whether the screen turns off when the computer
    sleeps, and the theme.
  - **Device**: mouse-activity interval, USB recovery, restart, firmware update mode.
  - **About**: firmware version, connection, memory, serial number and uptime.

## Sleep and staying awake

- **Idle**: after the screen-off timer, the deck goes to standby and shows the time.
- **No computer**: if the deck has power but no computer (a charger, or a port that
  stays powered after shutdown), the screen turns off after two minutes. A tap lights
  it for two more minutes, and it comes back when a computer connects.
- **Computer asleep**: the screen can turn off too (Settings → Display).
- **Mouse activity** keeps the computer from sleeping: every 15 seconds (adjustable
  up to 4 minutes) it moves the pointer one pixel and straight back. Buttons that
  control it show **ON**, **OFF** or **PAUSED**.

On Windows laptops with Modern Standby, use the deck's **Put computer to sleep**
button rather than Windows' own Sleep while mouse activity is on. Otherwise mouse
activity can wake the computer.

## If USB stops working

- **Settings → Device → USB recovery** restarts the deck into programming mode.
  **Enable USB** switches back to normal.
- If the deck won't respond at all, see [building.md](building.md#recovery).
