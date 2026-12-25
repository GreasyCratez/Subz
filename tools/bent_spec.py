"""bent_spec.py - Subz's BENT page: the frequency divider's card after a circuit bender got to it (drawn by
tools/bent_board.py, the family's shared board; this file only says what is on Subz's board).

A subharmonic synthesizer as we imagine it: the band filter (U1), the comparator that finds the zero crossings (U2), the
divide-by-two flip-flop (U3), the gain cell that gives the new wave the loudness of the band (U4) and the output stage with its
speaker plug (J3). The bends:
  SKIP    a loose wire on the clock input                    -> the divider misses counts, the note stumbles
  LEAK    a wire round the smoothing after the divider       -> the raw square comes through
  DROOP   the supply capacitor is gone                       -> every note sinks while it rings
  MAINS   the transformer moved beside the comparator        -> the divider is dragged towards 30 Hz
  RATTLE  the cone plays loose in its cage                   -> a buzz at every turning point
  WOBBLE  a light cell on the gain cell                      -> the sub swells and sinks
  CHIP    three dividers to choose from: TWO / THREE / SWAP  -> an octave, a twelfth, or in turns
  BEND    the toggle that switches all of it in (down = the stock synthesizer)
Walnut solder mask, an anglerfish in the copper (it carries a light where it is deepest), REV GC-133.

Q-Links in COLUMNS: left Skip, Leak, Droop, Mains; right Rattle, Wobble, Chip, BEND. The two-column layout, the mask and the
fish are registered here at import, so bent_board.py stays byte-identical to the family's master.
"""

import math

import bent_board as bb

# ---- Subz's own mask and mascot (added to the shared board's tables at import)
bb.MASKS.setdefault("walnut", dict(sub=(38, 22, 14), pour=(74, 44, 28), hi=(92, 57, 37), hi2=(120, 78, 52),
                                 hatch=(108, 68, 45), panel=(26, 15, 9), line=(248, 230, 206), dim=(232, 206, 176),
                                 edge=(20, 11, 7), bevel=(110, 70, 46)))

_mascot_mask = bb.mascot_mask


def _fish_mask(kind, x, y, s=1.0):
    """An anglerfish: a round, grumpy deep-sea fish with a lamp on a rod over its teeth."""
    if kind != "anglerfish":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image, ImageDraw
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    extras, dots = [], []

    def T(px, py):
        return (x + px * s, y + py * s)

    def ell(cx, cy, rx, ry, fill=255):
        (ax, ay) = T(cx, cy)
        bb._ell(d, ax, ay, rx * s, ry * s, fill)

    def poly(points, fill=255):
        d.polygon(bb.pts([T(*q) for q in points]), fill=fill)

    def curve(*p, n=28):
        return bb.bezier(*p, n)

    # the body: a fat drop, the tail stalk and a ragged tail
    back = curve((18, 128), (34, 58), (120, 40), (196, 92)) + curve((196, 92), (214, 104), (226, 110), (240, 112), n=10)
    belly = curve((240, 142), (222, 146), (206, 156), (190, 172), n=10) + curve((190, 172), (140, 228), (52, 226), (26, 176))
    poly(back + belly)
    poly([(236, 110), (288, 74), (274, 104), (296, 112), (276, 126), (298, 146), (272, 146), (284, 178), (236, 144)])
    # fins
    poly([(112, 58), (128, 22), (140, 50), (156, 28), (164, 58), (182, 46), (186, 84), (120, 72)])
    poly([(120, 206), (112, 238), (134, 224), (146, 240), (160, 200)])
    # the rod and the lamp
    rod = curve((84, 62), (74, 6), (24, -14), (-14, 26))
    for (ax, ay), (cx, cy) in zip(rod, rod[1:]):
        for t in (0, 0.33, 0.66):
            ell(ax + (cx - ax) * t, ay + (cy - ay) * t, 3.4, 3.4)
    ell(-18, 38, 17, 17)
    ell(-18, 38, 11, 11, 0)
    ell(-18, 38, 6, 6)
    for k in range(8):
        a = math.radians(45 * k + 12)
        poly([(-18 + math.cos(a - 0.09) * 23, 38 + math.sin(a - 0.09) * 23), (-18 + math.cos(a) * 34, 38 + math.sin(a) * 34), (-18 + math.cos(a + 0.09) * 23, 38 + math.sin(a + 0.09) * 23)])
    # the mouth: a wide underbite, needles both ways
    jaw = curve((14, 146), (44, 176), (92, 178), (130, 138))
    lip = curve((130, 138), (96, 150), (54, 148), (20, 132))
    poly(jaw + lip, 0)
    for k in range(6):
        x0 = 30 + k * 16
        up = 138 + 9 * math.sin((k + 0.6) * 0.55)
        poly([(x0, up), (x0 + 9, up + 1), (x0 + 5, up + 21)])
        lo = 160 + 9 * math.sin((k + 0.9) * 0.6)
        poly([(x0 + 6, lo + 4), (x0 + 15, lo + 4), (x0 + 10, lo - 17)])
    # the eye, not amused
    ell(80, 100, 17, 17, 0)
    ell(76, 103, 8, 8)
    poly([(58, 84), (100, 80), (100, 92), (60, 96)])
    # gill and side line
    for q in (((146, 104), (160, 122), (160, 146), (146, 166)), ((158, 108), (172, 124), (172, 146), (160, 162))):
        extras.append((bb.bezier(*[T(*p) for p in q], 24), 2.4))
    for q in (((-30, 96), (-34, 112), (-26, 120), (-30, 136)), ((-8, 170), (-12, 184), (-4, 192), (-8, 206))):      # bubbles' trail
        extras.append((bb.bezier(*[T(*p) for p in q], 20), 1.8))
    return m, extras, dots


bb.mascot_mask = _fish_mask

# ---- the two-column layout (registered into the shared board at import) --------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_control_layout = bb.control_layout


def _finger_high(ctl, row, col):
    """The three Chip keys 50 px high (the shared board draws 40, too low for a finger)."""
    out = _control_layout(ctl, row, col)
    for w in out:
        if w["kind"] == "bseg":
            w["y"] -= 6
            w["h"] = 50
    return out


bb.control_layout = _finger_high
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -------------------------------------------------------------------------------------------------
U1 = (470, 108)          # band filter
U2 = (670, 108)          # comparator (MAINS sits beside it)
T1 = (850, 112)          # the transformer that was moved
U3 = (500, 300)          # the divider (SKIP, CHIP)
JQ = (846, 312)          # divider pick
C9 = (420, 440)          # supply capacitor (DROOP)
U4 = (640, 452)          # gain cell (WOBBLE)
LDR = (742, 470)         # its light cell
J3 = (850, 446)          # speaker plug (RATTLE)


def parts(d, lyr):
    _ = lyr
    bb.dip(d, U1[0], U1[1], 14, 140, 54, ["40-112 HZ", "FILTER"], print_size=14)
    bb.silk_text(d, (U1[0] - 70, U1[1] - 64), "U1", 14)
    bb.dip(d, U2[0], U2[1], 8, 86, 48, ["ZERO X"], print_size=14)
    bb.silk_text(d, (U2[0] - 42, U2[1] - 62), "U2", 14)
    bb.silk_rect(d, (T1[0] - 48, T1[1] - 36, T1[0] + 48, T1[1] + 36), r=5)
    bb.film_box(d, T1[0], T1[1], 64, 48, "60 HZ")
    bb.silk_text(d, (T1[0] - 46, T1[1] + 42), "T1  MAINS", 12)
    bb.dip(d, U3[0], U3[1], 16, 150, 56, ["DIVIDE", "BY 2"], print_size=14)
    bb.silk_text(d, (U3[0] - 76, U3[1] - 66), "U3", 14)
    for k in range(3):                                      # the divider pads
        bb.silk_rect(d, (JQ[0] - 34 + k * 34 - 12, JQ[1] - 10, JQ[0] - 34 + k * 34 + 12, JQ[1] + 10), r=3)
    bb.silk_text(d, (JQ[0] - 54, JQ[1] + 16), "JP1  DIVIDER", 12)
    bb.dip(d, U4[0], U4[1], 14, 130, 54, ["GAIN CELL"], print_size=14)
    bb.silk_text(d, (U4[0] - 66, U4[1] - 64), "U4", 14)
    bb.led(d, LDR[0], LDR[1], 9, (240, 160, 40))
    bb.silk_text(d, (LDR[0] - 18, LDR[1] + 18), "LDR", 12)
    bb.silk_rect(d, (J3[0] - 32, J3[1] - 24, J3[0] + 32, J3[1] + 24), r=6)
    for k in (-14, 14):
        bb.solder_joint(d, J3[0] + k, J3[1], 6.0)
    bb.silk_text(d, (J3[0] - 40, J3[1] + 30), "J3  SPEAKER", 12)
    bb.electrolytic(d, C9[0], C9[1], 17, "C9 470u")
    bb.led(d, 384, 226, 9, (230, 60, 40))
    bb.silk_text(d, (362, 242), "D1  SUB", 12)
    bb.film_box(d, 562, 34, 34, 18, "u22")
    bb.resistor(d, 360, 430, 548)
    bb.silk_text(d, (388, 520), "R7", 13)


def _left(name, k, to):
    return dict(kind="knob", param=name, name=name, pad_dx=LPAD, to=to, path=bb.route_hv(lpad(k), to))


def _right(name, k, to):
    return dict(kind="knob", param=name, name=name, pad_dx=RPAD, to=to, path=bb.route_hv(rpad(k), to))


SPEC = dict(
    mask="walnut",
    title="SUBZ",
    rev="REV GC-133",
    mascot=("anglerfish", 590, 164, 0.86),
    seed=133,
    top=[_left("Skip", 0, (U3[0] - 60, U3[1] - 26)), _left("Leak", 1, (U3[0] - 60, U3[1] + 26)),
         _left("Droop", 2, (C9[0] + 4, C9[1] - 18)), _left("Mains", 3, (450, 548))],
    bottom=[_right("Rattle", 0, (T1[0] + 34, T1[1] - 20)), _right("Wobble", 1, (JQ[0] + 34, JQ[1] - 10)),
            dict(kind="seg", param="Chip", name="Chip", options=["Two", "Three", "Swap"]),
            dict(kind="toggle", param="Bend", name="BEND")],
    traces=[
        [(U1[0] + 70, U1[1]), (U2[0] - 43, U2[1])],                                   # filter -> comparator
        [(U2[0] - 10, U2[1] + 24), (U3[0] + 60, U3[1] - 28)],                         # crossings -> divider
        [(U3[0] + 76, U3[1]), (JQ[0] - 50, JQ[1])],
        [(U3[0], U3[1] + 28), (U4[0] - 40, U4[1] - 28)],                              # divider -> gain cell
        [(U1[0] - 20, U1[1] + 28), (U3[0] - 20, U3[1] - 28)],                         # loudness of the band
        [(U4[0] + 66, U4[1] - 8), (J3[0] - 32, J3[1] - 8)],                           # out
    ],
    parts=parts,
    tape=[(372, 484, 70, 20, -8, 133)],
    wires=[
        ((T1[0] - 30, T1[1] + 24), (800, 210), (730, 190), (U2[0] + 30, U2[1] + 24), (226, 60, 60)),               # MAINS
        ((C9[0] - 8, C9[1] - 14), (372, 380), (390, 340), (U3[0] - 70, U3[1] + 28), (240, 200, 40)),               # DROOP
        ((LDR[0] + 6, LDR[1] - 8), (800, 400), (720, 380), (U4[0] + 40, U4[1] - 28), (60, 160, 236)),              # WOBBLE
    ],
    leads=[((U3[0] - 40, U3[1] + 28), (U3[0] + 50, U3[1] + 28), 20, 160, (220, 40, 40), 50)],                      # LEAK
    glue=[(C9[0], C9[1], 34, 20)],
    kapton=[(U4[0] + 30, U4[1] + 38, 60, 14, -6, 21)],
    sticker=(884, 384),
    notes=[
        (372, 184, "loose clock wire = SKIP", 18, -3),
        (372, 378, "round the filter = LEAK", 18, 2),
        (792, 186, "too close = MAINS", 18, -3),
        (690, 520, "light on it = WOBBLE", 17, 2),
        (500, 540, "cap gone = DROOP", 18, 2),
        (604, 377, "it lives down there", 17, 2),
        (850, 574, "wake it up", 20, -5),
    ],
    arrows=[[(910, 560), (926, 552), (944, 540)]],
    skulls=[(1150, 120, 10)],
    stars=[(356, 296)],
    tag=(866, 492),
    legend=(522, 572),
)

PRODUCT = "Subz"
TABS = ["SUB", "BENT"]
ACTIVE = 1
DEMO = {"Skip": (0.4, "40 %"), "Leak": (0.6, "60 %"), "Droop": (0.0, "Off"), "Mains": (0.2, "20 %"),
        "Rattle": (0.35, "35 %"), "Wobble": (0.0, "Off"), "Chip": (1, ""), "Bend": (1, "")}
