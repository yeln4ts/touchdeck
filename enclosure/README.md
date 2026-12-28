# TouchDeck enclosure, rev B ("Slate")

A thin case and a separate open-frame stand for the Waveshare ESP32-S3-Touch-LCD-5B.
This is a new design. Nothing in it comes from rev A.

Two case styles share the same stand concept and screws. The rim style hides the USB
plug completely inside the case:

| Rim | Frameless |
|---|---|
| ![rim](renders/rim_front.png) | ![frameless](renders/frameless_front.png) |
| ![rim side](renders/rim_side.png) | ![frameless side](renders/frameless_side.png) |

![rear](renders/frameless_rear.png)
![rim rear](renders/rim_rear.png)

- **Rim.** The glass sits 0.3 mm below a thin 2 mm rim that wraps and protects its
  edges. 137.8 × 97.8 × 19.6 mm.
- **Frameless.** The glass is the whole front, and its own black border is the bezel.
  - The case hides behind the glass, 0.25 mm inside its outline, so the glass always
    overhangs slightly and small print errors never show.
  - The screws pull the glass down onto the case edge.
  - The sides are straight with a chamfered back edge.
  - Size: 127.2 × 87.0 mm, and 19.3 mm deep including the glass.
  - The glass edges are exposed, so treat the corners with a little care.

## What it is

- **Case.** A thin tub in either style. The rim style's sides are straight, to leave
  room for the hidden USB plug. Two pinholes on the right side reach BOOT (upper) and
  RESET (lower). The top two screws sit flush on the back.
- **Stand.** An open triangular frame, 120 mm wide, that holds the screen at 35°. It
  cradles the case's bottom edge and back, and is screwed to the case.
  - The two bottom board screws are longer and go through the stand, through the case
    back and into the board's standoffs, so board, case and stand form one rigid stack.
    They are driven from under the base, so nothing shows.
- **Cable, rim style: fully hidden.** Use an ultra-low-profile 90° USB-C cable: a thin
  metal plate behind the plug, with a flat ribbon leaving the plate's long edge.
  - The plate sits in a pocket inside the case's right wall. The right side has no
    USB opening at all.
  - The ribbon runs back, along a channel on the inside of the case back, and out
    through an oval hole that the stand covers.
  - From there it follows a short groove between the case and the stand (only from the
    hole to the middle, so the stand's ends stay solid), drops through a
    26 × 12 mm window into the frame (big enough to thread a USB-A or USB-C plug),
    and leaves through an arch at the bottom-centre of the rear
    leg, flat on the desk. Nothing shows from the front or the sides.
- **Cable, frameless style.** A regular 90° USB-C plug goes into a slot on the right
  side, and the cable points backward into the same groove. The glass edge is only
  2.6 mm outside the port, so the plug stays visible from the right side.
- **Footprint.** 132 × 93 mm, 71 mm tall.

## Where the dimensions come from

Every board dimension comes from Waveshare's own STEP assembly
(`ESP32-S3-Touch-LCD-5_Drawing.zip` → `ESP32-S3-Touch-LCD-5_asm.stp`, linked from the
ESP32-S3-Touch-LCD-5 wiki page), cross-checked against the dimension drawing:

| Feature | Value |
|---|---|
| Cover glass | 127.70 × 87.45 mm (87.4 measured), R4, ~1 mm thick at the edge |
| Standoffs | M2.5 brass, 111 × 63 mm pattern, ending 14.0 mm behind the glass front |
| Deepest part | screw-terminal block, 17.0 mm behind the glass front |
| USB-C | right edge (seen from the front), centre 11.2 mm behind the glass front, 0.5 mm below the glass centre |
| BOOT / RESET | side-push buttons on the right edge, 11.9 mm / 20.5 mm below the glass centre |

Checks run on the model (not on a printed part):

- All 732 parts from the STEP sit inside the case with zero overlap. The only parts
  touching it are the four standoffs, on their screw bosses, which is intended. The
  terminal block clears the back by 0.5 mm. Rim style: 0.25 mm glass clearance per side. Frameless: the glass rests on the case edge, and the standoffs stop 0.15 mm short of their bosses so the screws clamp the glass down.
- **Stability:** pressing the top row of the screen tips the unit backward only above
  about 5.7–6.8 N with the rim case (roughly 0.6 kg of finger force; frameless: about
  9.5–11.5 N). Pressing the bottom row cannot tip it forward. Board weight is an estimate (150–200 g).
- All three parts print without supports in the orientation they are exported in.
  Nothing overhangs more than 45°, apart from tiny bridges over the USB slot, the
  pinholes, the wordmark, the stand's screw holes, the cable slot and the cable arch.

**Not yet tested:** nothing has been printed or physically fitted. Do the 15-minute fit
test first.

## Files

Print one set: all `_rim` parts or all `_frameless` parts. The stands differ slightly,
because each one is shaped to its own case.

| File | Print |
|---|---|
| `stl/fit_test_<style>.stl` | The front 5 mm of the case. Print it first. |
| `stl/case_<style>.stl` | Back flat on the bed, front up, as exported. |
| `stl/stand_<style>.stl` | Lying on its side profile, as exported (120 mm tall on the bed). |
| `stl/usb_test_rim.stl` | Right-hand 22 mm strip of the rim case: both right screw bosses, the plug pocket and the start of the ribbon channel. Print it before the full rim case to try your cable. |
| `touchdeck_enclosure.py` | Parametric source. Builds both styles; every number is a named constant. |

## Print settings (starting point for a Neptune 4 Pro)

- Matte PETG or PLA. 0.4 mm nozzle, 0.2 mm layers (0.16 mm gives a nicer case rim).
  4 walls, 15–20 % gyroid. No supports.
- Case: set the seam to "rear" or "aligned" so it lands on the top edge. Ironing the top
  surface is optional; it is only the thin rim.
- Stand: add a 5 mm brim because it stands 120 mm tall on a narrow footprint. Layers run
  across the frame, so the load goes along the layers, which is the strong direction.

## Hardware

- 2 × M2.5 × 8 mm countersunk (ISO 10642 / DIN 7991) for the top standoffs. They sit
  flush under the stand.
- 2 × M2.5 × 10 mm socket head (ISO 4762) for the bottom standoffs, through the stand.
  You need a 2 mm hex key; the access holes are 12 mm deep.
- Both engage about 2.8 mm of thread in the standoffs. If your standoffs are threaded
  all the way through, you can go 2 mm longer. Check before you do.
- **Rim style:** an ultra-low-profile 90° USB-C cable with a flat ribbon (thin plate
  behind the plug, ribbon leaving its long edge).
  - The plug doesn't go all the way into the port, so the head is placed by where its
    outer face ends up when plugged in, measured from the edge of the glass.
  - The pocket takes any slim 90° USB-C head up to 14 mm wide and 9 mm front to back
    whose outer face sits up to 3.5 mm past the glass edge, even about 1 mm off-centre.
    The first cable: head 11.9 × 6.4 × 3.3 mm, outer face 3.0 mm past the glass edge.
    The flat ribbon channel is 9 mm wide.
  - The border around the glass (`WALL`, 5.1 mm) is worked out from `PLUG_REACH` so
    1.2 mm of wall stays outside the pocket.
  - The oval exit hole (17 × 9 mm) passes the plug head turned on its side, and the
    groove on the stand takes up to about 5.8 mm across, which leaves room for the
    joint where the ribbon becomes a round cable.
- **Frameless style:** a 90° USB-C cable where the cable leaves the plug's flat face
  (sold as "up/down angle"). USB-C is reversible, so you can flip it until the cable
  points backward.
  - The groove takes cables up to about 4.6 mm across. Most USB-C cables are 3–4.5 mm.
  - The plug body must fit the 13.4 × 7.4 mm side slot.
- Optional: thin self-adhesive silicone bumper strip under the stand's base so it
  doesn't slide.

## Fit test

**Rim style (`fit_test_rim.stl`).** Lay the board face up and lower the ring over it,
rim up.
- The glass should drop in with no force and almost no play, just below the rim.
- The rim must not cover any lit pixels.
- Too tight or too loose: change `POCKET_W_TRIM` (width) or `POCKET_H_TRIM` (height)
  and regenerate. Fit-test history on the X2D: height −0.4 is good; width −1.0 was a
  little tight, now −0.6.

**Frameless style (`fit_test_frameless.stl`).** Lay the board face down on a cloth.
Set the ring on the back of the glass, the side that faces the bed when printing
facing down.
- It should slip over the LCD module without touching it.
- It should sit flat on the glass with an even, hair-thin overhang of glass all round.
- If it binds on the module or sits off-centre, tell me which side.

## USB test (rim style)

Print `usb_test_rim.stl` back down, like the case. Screw the board's two right-hand
standoffs to it with the M2.5 × 8 countersunk screws, with the strip under the right
edge of the board.
- The cable's plate should slide into the pocket with the ribbon pointing back, toward
  the back of the case, without forcing the plug.
- The ribbon should bend inward along the channel without being pinched.
- If the head doesn't fit, plug the cable into the bare board and measure the head's
  size and how far its outer face sits past the glass edge; set `PLUG_PLATE` and
  `PLUG_REACH`.

## Assembly

1. **Rim style:** from behind the case, push the angled plug through the oval hole in
   the back into the case. Plug it into the board with the ribbon pointing toward the
   back of the case. Lower the board into the case face up, pulling the cable's slack
   out through the hole and laying the ribbon flat in the channel.
   **Frameless style:** drop the board into the case face up, USB-C toward the USB slot.
   The glass rests on the case's front edge.
2. Turn it over onto a soft cloth. Fit the two **top** M2.5 × 8 countersunk screws.
   Tighten gently: they pull the board back against its bosses, which sets the glass
   height.
3. Frameless style only: plug the 90° cable into the side slot, cable pointing back.
4. Lay the cable into the stand:
   - Into the groove on the strut, starting at the exit hole (rim) or the right end
     (frameless).
   - Through the centre opening into the frame. Rim style: thread the far plug through
     the 26 × 12 mm window. Frameless style: push a loop down through the slot.
   - Along the base and out through the arch at the back (rim: 35 × 10 mm notch, a plug head
     passes; it is also open to the desk, so the cable can slide in from below).
5. Set the case onto the stand: bottom edge into the cradle, back on the strut, which
   closes the groove over the cable.
6. Tip the whole unit onto its back. Through the two holes under the base, drive the
   two M2.5 × 10 socket-head screws up through the stand and the case into the bottom
   standoffs.

To take it apart, reverse the steps. With the screws out, the board drops out of the
case face down into your hand. The microSD slot and battery switch are inside, so the
board has to come out to reach them.

## Changing it

Edit the constants at the top of `touchdeck_enclosure.py`, then run:

```sh
uv run --with manifold3d --with numpy --with matplotlib python touchdeck_enclosure.py
```

Useful knobs:

- `ANGLE`: screen angle, default 35°. After changing it, recheck `REAR_REACH` for
  stability.
- `STAND_WIDTH`
- `GLASS_CLEAR`, `GLASS_RECESS`, `POCKET_W_TRIM`, `POCKET_H_TRIM`: rim style glass fit
- `FL_INSET`: how far the frameless case sits inside the glass outline
- `TAPER`: how strongly the sides slope inward (rim: 0, any taper thins the wall
  outside the plug pocket)
- `PLUG_PLATE`, `PLUG_REACH`: rim style, the largest USB head to fit (size, and how far
  its outer face sits past the glass edge when plugged in); the border follows
- `USB_SLOT`: frameless style
- `CABLE_D`: groove size; raise it for a thicker cable
- `CABLE_WINDOW_H`: rim style, height of the window through the strut (12 mm)
- `GROOVE_X`: rim style, where the groove runs across the stand (centre slot to the
  exit hole); the stand's ends stay solid
- `FIT`: clearance between the case and the stand
