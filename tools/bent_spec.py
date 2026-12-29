"""bent_spec.py - Stillz's BENT page: what goes on the northern-lights board (drawn by tools/bent_board.py, the family's shared board; this
file only says what is on this plugin's board).

The board is the freezer: one processor that holds the picture of the sound, three memory chips (low, middle, high partials), its clock,
and a small motor that turns the picture. The bends:
  DRIFT     a warm finger on the clock                         -> held notes float in pitch, each its own way
  STRETCH   address lines crossed                              -> the partials pull apart, a chord turns to bells
  ROT       cells that die while they hold                     -> holes open in the picture
  STICK     the motor catches                                  -> the picture freezes hard and jumps on
  CRUSH     data lines pulled out of the converter             -> fewer steps
  BLEED     the output wired back to the pick-up               -> the freeze eats its own effect
  READ      ALL / ODD / HIGH: which chips are read             -> hollow, or only the top
  BEND      the toggle that switches all of it in (down = the stock freeze)
Night-blue mask with green copper, a frog asleep in an ice cube, REV GC-155.

Q-Links in COLUMNS (the house direction): the shared bent_board.py draws two rows of four panels, so this file registers a two-column layout
at run time (as other plugins of the family do); bent_board.py stays byte-identical.
"""
from PIL import Image, ImageDraw

import bent_board as bb

bb.MASKS["northern lights"] = dict(sub=(12, 18, 40), pour=(30, 92, 84), hi=(74, 166, 128), hi2=(132, 112, 200), hatch=(26, 62, 68),
                                   panel=(9, 13, 28), line=(196, 236, 214), dim=(140, 190, 170), edge=(7, 10, 22), bevel=(96, 160, 140))

_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    """A frog asleep in an ice cube: the cube in three faces, the frog folded up inside, two z's getting out."""
    if kind != "frog on ice":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    line = lambda pts, w=4.0, f=255: d.line([at(*p) for p in pts], fill=f, width=bb.PW(w * s), joint="curve")  # noqa: E731
    oval = lambda cx, cy, rx, ry, f=255: d.ellipse([at(cx - rx, cy - ry), at(cx + rx, cy + ry)], fill=f)  # noqa: E731
    line([(0, 44), (150, 44), (150, 184), (0, 184), (0, 44)], 5)                     # front face
    line([(0, 44), (44, 12), (194, 12), (150, 44)], 5)                               # top
    line([(194, 12), (194, 150), (150, 184)], 5)                                     # side
    for a, b in (((12, 60), (30, 60)), ((12, 60), (12, 92)), ((162, 60), (180, 46)), ((172, 74), (182, 66)), ((60, 26), (92, 26))):
        line([a, b], 3)                                                              # light on the ice
    oval(75, 140, 50, 30)                                                            # body
    oval(75, 112, 40, 25)                                                            # head
    for sx in (-1, 1):
        oval(75 + sx * 25, 90, 14, 13)                                               # eye bumps
        line([(75 + sx * 25 - 9, 91), (75 + sx * 25, 96), (75 + sx * 25 + 9, 91)], 3, 0)          # shut eyes
        oval(75 + sx * 44, 154, 21, 17)                                              # thighs
        line([(75 + sx * 34, 142), (75 + sx * 46, 152), (75 + sx * 36, 166)], 3, 0)
        for t in (-9, 0, 9):
            line([(75 + sx * 50, 168), (75 + sx * 52 + t, 177)], 3.4)                # toes
        line([(75 + sx * 14, 146), (75 + sx * 12, 170)], 3, 0)
    line([(50, 116), (64, 124), (86, 124), (100, 116)], 3.2, 0)                      # the smile
    for px, py, q in ((210, 2, 18), (232, -24, 12)):
        line([(px, py), (px + q, py), (px, py + q), (px + q, py + q)], 3.4)
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout --------------------------------------------------------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    """row 0 = the left column (spec "top"), row 1 = the right column (spec "bottom"); col = place, top to bottom."""
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":                                  # the shared board's 40 px segments: finger size
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts ----------------------------------------------------------------------------------------------------
CPU = (484, 176)
MEM = ((436, 322), (540, 322), (644, 322))
MOTOR = (690, 462, 40)
XTAL = (640, 150)


def parts(d, lyr):
    _ = lyr
    bb.dip(d, CPU[0], CPU[1], 20, 150, 54, ("STILL-4096", "HOLD CPU"))
    bb.silk_text(d, (CPU[0] + 90, CPU[1] - 46), "U1", 14)
    for (x, y), t in zip(MEM, ("LOW", "MIDDLE", "HIGH")):
        bb.dip(d, x, y, 8, 80, 38, (t,), socket=False, print_size=13)
    bb.crystal(d, XTAL[0], XTAL[1], "4.096")
    bb.silk_text(d, (XTAL[0] - 10, XTAL[1] + 16), "Y1", 13)
    bb.motor(d, *MOTOR)
    bb.electrolytic(d, 868, 262, 18, "C4")
    bb.electrolytic(d, 560, 452, 20, "C9")
    bb.resistor(d, 800, 904, 318)
    bb.silk_text(d, (836, 330), "R6 47k", 13)
    bb.ceramic(d, 760, 262, 10, "22p")
    bb.led(d, 424, 560, 8)


SPEC = dict(
    mask="northern lights",
    title="STILLZ",
    rev="REV GC-155",
    mascot=("frog on ice", 708, 82, 0.80),
    seed=155,
    top=[
        dict(kind="knob", param="Drift", name="Drift", pad_dx=LPAD, to=(CPU[0] - 68, CPU[1] + 40),
             path=[lpad(0), (376, lpad(0)[1]), (392, lpad(0)[1] + 16), (392, 232), (CPU[0] - 68, 232), (CPU[0] - 68, CPU[1] + 40)]),
        dict(kind="knob", param="Stretch", name="Stretch", pad_dx=LPAD, to=(MEM[0][0] - 28, MEM[0][1] - 32),
             path=[lpad(1), (372, lpad(1)[1]), (392, 270), (MEM[0][0] - 28, 270), (MEM[0][0] - 28, MEM[0][1] - 32)]),
        dict(kind="knob", param="Rot", name="Rot", pad_dx=LPAD, to=(MEM[0][0] - 28, MEM[0][1] + 32),
             path=[lpad(2), (366, lpad(2)[1]), (386, 380), (MEM[0][0] - 28, 380), (MEM[0][0] - 28, MEM[0][1] + 32)]),
        dict(kind="knob", param="Stick", name="Stick", pad_dx=LPAD, to=(366, 520),
             path=[lpad(3), (352, lpad(3)[1]), (366, lpad(3)[1] - 14), (366, 520)]),
    ],
    bottom=[
        dict(kind="knob", param="Crush", name="Crush", pad_dx=RPAD, to=(774, 454),
             path=[rpad(0), (934, rpad(0)[1]), (926, 46), (926, 380), (910, 396), (800, 396), (784, 412), (784, 444), (774, 454)]),
        dict(kind="knob", param="Bleed", name="Bleed", pad_dx=RPAD, to=(904, 318),
             path=[rpad(1), (904, rpad(1)[1] + 44), (904, 318)]),
        dict(kind="seg", param="Read", name="Read", options=["ALL", "ODD", "HIGH"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(CPU[0] - 20, CPU[1] + 40), (CPU[0] - 20, 262), (MEM[1][0] - 28, 262), (MEM[1][0] - 28, MEM[1][1] - 32)],
        [(CPU[0] + 10, CPU[1] + 40), (CPU[0] + 10, 248), (MEM[2][0] - 28, 248), (MEM[2][0] - 28, MEM[2][1] - 32)],
        [(CPU[0] + 40, CPU[1] + 40), (CPU[0] + 40, 234), (MEM[2][0] + 10, 234), (MEM[2][0] + 10, MEM[2][1] - 32)],
        [(CPU[0] + 80, CPU[1] - 24), (610, 150)],
        [(MEM[2][0] - 10, MEM[2][1] + 32), (MEM[2][0] - 10, 418)],
        [(MEM[1][0] + 10, MEM[1][1] + 32), (MEM[1][0] + 10, 430)],
    ],
    parts=parts,
    tape=[(MEM[1][0], MEM[1][1] - 2, 52, 18, -14, 5)],
    wires=[
        ((CPU[0] + 55, CPU[1] - 40), (580, 76), (630, 70), (XTAL[0] + 26, XTAL[1] - 6), (240, 240, 240)),
        ((MEM[0][0] + 10, MEM[0][1] + 34), (470, 412), (580, 396), (650, 440), (232, 176, 30)),
        ((854, 270), (826, 290), (800, 296), (800, 318), (30, 150, 220)),
    ],
    leads=[((366, 520), (430, 470), 270, 60, (216, 40, 40), 60)],
    glue=[(MEM[0][0] - 40, MEM[0][1] + 2, 13, 10)],
    kapton=[(XTAL[0], XTAL[1] - 2, 26, 15, 12, 21)],
    sticker=(560, 520),
    notes=[
        (396, 92, "shh", 19, -4),
        (584, 188, "warm it", 19, 4),
        (692, 330, "dead cells", 19, -5),
        (756, 500, "catches", 19, 5),
        (806, 354, "feeds itself", 19, -4),
        (384, 420, "holes", 19, 3),
        (838, 446, "keep frozen", 19, -6),
    ],
    arrows=[],
    skulls=[(350, 60, 10)],
    stars=[(940, 420), (352, 560), (560, 86)],
    tag=(828, 510),
    legend=(560, 562),
)

PRODUCT = "Stillz"
TABS = ["PEDAL", "EXP", "BENT"]
ACTIVE = 2
DEMO = {"Drift": (0.45, "45 %"), "Stretch": (0.6, "60 %"), "Rot": (0.3, "30 %"), "Stick": (0.0, "Off"),
        "Crush": (0.35, "35 %"), "Bleed": (0.4, "40 %"), "Read": (.5, ""), "Bend": (1, "")}
