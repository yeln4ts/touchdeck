# Case and stand

![TouchDeck in the rim case](../docs/images/touchdeck.png)

A slim case for the board and a separate stand that holds it at 35°. The case screws
onto the stand. In the **rim** style the USB cable is completely hidden: it leaves
through the back of the case and comes out under the back of the stand.

There's also a **frameless** style, where the glass is the whole front and the USB plug
shows on the right side. This guide covers the rim style; the frameless notes are in
[DESIGN.md](DESIGN.md).

| Rim (recommended) | Frameless |
|---|---|
| ![rim](renders/rim_front.png) | ![frameless](renders/frameless_front.png) |

Size on the desk: 138 × 94 mm, 76 mm tall.

## What to print

Print them in this order. All print **without supports**, in the orientation they come
in.

| # | File | Why |
|---|---|---|
| 1 | `stl/fit_test_rim.stl` | Front 5 mm of the case. Checks the screen fits (15 minutes). |
| 2 | `stl/usb_test_rim.stl` | Right side of the case. Checks your USB cable fits. |
| 3 | `stl/case_rim.stl` | The case. |
| 4 | `stl/stand_rim.stl` | The stand. |

## What to buy

- 2 × **M2.5 × 8 mm countersunk** screws (top of the board).
- 2 × **M2.5 × 10 mm socket head** screws (bottom, through the stand), and a 2 mm hex key.
- An **ultra-slim 90° USB-C cable** with a flat ribbon: a thin metal plate behind the plug,
  with a flat cable coming off its long edge. Heads up to 14 × 9 mm fit.
- Optional: a thin rubber strip under the stand so it doesn't slide.

## Print settings (Bambu Lab X2D)

| | Case | Stand |
|---|---|---|
| Layer height | 0.16 mm | 0.2 mm |
| Walls | 3 (wall generator: Arachne) | 4 |
| Top / bottom layers | 5 / 4 | 4 / 4 |
| Infill | 15 % gyroid | 20 % gyroid |
| Ironing | On, topmost surface only (the front border) | Off |
| Supports | Off | Off |
| Brim | None | Optional, 5 mm |

Matte PLA looks best. Put the seam on the case's bottom edge (it sits in the stand).
Keep the same filament and settings as your fit test: the screen pocket was tuned to them.

## Before printing the full case

**Screen fit test.** Lay the board face up and lower the ring over it.
- The glass should drop in without force and with almost no play.
- The border must not cover any lit pixels.

**USB test.** Plug the cable into the board, then screw the test piece under the board's
right edge with the two short screws.
- The plug head should sit in its pocket with the flat cable pointing to the back.
- The flat cable should lie in its channel without being pinched.

If either one doesn't fit, see [DESIGN.md](DESIGN.md#adjusting-the-fit).

## Putting it together

1. From behind the case, push the USB plug through the oval hole in the back (turn it
   sideways to get it through). Plug it into the board, flat cable pointing to the back.
2. Lower the board into the case, screen up. Lay the flat cable in its channel.
3. Turn it over onto a soft cloth. Screw in the two **top** countersunk screws, gently.
4. Lay the cable on the stand: in the groove, through the window in the middle, along the
   base and out through the notch at the back.
5. Set the case on the stand: bottom edge into the lip, back against the stand.
6. Tip it onto its back. Through the two holes under the stand, screw the two socket-head
   screws up into the board.

To take it apart, do the same in reverse. The microSD slot and battery switch are inside,
so the board has to come out to reach them.

## More detail

[DESIGN.md](DESIGN.md) has the measurements, how the cable path works, the frameless
style, and how to change the design.
