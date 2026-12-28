"""TouchDeck enclosure, rev B: "Slate".

Two case styles, same stand concept, all parts support-free:
  rim        the glass sits 0.3 mm below a 2 mm rim that wraps its edges.
  frameless  the glass is the whole front; the case hides behind it, 0.25 mm
             inside the glass outline, and the glass rests on the case edge.
For each style:
  case_<style>.stl      thin tub; the board's own standoffs are screwed to it.
  stand_<style>.stl     open-frame easel, screwed to the case, with a hidden
                        cable path. Printed lying on its side profile.
  fit_test_<style>.stl  the case's front 5 mm only, a quick fit check.

All board numbers come from Waveshare's STEP assembly for the
ESP32-S3-Touch-LCD-5 family (ESP32-S3-Touch-LCD-5_asm.stp, Drawing.zip on the
Waveshare wiki), cross-checked against the dimension drawing.

Coordinates of the case (millimetres):
  x  across the screen, +x = right when facing the screen (USB-C side)
  v  up the screen, 0 = centre of the glass
  z  print height: back of the case on the bed at z=0, front rim at z=T
  w  depth behind the case's front edge = T - z
     (a depth d behind the glass front is at w = d + FRONT)

Run:  uv run --with manifold3d --with numpy --with matplotlib python touchdeck_enclosure.py
"""
from pathlib import Path
import math
import numpy as np
from manifold3d import Manifold, CrossSection, JoinType

OUT = Path(__file__).parent / "stl"

# ---------------------------------------------------------------- board (STEP)
GLASS_W, GLASS_H, GLASS_R = 127.70, 87.45, 4.0   # glass measured 87.4 with calipers: matches the drawing
GLASS_T = 1.9                      # cover glass + touch stack, centre
GLASS_BACK = 0.975                 # glass front -> back of the glass at its outer edge
STANDOFF_DEPTH = 14.0              # glass front -> end of brass standoffs
STANDOFF_X, STANDOFF_V = 55.5, (30.975, -32.025)   # 111 x 63 pattern
DEEPEST = 17.0                     # glass front -> screw-terminal block back
USB_V, USB_DEPTH = -0.49, 11.17    # USB-C centre (v, depth behind glass front)
BTN_V = (-11.85, -20.47)           # BOOT (upper), RESET (lower), side-push
BTN_DEPTH = 11.78

# ---------------------------------------------------------------- case
GLASS_CLEAR = 0.25                 # per side, glass to pocket wall (fit test v1 at 0.35 was a little loose)
GLASS_RECESS = 0.30                # rim stands this far proud of the glass
WALL = None                        # rim border: derived below from the USB head reach
BACK = 1.8
INNER_GAP = 0.5                    # deepest component to inside of back

# printer compensation: fit test v2 designed at 87.95 printed at 88.2 (width was right)
POCKET_H_TRIM = -0.4
# fit test v3: height good, width ~1 mm too wide; v4 at -1.0 was a little tight (one corner)
POCKET_W_TRIM = -0.6
POCKET_W = GLASS_W + 2 * GLASS_CLEAR + POCKET_W_TRIM
POCKET_H = GLASS_H + 2 * GLASS_CLEAR + POCKET_H_TRIM
POCKET_R = GLASS_R + GLASS_CLEAR
INNER_BACK_Z = BACK

# frameless style
FL_INSET = 0.25                    # case edge sits this far inside the glass outline
FL_CAVITY_X = 61.7                 # half-width inside (USB-C body reaches 61.27)
FL_CAVITY_V = (-40.5, 38.7)        # bottom / top inside (touch flex at -39.9, LCD at 37.5)
FL_BOSS_GAP = 0.15                 # bosses stop short so the glass seats on the case edge


def set_style(style):
    """Switch every style-dependent dimension. Call before building parts."""
    global STYLE, FRONT, OUT_W, OUT_H, OUT_R, T, TAPER, TAPER_START, RIM_FILLET, BED_CHAMFER, CABLE_D
    STYLE = style
    if style == "rim":
        FRONT = GLASS_RECESS
        OUT_W, OUT_H, OUT_R = POCKET_W + 2 * WALL, POCKET_H + 2 * WALL, POCKET_R + WALL
        # straight sides: any taper eats into the wall outside the hidden USB plug pocket
        TAPER, TAPER_START, RIM_FILLET, BED_CHAMFER = 0.0, 9.5, 1.4, 0.6
        CABLE_D = 6.0                  # room for the flat ribbon and its moulded joint
    elif style == "frameless":
        FRONT = -GLASS_BACK
        OUT_W, OUT_H, OUT_R = GLASS_W - 2 * FL_INSET, GLASS_H - 2 * FL_INSET, GLASS_R - FL_INSET
        TAPER, RIM_FILLET, BED_CHAMFER = 0.0, 0.5, 1.2
        CABLE_D = 4.8                  # round cable from a 90-degree plug outside the case
    else:
        raise ValueError(style)
    T = FRONT + DEEPEST + INNER_GAP + BACK            # case thickness
    if style == "frameless":
        TAPER_START = T

USB_SLOT = (13.4, 7.4)             # frameless: opening for the plug overmould (v, w)
# rim: ultra-low-profile 90-degree USB-C (thin metal plate behind the plug, flat ribbon
# leaving its long edge). The plate hides inside the right wall, the ribbon runs back,
# along a channel inside the back, and out through a hole behind the stand.
# The pocket is an envelope: any slim 90-degree head up to these sizes fits (first cable,
# measured: 11.9 wide x 6.4 front-to-back x 3.3 thick; up to ~1 mm off-centre still fits)
PLUG_PLATE = (14.0, 9.0)           # max plate size (v = width along the board edge, depth = front-to-back)
# The plug does not go fully into the port: place the head by where its OUTER face ends up,
# measured from the glass edge with the cable plugged in (first cable: 3.0 mm)
PLUG_REACH = 3.5                   # max distance, glass edge -> outer face of the head
SIDE_WALL_MIN = 1.2                # plastic left outside the head pocket
WALL = math.ceil((GLASS_W / 2 + PLUG_REACH + 0.3 + SIDE_WALL_MIN - POCKET_W / 2) * 10) / 10
PLUG_CLEAR = 0.3
RIBBON_W = 9.0                     # channel width (v) for the ribbon (most are 5-8 mm)
RIBBON_RECESS = 0.8                # channel sunk this far into the back plate
RIBBON_X0 = 43.0                   # channel runs from here to the plug pocket
BACK_EXIT = (17.0, 9.0)            # stadium hole in the back (x, v): passes the largest head, turned
BACK_EXIT_X = 50.0
GROOVE_X = (-8.0, 52.0)            # rim: groove span across the stand (x); exit hole spans 43..57
USB_TEST_X0 = 40.0                 # usb_test_rim.stl: case strip from here to the right edge
PIN_D = 1.8                        # BOOT / RESET pin holes
SCREW_CLEAR, CSK_D = 2.8, 5.0      # M2.5 countersunk
BOSS_D = 6.5

# ---------------------------------------------------------------- stand
ANGLE = 35.0                       # screen angle from the desk
STAND_WIDTH = 120.0                # wide enough for the strut to carry the four screws
STAND_T = 4.2                      # frame thickness
STAND_R = 9.0                      # outer corner radius of the frame
SEAT_T = 4.0                       # material under the case's bottom edge
SEAT_LIP = 6.0                     # seat reaches to this depth behind the rim
TOP_V = 34.0                       # strut top contact on the case back (above the top button row)
REAR_REACH = 80.0                  # rear foot, desk distance behind the back-bottom edge
FIT = 0.25                         # case-to-seat clearance
STAND_FILLET = 5.0
# stand fixing: the bottom pair of board screws are M2.5 x 10 socket heads that go
# through the strut and the case back into the standoffs (board, case and stand in
# one stack). The top pair stay M2.5 x 8 countersunk, flush under the strut.
STAND_SCREW_FLOOR = 1.6            # strut material left under the screw head
STAND_HEAD_D = 5.6                 # counterbore / driver access for an M2.5 socket head
# cable: 90-degree USB-C plug, cable runs back, then in a groove under the case
CABLE_D = 4.8                      # groove diameter, set per style in set_style()
RIB_CS = GROOVE_C = None           # set by stand()
CABLE_SLOT_LEN = 26.0              # opening from the groove down into the frame
CABLE_WINDOW_H = 12.0              # rim: window height up the strut, passes a USB-A/C plug head
CABLE_EXIT = 7.0                   # arch at the back of the base for the cable
CABLE_EXIT_RIM = (35.0, 10.0)      # rim: trapezoid notch, width at the desk x height (plug head passes)

SEG = 96


def union_all(ms):
    from functools import reduce
    return reduce(lambda a, b: a + b, ms)


def rrect(w, h, r):
    r = max(r, 0.01)
    return CrossSection.square((w - 2 * r, h - 2 * r), center=True).offset(
        r, JoinType.Round, quality=SEG)


def outer_inset(w):
    """Horizontal inset of the outer skin at depth w behind the rim."""
    d = 0.0
    if w > TAPER_START and TAPER > 0:
        d += TAPER * (w - TAPER_START) / (T - TAPER_START)
    if w < RIM_FILLET:                          # rounded front edge
        d += RIM_FILLET - math.sqrt(max(RIM_FILLET**2 - (RIM_FILLET - w)**2, 0))
    if w > T - BED_CHAMFER:
        d += w - (T - BED_CHAMFER)
    return d


def inner_inset(w):
    return TAPER * (w - TAPER_START) / (T - TAPER_START) if w > TAPER_START else 0.0


def lofted(inset_fn, w0, w1, w, h, r, n=40):
    """Convex hull of rounded-rect slices, z = T - w."""
    ws = sorted(set(np.linspace(w0, w1, n).tolist() + [TAPER_START, RIM_FILLET * .5]))
    ws = [x for x in ws if w0 <= x <= w1]
    slices = []
    for x in ws:
        d = inset_fn(x)
        slices.append(rrect(w - 2 * d, h - 2 * d, max(r - d, 0.3))
                      .extrude(0.01).translate((0, 0, T - x - 0.005)))
    return Manifold.batch_hull(slices)


def side_cut(v, w, size_v, size_w, x_from):
    """Stadium hole through the right-hand wall, axis along +x."""
    r = min(size_v, size_w) / 2
    prof = rrect(size_v, size_w, r - 0.01)            # in (v, w)
    m = prof.extrude(20)                              # along local z
    # local (X=v, Y=w, Z=x) -> world (x, v, z=T-w)
    m = m.transform(np.array([[0, 0, 1, x_from], [1, 0, 0, v], [0, -1, 0, T - w]], float))
    return m


def _box_w(x0, x1, v0, v1, w0, w1):
    """Axis box in case coords given depth range w (behind the rim), z = T - w."""
    return Manifold.cube((x1 - x0, v1 - v0, w1 - w0)).translate((x0, v0, T - w1))


def hidden_usb_cuts():
    usb_w = FRONT + USB_DEPTH
    port_x = 61.27
    pv, pd = PLUG_PLATE
    c = PLUG_CLEAR
    x_out = GLASS_W / 2 + PLUG_REACH + c
    plate_back = usb_w + pd / 2 + c
    cuts = [
        # plate pocket inside the right wall (open to the cavity)
        _box_w(55.0, x_out, USB_V - pv / 2 - c, USB_V + pv / 2 + c, usb_w - pd / 2 - c, plate_back),
        # 45-degree roof over the part that reaches past the glass pocket wall (prints face up:
        # without it that strip is a flat ledge hanging in the air)
        Manifold.batch_hull([
            _box_w(55.0, x_out, USB_V - pv / 2 - c, USB_V + pv / 2 + c, usb_w - pd / 2 - c, usb_w - pd / 2 - c + 0.01),
            _box_w(55.0, POCKET_W / 2 - 0.3, USB_V - pv / 2 - c, USB_V + pv / 2 + c,
                   usb_w - pd / 2 - c - (x_out - POCKET_W / 2 + 0.3), usb_w - pd / 2 - c - (x_out - POCKET_W / 2 + 0.3) + 0.01)]),
        # ribbon: behind the plate, then along the inside of the back
        _box_w(RIBBON_X0, x_out - 0.8, USB_V - RIBBON_W / 2, USB_V + RIBBON_W / 2,
               plate_back - 0.01, T - BACK + RIBBON_RECESS),
    ]
    # exit hole through the back, behind the stand's strut
    ex, ev = BACK_EXIT
    cuts.append(rrect(ex, ev, ev / 2 - 0.01).translate((BACK_EXIT_X, USB_V)).extrude(BACK + 2).translate((0, 0, -1)))
    return cuts


def case(front_only=None):
    outer = lofted(outer_inset, 0, T, OUT_W, OUT_H, OUT_R, n=60)
    cav_bottom = T - INNER_BACK_Z
    if STYLE == "rim":
        inner = lofted(inner_inset, 0, cav_bottom, POCKET_W, POCKET_H, POCKET_R, n=24)
        lead = rrect(POCKET_W + 0.8, POCKET_H + 0.8, POCKET_R + 0.4).extrude(0.01).translate((0, 0, T + 0.2))
        # lead-in, pinned to the geometry of the fit-tested v2 pocket (hull to w = 7)
        inner = inner + Manifold.batch_hull([lead,
                                             rrect(POCKET_W, POCKET_H, POCKET_R).extrude(0.01).translate((0, 0, T - 0.4)),
                                             rrect(POCKET_W, POCKET_H, POCKET_R).extrude(0.01).translate((0, 0, T - 7.0))])
        boss_top_w = FRONT + STANDOFF_DEPTH
    else:
        v0, v1 = FL_CAVITY_V
        inner = (rrect(2 * FL_CAVITY_X, v1 - v0, 3.0).translate((0, (v0 + v1) / 2))
                 .extrude(T + 1 - INNER_BACK_Z).translate((0, 0, INNER_BACK_Z)))
        boss_top_w = FRONT + STANDOFF_DEPTH + FL_BOSS_GAP
    body = outer - inner

    # bosses meeting the brass standoffs
    bosses = []
    for sx in (-1, 1):
        for v in STANDOFF_V:
            b = Manifold.cylinder(T - boss_top_w - 0.5, BOSS_D / 2, BOSS_D / 2, SEG).translate(
                (sx * STANDOFF_X, v, 0.5))
            # small fillet at the base, printed as a cone
            b += Manifold.cylinder(1.6, BOSS_D / 2 + 1.6, BOSS_D / 2, SEG).translate(
                (sx * STANDOFF_X, v, INNER_BACK_Z - 0.01))
            bosses.append(b)
    body += union_all(bosses)

    cuts = []
    for sx in (-1, 1):
        for v in STANDOFF_V:
            p = (sx * STANDOFF_X, v)
            cuts.append(Manifold.cylinder(T, SCREW_CLEAR / 2, SCREW_CLEAR / 2, SEG).translate((*p, -1)))
            # 90 degree countersink on the bed face, head sits 0.2 below flush
            cuts.append(Manifold.cylinder(CSK_D / 2 + 0.2, CSK_D / 2 + 0.2, 0, SEG)
                        .translate((*p, -0.2)))
    # USB-C, right side
    if STYLE == "frameless":
        cuts.append(side_cut(USB_V, FRONT + USB_DEPTH, *USB_SLOT, x_from=OUT_W / 2 - 9))
    else:
        cuts.extend(hidden_usb_cuts())
    for v in BTN_V:
        cuts.append(Manifold.cylinder(20, PIN_D / 2, PIN_D / 2, 32)
                    .transform(np.array([[0, 0, 1, OUT_W / 2 - 8], [1, 0, 0, v],
                                         [0, 1, 0, T - FRONT - BTN_DEPTH]], float)))
    body -= union_all([c for c in cuts if c is not None])

    if front_only:
        body = body ^ Manifold.cube((300, 300, front_only)).translate((-150, -150, T - front_only))
        body = body.translate((0, 0, -(T - front_only)))
    return body


def wordmark_cs(text="touchdeck", height=4.0):
    """Text outline, centred on the origin, cap-to-descender height = height."""
    from matplotlib.textpath import TextPath
    from matplotlib.font_manager import FontProperties
    fp = FontProperties(fname="/usr/share/fonts/liberation/LiberationSans-Bold.ttf")
    tp = TextPath((0, 0), text, size=10, prop=fp)
    polys = [p for p in tp.to_polygons(closed_only=True) if len(p) > 2]
    pts = np.vstack(polys)
    k = height / (pts[:, 1].max() - pts[:, 1].min())
    cx, cy = (pts[:, 0].max() + pts[:, 0].min()) / 2, (pts[:, 1].max() + pts[:, 1].min()) / 2
    return CrossSection.even_odd([[((x - cx) * k, (y - cy) * k) for x, y in p[:-1]] for p in polys])


# ---------------------------------------------------------------- stand
def case_side_profile():
    """Case outline in its own side section (v, w), w behind the rim."""
    ws = np.linspace(0, T, 80)
    half = OUT_H / 2
    top = [(half - outer_inset(w), w) for w in ws]
    bot = [(-(half - outer_inset(w)), w) for w in ws[::-1]]
    return CrossSection([top + bot])


FLOAT = 5.0                        # case's lowest point above the desk


def case_pose():
    """Case side-section (v, w) -> world (y, z) with the desk at z = 0."""
    a = math.radians(ANGLE)
    c, s = math.cos(a), math.sin(a)
    prof = np.array(case_side_profile().to_polygons()[0])
    z_raw = prof[:, 0] * s - prof[:, 1] * c
    z0 = FLOAT - z_raw.min()

    def world(v, w):
        return np.array([v * c + w * s, v * s - w * c + z0])
    M2 = np.array([[c, s, 0], [s, -c, z0]], float)    # CrossSection transform
    return c, s, z0, world, M2


def stroke(p, q, t):
    """2D bar of width t from p to q with round ends."""
    return CrossSection.batch_hull([CrossSection.circle(t / 2, SEG).translate(tuple(p)),
                                    CrossSection.circle(t / 2, SEG).translate(tuple(q))])


def stand():
    c, s, z0, world, M2 = case_pose()
    half = OUT_H / 2
    t = STAND_T
    case_fit = case_side_profile().offset(FIT, JoinType.Round, quality=SEG)

    # band hugging the case's bottom edge and back, in case coords (v, w)
    hug = case_fit.offset(t, JoinType.Round, quality=SEG) - case_fit
    win = (CrossSection.square((40, T + 20 - SEAT_LIP)).translate((-half - 30, SEAT_LIP)) +
           CrossSection.square((half + 30 - 8, 30)).translate((-half - 30, T - 0.5)))
    hug = (hug ^ win).transform(M2)
    # desk level = lowest point of that band
    desk = hug.bounds()[1]
    hug = hug.translate((0, -desk))
    sh = lambda p: np.array([p[0], p[1] - desk])

    B = sh(world(TOP_V, T + FIT + t / 2))
    front = hug.bounds()[0] + t / 2
    back_bottom = sh(world(-(half - TAPER), T))
    C = np.array([back_bottom[0] + REAR_REACH, t / 2])
    strut0 = sh(world(-half + 4, T + FIT + t / 2))
    F = np.array([front, t / 2])
    nose = CrossSection.batch_hull([hug ^ CrossSection.square((14, 200)).translate((front - t / 2, -1)),
                                    CrossSection.circle(t / 2, SEG).translate(tuple(F))])
    prof = hug + nose + stroke(strut0, B, t) + stroke(B, C, t) + stroke(F, C, t)
    # fillet the inside corners, then make sure the case still drops in
    prof = prof.offset(STAND_FILLET, JoinType.Round, quality=SEG).offset(-STAND_FILLET, JoinType.Round, quality=SEG)
    prof = prof - case_fit.transform(M2).translate((0, -desk))
    # cable groove along the strut face (at the USB height), with a rib behind it
    g = sh(world(USB_V, T + FIT + CABLE_D / 2))
    ribbed = prof + CrossSection.circle(CABLE_D / 2 + 2.2, SEG).translate(tuple(g))
    ribbed = ribbed.offset(2.0, JoinType.Round, quality=SEG).offset(-2.0, JoinType.Round, quality=SEG)
    ribbed = ribbed - case_fit.transform(M2).translate((0, -desk))
    clean = lambda cs: (cs.offset(-0.6, JoinType.Round, quality=SEG).offset(0.6, JoinType.Round, quality=SEG)
                        ^ CrossSection.square((1000, 1000)).translate((-500, 0)))    # flat on the desk
    global RIB_CS, GROOVE_C
    GROOVE_C = g
    if STYLE == "frameless":     # cable enters from the right end: rib and groove run the full width
        prof = clean(ribbed - CrossSection.circle(CABLE_D / 2, SEG).translate(tuple(g)))
        RIB_CS = None
    else:                        # rim: rib and groove only where the cable runs (see stand_print)
        prof = clean(prof)
        near = CrossSection.circle(CABLE_D / 2 + 2.2 + 3.0, SEG).translate(tuple(g))
        # overlap the plain profile by 0.3 mm so the union is one clean solid
        RIB_CS = (clean(ribbed) - prof).offset(0.3, JoinType.Round, quality=SEG) ^ clean(ribbed) ^ near
    return prof, (world, z0 - desk, B, C)


WORDMARK_DEPTH = 0.5


def stand_print():
    """Stand as printed: lying on its side profile, extruded along +z."""
    prof, (world, z0, B, C) = stand()
    m = prof.extrude(STAND_WIDTH)
    m = m - stand_cuts(world, z0, C)
    if STYLE == "rim":
        # rib and groove only from the case's exit hole to the centre slot; the ends stay plain
        g = GROOVE_C
        x0, x1 = GROOVE_X
        r = CABLE_D / 2
        W2 = STAND_WIDTH / 2
        TAPER_L = 5.0                                    # rib ends taper toward the groove axis
        rib_c = RIB_CS.translate((-g[0], -g[1]))
        rib = (rib_c.extrude(x1 + r - x0).translate((0, 0, x0)) +
               rib_c.extrude(TAPER_L, scale_top=(0.01, 0.01)).translate((0, 0, x1 + r)) +
               rib_c.extrude(TAPER_L, scale_top=(0.01, 0.01)).mirror((0, 0, 1)).translate((0, 0, x0)))
        core = (Manifold.cylinder(x1 - x0, r, r, SEG).translate((0, 0, x0)) +
                # 45-degree cone roof at the top end, so it prints without a bridge
                Manifold.cylinder(r, r, 0.01, SEG).translate((0, 0, x1)))
        # open the channel toward the case (a U, not a tunnel), so the cable lays in from the face
        a = math.radians(ANGLE)
        to_case = np.array([-math.sin(a), math.cos(a)])            # direction of decreasing w
        k = r + 2.0
        groove = Manifold.batch_hull([core, core.translate((to_case[0] * k, to_case[1] * k, 0))])
        m = m + (rib - groove).translate((g[0], g[1], W2)) ^ Manifold.cube((1000, 1000, STAND_WIDTH)).translate((-500, -500, 0))
        m = m - groove.translate((g[0], g[1], W2))
        m = m - stand_cuts(world, z0, C)                 # re-cut the centre slot through the new rib
    try:
        txt = wordmark_cs()
    except ImportError:
        return m
    # deboss on the outer face of the rear leg, reading left-to-right from behind
    u = (B - C) / np.linalg.norm(B - C)               # up the leg
    n = np.array([u[1], -u[0]])                       # outward (away from the frame)
    if n[0] < 0:
        n = -n
    mid = (B + C) / 2 + n * STAND_T / 2
    cut = txt.extrude(WORDMARK_DEPTH + 0.3).translate((0, 0, -0.3))   # local z = depth into the leg
    # local (gx, gy, gz) -> print (X, Y, Z): along -Z, up the leg, into the leg
    M = np.array([[0, u[0], -n[0], mid[0]],
                  [0, u[1], -n[1], mid[1]],
                  [-1, 0, 0, STAND_WIDTH / 2]], float)
    return m - cut.transform(M)


def _along(p, d, start, length, r, zc):
    """Cylinder in print coords: axis in the profile plane from p along d."""
    cyl = Manifold.cylinder(length, r, r, 48)                 # along +z
    ex = np.array([-d[1], d[0], 0.0]); ez = np.array([d[0], d[1], 0.0]); ey = np.cross(ez, ex)
    o = np.array([p[0], p[1], zc]) + ez * start
    return cyl.transform(np.column_stack([ex, ey, ez, o]))


def stand_cuts(world, z0, C):
    a = math.radians(ANGLE)
    c, s = math.cos(a), math.sin(a)
    d = np.array([s, -c])                                  # away from the case, down and back
    W2 = STAND_WIDTH / 2
    cuts = []
    # world() here already includes the desk shift (z0 returned by stand())
    pt = lambda v, w: np.array([v * c + w * s, v * s - w * c + z0])
    for v in STANDOFF_V[1:]:          # bottom pair only: driven from under the base, out of sight
        p = pt(v, T + FIT)
        for sx in (-1, 1):
            zc = W2 + sx * STANDOFF_X
            cuts.append(_along(p, d, -1, STAND_SCREW_FLOOR + 1.01, SCREW_CLEAR / 2, zc))
            cuts.append(_along(p, d, STAND_SCREW_FLOOR, 300, STAND_HEAD_D / 2, zc))
    # slot from the groove down into the frame, centred
    g0 = pt(USB_V, T + FIT + CABLE_D / 2)
    sw = CABLE_WINDOW_H if STYLE == "rim" else CABLE_D       # rim: the far plug must thread through
    s0 = CABLE_D / 2 + 1.0 if STYLE == "rim" else 0.0        # rim: open the window right up to the strut face
    slot = CrossSection.square((sw, 14 + s0)).translate((-sw / 2, -s0))       # local (across, along d)
    R = np.array([[c, s], [s, -c]])                                           # local (v, w) -> profile
    sl = slot.transform(np.array([[R[0, 0], R[0, 1], g0[0]], [R[1, 0], R[1, 1], g0[1]]]))
    cuts.append(sl.extrude(CABLE_SLOT_LEN).translate((0, 0, W2 - CABLE_SLOT_LEN / 2)))
    if STYLE == "rim":
        # peaked 45-degree roof on the window's top end (printed on its side), no flat bridge
        ridge = CrossSection.square((0.2, 14 + s0)).translate((-0.1, -s0))
        rg = ridge.transform(np.array([[R[0, 0], R[0, 1], g0[0]], [R[1, 0], R[1, 1], g0[1]]]))
        top = W2 + CABLE_SLOT_LEN / 2
        cuts.append(Manifold.batch_hull([sl.extrude(0.01).translate((0, 0, top - 0.01)),
                                         rg.extrude(0.01).translate((0, 0, top + sw / 2 - 0.1))]))
    # arch through the rear foot, open to the desk
    e = CABLE_EXIT
    if STYLE == "rim":
        # big enough to thread a USB-A/USB-C plug head (16 x 8 mm passes); 45-degree sides
        # no straight sides: printed on its side, any vertical wall here becomes a flat ledge
        # hanging off the open bottom face (Bambu Studio: "floating cantilever")
        aw, ah = CABLE_EXIT_RIM
        arch = CrossSection([[(-aw / 2 - 1, -1), (aw / 2 + 1, -1),
                              (aw / 2 - ah, ah), (-aw / 2 + ah, ah)]])
    else:
        arch = (CrossSection.square((e, e / 2)).translate((-e / 2, -1)) +
                CrossSection.circle(e / 2, SEG).translate((0, e / 2 - 1)))
    # arch profile lives in (x across, z up); extrude along the desk (profile X)
    am = arch.extrude(30).transform(np.array([[0, 0, 1, C[0] - 18], [0, 1, 0, 0], [1, 0, 0, W2]], float))
    cuts.append(am)
    return union_all(cuts)


def stand_solid():
    """Stand posed on the desk (world x across, y back, z up) for previews."""
    m = stand_print()
    return m.transform(np.array([[0, 0, 1, -STAND_WIDTH / 2], [1, 0, 0, 0], [0, 1, 0, 0]], float)), None


def case_in_world(case_m, world, z0):
    """Pose the printed case on the stand for previews."""
    a = math.radians(ANGLE)
    c, s = math.cos(a), math.sin(a)
    # case local: (x, v, z) with w = T - z. world: (x, y, z) = (x, v c + w s, v s - w c - desk)
    M = np.array([[1, 0, 0, 0],
                  [0, c, -s, T * s],
                  [0, s, c, -T * c + z0]], float)
    return case_m.transform(M), M


def write_stl(m, path):
    mesh = m.to_mesh()
    P = np.asarray(mesh.vert_properties)[:, :3].astype(np.float32)
    F = np.asarray(mesh.tri_verts)
    tri = P[F]
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    n /= np.maximum(np.linalg.norm(n, axis=1), 1e-12)[:, None]
    rec = np.zeros(len(F), dtype=[("n", "<f4", 3), ("v", "<f4", (3, 3)), ("a", "<u2")])
    rec["n"], rec["v"] = n, tri
    with open(path, "wb") as f:
        f.write(b"TouchDeck rev B".ljust(80, b" "))
        f.write(np.uint32(len(F)).tobytes())
        f.write(rec.tobytes())


set_style("rim")

if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    for style in ("rim", "frameless"):
        set_style(style)
        cm = case()
        sp = stand_print()
        ft = case(front_only=5.0)
        parts = [(f"case_{style}", cm), (f"stand_{style}", sp), (f"fit_test_{style}", ft)]
        if style == "rim":
            # right-hand strip: both right screw bosses, plug pocket, ribbon channel
            parts.append(("usb_test_rim", cm ^ Manifold.cube((30, 120, 40)).translate((USB_TEST_X0, -60, -5))))
        for name, m in parts:
            write_stl(m, OUT / f"{name}.stl")
            b = m.bounding_box()
            print(f"{name:19s} {b[3]-b[0]:6.1f} x {b[4]-b[1]:6.1f} x {b[5]-b[2]:6.1f} mm  "
                  f"{m.volume()/1000:6.1f} cm3  genus {m.genus()}  parts {len(m.decompose())}")
