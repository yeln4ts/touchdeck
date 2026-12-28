# TouchDeck mute sync (Windows)

Shows Windows' speaker and microphone mute state on the TouchDeck ("Sound muted" /
"Mic muted" pills and the MUTED badges on Mute speakers / Microphone mute buttons).

- No installer and no admin rights. Run `touchdeck-mute-sync.exe`; it sits in the
  notification area. Right-click its icon to see the connection state or quit.
- To start it with Windows, press Win+R, type `shell:startup`, and put a shortcut to
  the .exe in that folder.
- It follows the default playback and recording devices, so laptop mute keys, the
  volume flyout and Settings are all picked up. A meeting app's own in-call mute
  button (muting inside the app) is not a Windows mute and is not shown.
- Works with the TouchDeck firmware as it is: it writes the deck's standard USB
  mute indicators. The mic indicator appears once mic and speaker mute differ.
- On quit it leaves both indicators at "not muted".

Build: see the command at the top of `touchdeck-mute-sync.c`.
