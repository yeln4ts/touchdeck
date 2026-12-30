# TouchDeck

A 5-inch touchscreen shortcut deck for your computer. Tap a button to send a keyboard
shortcut, a media key or a whole series of actions. It's like a Stream Deck that you
build and lay out yourself.

![TouchDeck on its stand](docs/images/touchdeck.png)

## What it does

- Works with any computer over USB, as a keyboard and media remote. No driver or app.
- Buttons in any size, with icons (about 11,000 icons and brand logos) and colours.
- Profiles (for example Work and Home), each with several pages, plus a bottom bar
  that's always on screen.
- One button can run several actions in a row.
- Set up the buttons in your browser with **TouchDeck Studio**, or rename them right on
  the screen.
- Shows when your microphone or speakers are muted, on computers that report it.
- The screen turns off when you're away or the computer sleeps.

## What you need

- A **Waveshare ESP32-S3-Touch-LCD-5B** board (5 inch, 1024 × 600, touch).
- A USB-C cable.
- Optional: a 3D-printed case and stand (see [enclosure](enclosure/README.md)).

## Get started

1. **Flash the firmware** onto the board: [docs/building.md](docs/building.md).
2. **Plug it into your computer.** The buttons start working about 9 seconds later.
3. **Set up your buttons:** open `studio/studio.html` in Chrome or Edge and click
   **Connect**. See the [user guide](docs/user-guide.md).
4. **Print the case** (optional): [enclosure/README.md](enclosure/README.md).

## Guides

| Guide | What's in it |
|---|---|
| [User guide](docs/user-guide.md) | Using the screen, Studio and the settings |
| [Building and flashing](docs/building.md) | Building the firmware, flashing, recovery |
| [Case and stand](enclosure/README.md) | What to print and buy, and how to put it together |
| [Windows mute sync](companion/windows/README.md) | Shows Windows' mute state on the deck |

## What's in this repository

| Folder | What |
|---|---|
| `firmware/` | The firmware that runs on the board |
| `studio/` | TouchDeck Studio, the layout editor (one HTML file) |
| `companion/windows/` | Small Windows helper for the mute display |
| `enclosure/` | 3D-printable case and stand |
| `tools/` | Build and flash scripts |
| `docs/` | Guides and pictures |
