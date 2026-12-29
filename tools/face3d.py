"""Stillz's pages as stomp3d scenes: the wide white box with its navy face, our deck in the same clothes beside it, and the
EXP deck, on the butcher-block desk. make_skin.py --scene exports a page, tools/stomp3d/bake.py bakes it into tools/chassis*/.
MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin  # noqa: E402
import still_art as A  # noqa: E402
import wordmark  # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
K = stomp3d.K

# ---- the pedal: where its controls sit ----------------------------------------------------------------------------------
PEDAL = (14, 14, 744, 598)
DECK = (774, 14, 494, 598)
FACE_D = 74
R1, R2, NAME = 98, 226, 53
BLACK = {"Dry": (104, R1), "Effect": (217, R1), "Attack": (330, R1), "Decay": (443, R1), "Threshold": (160, R2), "Layer": (273, R2), "Gliss": (386, R2)}
CREAM = {"Rate": (556, R1), "Depth": (666, R1), "Type": (606, 262)}
KNOBS = {**BLACK, **CREAM}
FX_LED = (611, 128)
DIAL = ("DETUNE", "ECHO", "DELAY", "FLANGE", "PHASE", "MOD", "ROTARY", "TREM 1", "TREM 2", "PITCH", "FILTER")
WORDS = {  # effect: (x, y, anchor, what RATE does, what DEPTH does) where the pedal prints it
    "DETUNE": (591, 327, "rm", "PITCH", "MIX"), "ECHO": (546, 293, "rm", "DELAY", "LVL"), "DELAY": (538, 258, "rm", "DELAY", "LVL"), "FLANGE": (546, 226, "rm", "", ""),
    "PHASE": (574, 199, "rm", "", ""), "MOD": (606, 190, "mm", "", ""), "ROTARY": (638, 199, "lm", "", ""), "TREM 1": (664, 226, "lm", "", ""), "TREM 2": (672, 254, "lm", "", ""),
    "PITCH": (666, 290, "lm", "INT", "MIX"), "FILTER": (621, 327, "lm", "FRQ", "RES")}
FOOT = {"Mode": (112, 514), "FX On": (386, 514), "Freeze": (654, 514)}
FOOT_NAME = {"Mode": "MODE", "FX On": "EFFECT", "Freeze": "BYPASS"}
FOOT_D = 74
MODE_LED = {"Moment": (82, 422), "Auto": (114, 400), "Latch": (146, 422)}
HOLD_LED = (642, 432)

# ---- the deck beside it ----------------------------------------------------------------------------------------------------
DCOLS = (866, 1021, 1176)
DROWS = (80, 217, 354, 491)
DECK_KNOB, NAME_DY, WIN_DY, WIN_W, WIN_H = 62, 45, 71, 126, 27

KEY_DY, KEY_NAME = 48, -2                         # a key stands lower than a knob: its name is above it, inside the Q-Link frame

# ---- the roomy deck ----------------------------------------------------------------------------------------------------------
BOX = (40, 14, 1200, 598)
BCOLS = (134, 282, 430, 578)
BROWS = (86, 222, 358, 494)
BIG_KNOB, BNAME_DY, BWIN_DY, BWIN_W = 64, 46, 72, 122
VIEW = (680, 52, 520, 350)

WHITE = (246, 248, 252)
NAVY = (20, 25, 50)
GREEN, PURPLE = A.GREEN, A.PURPLE
GLASS = (7, 9, 22)
RIM = (104, 112, 150)
LAMP_GREEN, LAMP_RED, LAMP_CLEAR = (70, 255, 90), (255, 48, 44), (232, 240, 255)
OFF_GREEN, OFF_RED, OFF_CLEAR = (20, 62, 34), (74, 14, 18), (96, 102, 118)
CAM = dict(zoom=.985)
SHELL = dict(color=(226, 227, 230), finish="powder", bevel=.11, finish_opts=dict(rough=.42, coat=.12))
INSET = 13


def styles():
    black = dict(shape="spun", cuts=0, flutes=0, skirt=(8, 8, 10), cap_color=(12, 12, 14), metal=0.0, rough=.50, coat=.10)
    cream = dict(shape="spun", cuts=0, flutes=0, skirt=(212, 206, 190), cap_color=(230, 225, 210), metal=0.0, rough=.46, coat=.12)
    return {"black": dict(black, height=.40), "cream": dict(cream, height=.40), "dblack": dict(black, height=.22), "dcream": dict(cream, height=.22)}


def face(pr, rect, gaps=()):
    """The navy print on the white shell, and its thin green line (gaps: (side, y0, y1) where a word sits on the line)."""
    x, y, w, h = rect
    d = pr.d
    d.rounded_rectangle([x + INSET, y + INSET, x + w - INSET, y + h - INSET], radius=15, fill=NAVY + (255,))
    i = INSET + 9
    d.rounded_rectangle([x + i, y + i, x + w - i, y + h - i], radius=9, outline=GREEN + (255,), width=2.2)
    for side, a, b in gaps:
        gx = x + i if side < 0 else x + w - i
        d.rectangle([gx - 4, a, gx + 4, b], fill=NAVY + (255,))


def pill(pr, x, y, t, col, ink=NAVY, size=19):
    w = stomp3d.text_width(SEMI, size, t, 1.2) + 20
    pr.d.rounded_rectangle([x - w / 2, y - 12, x + w / 2, y + 12], radius=6, fill=col + (255,))
    pr.text((x, y), t, SEMI, size, ink, track=1.2, bold=.35)


def two(pr, x, y, anchor, a, b, size=17):
    """RATE's word in purple, DEPTH's in green, on one line."""
    wa, wb = (stomp3d.text_width(SEMI, size, t, .3) for t in (a, b))
    x0 = x - (wa + 6 + wb if anchor[0] == "r" else 0)
    pr.text((x0, y), a, SEMI, size, (170, 148, 250), track=.3, anchor="lm", bold=.2)
    pr.text((x0 + wa + 6, y), b, SEMI, size, GREEN, track=.3, anchor="lm", bold=.2)


def name(pr, cx, cy, w, tag=True):
    art = wordmark.art(int(w * K), WHITE)
    hh = art.height / K / 2
    pr.paste(art, cx - w / 2, cy - hh)
    pr.note("Stillz wordmark", (cx - w / 2, cy - hh, cx + w / 2, cy + hh), None, WHITE, wide=True)


def drawing(pr):
    """The green net and the purple sheaf, kept off the words."""
    d = pr.d
    for a0, a1 in ((-128, -72), (6, 150)):
        for line in A.net(392, 402, 268, 106, a0, a1):
            d.line(line, fill=(76, 160, 98, 255), width=1.5, caps=False)
    for line in A.sheaf((62, 300), (HOLD_LED[0], HOLD_LED[1]), 150, 74, 10):
        d.line(line, fill=(112, 92, 190, 255), width=1.6, caps=False)
    for box, r in (((182, 300, 484, 398), 12), ((318, 398, 454, 464), 12)):          # quiet navy behind the lettering
        with pr.layer(blur=7) as q:
            q.rounded_rectangle([box[0], box[1], box[2], box[3]], radius=r, fill=NAVY + (255,))


def build(widgets):
    sc = stomp3d.Scene(slabs=[dict(id="pedal", rect=list(PEDAL), height=.86, radius=24, **SHELL),
                              dict(id="deck", rect=list(DECK), height=.46, radius=22, **SHELL)], styles=styles(), camera=CAM)
    pr = sc.print
    d = pr.d
    sides = [(-1, 156, "EXT"), (-1, 268, "RETURN"), (-1, 372, "OUTPUT"), (1, 156, "EXP"), (1, 390, "INPUT")]
    face(pr, PEDAL, [(s, y - 9 - len(t) * 6.0, y + 9 + len(t) * 6.0) for s, y, t in sides])
    for s, y, t in sides:
        pr.text((PEDAL[0] + INSET + 9 if s < 0 else PEDAL[0] + PEDAL[2] - INSET - 9, y), t, SEMI, 19.5, WHITE, track=.8, angle=90, bold=.2)
    drawing(pr)
    for p, (x, y) in BLACK.items():
        pr.text((x, y + NAME), p.upper(), SEMI, 19.5, WHITE, track=1.0, bold=.25)
    pill(pr, *(CREAM["Rate"][0], R1 + NAME), "RATE", (150, 126, 232))
    pill(pr, *(CREAM["Depth"][0], R1 + NAME), "DEPTH", GREEN)
    cx, cy = CREAM["Type"]
    for k in range(61):
        a = math.radians(-150 + 5 * k)
        big = k % 6 == 0
        d.line([(cx + 43 * math.sin(a), cy - 43 * math.cos(a)), (cx + (54 if big else 50) * math.sin(a), cy - (54 if big else 50) * math.cos(a))],
               fill=(GREEN if big else (128, 106, 210)) + (255,), width=2.4 if big else 1.4, caps=False)
    for t, (x, y, anchor, a, b) in WORDS.items():
        pr.text((x, y), t, SEMI, 17.5, WHITE, track=.4, anchor=anchor, bold=.25)
        if a:
            two(pr, x, y + 16.5, anchor, a, b)
    pr.text((320, 307), "synth engine  +  eleven effects", SEMI, 18.5, WHITE, track=1.4, bold=.1)
    name(pr, 340, 361, 230)
    pr.mark(gc_mark, 386, 434, 112, WHITE)
    for t, (x, y) in MODE_LED.items():
        dx, dy, an = {"Moment": (-3, 21, "mm"), "Auto": (0, -19, "mm"), "Latch": (7, 21, "mm")}[t]
        pr.text((x + dx, y + dy), t.upper(), SEMI, 17.5, WHITE, track=.3, anchor=an, bold=.25)
    for p, (x, y) in FOOT.items():
        if p == "FX On":
            pill(pr, x, y + 57, "EFFECT", WHITE)
        else:
            pr.text((x, y + 57), FOOT_NAME[p], SEMI, 20, WHITE, track=1.2, bold=.3)
    face(pr, DECK)
    for x in ((DCOLS[0] + DCOLS[1]) / 2, (DCOLS[1] + DCOLS[2]) / 2):
        d.line([(x, 52), (x, 574)], fill=(76, 72, 130, 255), width=1.2)
    for w in widgets:
        if w["id"].startswith("deck "):
            pr.text((w["cx"], w["cy"] + (NAME_DY if w["kind"] == "knob" else KEY_NAME - KEY_DY)), {"FX On": "EFFECTS"}.get(w["param"], w["param"].upper()), SEMI, 19.5, WHITE, track=1.0, bold=.2)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=RIM, key=(58, 54, 104))
    return sc


def build_exp(widgets, columns, names):
    sc = stomp3d.Scene(slabs=[dict(id="box", rect=list(BOX), height=.50, radius=24, **SHELL)], styles=styles(), camera=CAM)
    pr = sc.print
    d = pr.d
    face(pr, BOX)
    for c, col in enumerate(columns):
        for r, p in enumerate(col):
            pr.text((BCOLS[c], BROWS[r] + (BNAME_DY if p not in ("Freeze", "Grab", "Lock") else KEY_NAME)), names.get(p, p.upper()), SEMI, 20, WHITE, track=1.0, bold=.2)
    for c in range(1, 5):
        x = (BCOLS[c - 1] + BCOLS[c]) / 2 if c < 4 else BCOLS[3] + 74
        d.line([(x, 50), (x, 576)], fill=(76, 72, 130, 255), width=1.2)
    x, y, w, h = VIEW
    sc.screen(x + w / 2, y + h / 2, w, h, (10, 12, 28), bezel=9, height=.06, metal=.85, rough=.3, radius=12)
    pr.text((x + w / 2, 440), "EXP at Effect turns RATE up; at Pitch it bends an octave.", SEMI, 21, WHITE, track=.3, bold=.05)
    pr.text((x + w / 2, 468), "EXP at Morph moves seven knobs to their TOE places.", SEMI, 21, WHITE, track=.3, bold=.05)
    name(pr, 822, 536, 226)
    pr.mark(gc_mark, 1100, 536, 142, WHITE)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=RIM, key=(58, 54, 104))
    return sc
