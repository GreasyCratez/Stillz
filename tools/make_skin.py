#!/usr/bin/env python3
"""Stillz skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL   the pedal, every control works on its face, and a deck with twelve of them on three Q-Link columns, with their values
  EXP     the expression control and its toe places, the utility knobs, the hold keys, and the drawing that moves with EXP
  BENT    the circuit-bent board (tools/bent_board.py + tools/bent_spec.py), two Q-Link columns.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir>] [--page exp]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import json
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import Obj, obj, dump_json, entry, component_definition, knob_overlay_data, menu_overlay_data, overlay_component, button_data  # noqa: E402
import bent_board  # noqa: E402
import bent_spec   # noqa: E402
import face3d as F  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402
import still_art as A  # noqa: E402

FONT_SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
VALUE_COL = (236, 242, 255)

PARAMS = ["Level", "Dry", "Effect", "Attack", "Decay", "Threshold", "Layer", "Gliss", "Rate", "Depth", "Type", "FX On", "Mode", "Freeze", "Grab", "Lock", "Clock", "Low Cut", "Width",
          "Exp", "Exp Mode", "Toe Attack", "Toe Decay", "Toe Thresh", "Toe Layer", "Toe Gliss", "Toe Rate", "Toe Depth", "Drift", "Stretch", "Rot", "Stick", "Crush", "Bleed", "Read", "Bend"]
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES = {"Type": ["Detune", "Echo", "Delay", "Flange", "Phase", "Mod", "Rotary", "Trem 1", "Trem 2", "Pitch", "Filter"], "Mode": ["Moment", "Sustain", "Auto", "Latch", "Live FX"],
           "Clock": ["Off", "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars"], "Exp Mode": ["Effect", "Morph"], "Read": ["All", "Odd", "High"]}
BOOLS = ["FX On", "Freeze", "Grab", "Lock", "Bend"]

# Q-Link columns, top to bottom, the most played first.
COLUMNS = {"": [["Attack", "Decay", "Layer", "Gliss"], ["Dry", "Effect", "Threshold", "Mode"], ["Type", "Rate", "Depth", "FX On"], ["Freeze"]],
           "exp": [["Exp", "Exp Mode", "Toe Rate", "Toe Depth"], ["Toe Attack", "Toe Decay", "Toe Layer", "Toe Gliss"], ["Toe Thresh", "Low Cut", "Width", "Level"],
                   ["Clock", "Freeze", "Grab", "Lock"]]}
NAMES = {"Toe Thresh": "TOE THRESH", "Exp": "EXPRESSION", "Exp Mode": "EXP DOES"}
PAGES = [("PEDAL", ""), ("EXP", "exp")]
WHITE_KNOBS = ("Rate", "Depth", "Type", "Toe Rate", "Toe Depth")
KEYS = {"Freeze": ("OFF", "ON"), "Lock": ("OFF", "ON"), "Grab": ("GRAB", None), "FX On": ("OFF", "ON")}
LINE_N = 11


def H(name):
    return "Parameter %d" % P[name]


def font(size):
    return ImageFont.truetype(FONT_SEMI, size)


def strip_of(frames):
    w, h = frames[0].size
    s = Image.new("RGBA", (w, h * len(frames)), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        s.paste(f, (0, i * h))
    return s


def _key(p, x, y, w=108):
    off, on = KEYS[p]
    name = "".join(c for c in p.lower() if c.isalnum())
    return dict(kind="button", param=p, id="deck " + p, cx=x, cy=y, w=w, h=54, sizes=[21], text=off, text_on=on, lit=(255, 84, 78) if p in ("Freeze", "Lock") else (110, 240, 130), ink=(236, 242, 255),
                ink_on=(20, 10, 24) if p == "FX On" else (255, 250, 250), off="key_%s_off.png" % name, on="key_%s_on.png" % name, pad=9, pad_y=10, momentary=on is None)


def _knob(p, x, y, wy, size, ww):
    return dict(kind="knob", param=p, id="deck " + p, cx=x, cy=y, wy=wy, size=size, style="dcream" if p in WHITE_KNOBS else "dblack", ww=ww, wh=F.WIN_H)


def widgets_of(page):
    if page:
        return [_key(p, F.BCOLS[c], F.BROWS[r] + F.KEY_DY) if p in KEYS else _knob(p, F.BCOLS[c], F.BROWS[r], F.BROWS[r] + F.BWIN_DY, F.BIG_KNOB, F.BWIN_W)
                for c, col in enumerate(COLUMNS[page]) for r, p in enumerate(col)]
    wg = [dict(kind="knob", param=p, id="face " + p, cx=x, cy=y, wy=None, size=F.FACE_D, style="cream" if p in F.CREAM else "black") for p, (x, y) in F.KNOBS.items()]
    led = lambda i, p, xy, col, off, n, order, r=8: dict(kind="led", param=p, id=i, cx=xy[0], cy=xy[1], r=r, colors=col, off=off, frames=n, order=order, strip=i.replace(" ", "_") + ".png")  # noqa: E731
    # Sustain = MOMENT + LATCH, Live FX = all three
    wg += [led("led moment", "Mode", F.MODE_LED["Moment"], [F.LAMP_CLEAR], F.OFF_CLEAR, 5, (1, 1, 0, 0, 1), 7), led("led auto", "Mode", F.MODE_LED["Auto"], [F.LAMP_GREEN], F.OFF_GREEN, 5, (0, 0, 1, 0, 1), 7),
           led("led latch", "Mode", F.MODE_LED["Latch"], [F.LAMP_RED], F.OFF_RED, 5, (0, 1, 0, 1, 1), 7), led("led hold", "Freeze", F.HOLD_LED, [F.LAMP_RED], F.OFF_RED, 2, (0, 1), 9.5),
           led("led fx", "FX On", F.FX_LED, [F.LAMP_GREEN, F.LAMP_RED], F.OFF_GREEN, 2, (0, 1), 7)]
    wg += [dict(kind="stomp", param=p, id="foot " + p, cx=x, cy=y, size=F.FOOT_D) for p, (x, y) in F.FOOT.items()]
    for c, names in enumerate(COLUMNS[page][:3]):                    # the fourth column is the BYPASS footswitch itself
        for r, p in enumerate(names):
            y = F.DROWS[r]
            wg.append(_key(p, F.DCOLS[c], y + F.KEY_DY) if p in KEYS else _knob(p, F.DCOLS[c], y, y + F.WIN_DY, F.DECK_KNOB, F.WIN_W))
    return wg


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
R = "%d %d %d %d"
BGC = "ff121214"


def still(name, image, box, handles=()):
    return entry(name, "Image", obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", image)), R % tuple(box), "No", "Show", "Always", invalidating=list(handles) or None)


def film(name, image, frames, box, param, handles=()):
    data = obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))
    return entry(name, "Image", data, R % tuple(box), "No", "Hide", "Always", remap=[("Data", H(param))], invalidating=list(handles) or None)


def when(param, k, n):
    return "IndexedEnabling/%d/%d/%s" % (k, n, H(param))


def hit(name, box, handle, idx=1, n=1, handles=()):
    return entry(name, "Button", button_data("clear.png", "clear.png", idx, n), R % tuple(box), "No", "Hide", "Always", remap=[("Data", handle)], invalidating=list(handles) or None)


def column_rect(widgets, params, pad=3):
    b = [w.get("cell") or w["box"] for w in widgets if w["param"] in params]
    x0, y0 = min(v[0] for v in b) - pad, max(1, min(v[1] for v in b) - 3)
    return "%d %d %d %d" % (x0, y0, max(v[0] + v[2] for v in b) + pad - x0, max(v[1] + v[3] for v in b) + 3 - y0)


class Page:
    """One baked page: its widgets in place, its pictures (drawn in order), its extra touch zones."""

    def __init__(self, page, save):
        self.page, self.pics, self.over, self.hits = page, [], [], []
        self.ch = stomp3d.Chassis(os.path.join(HERE, "chassis_" + page if page else "chassis"))
        self.wg = [q for q in skin.place(self.ch, widgets_of(page)) if q["id"] != "foot Mode"]      # MODE walks through its choices: see add_pedal
        for w in self.wg:
            if w["kind"] == "knob":
                w["strip"] = "ptr_%s_%s_%d.png" % (page or "pedal", w["style"], w["size"])
        white = dict(color=(250, 251, 252), edge=(0, 0, 0, 200), r0=.10, r1=.80)
        black = dict(color=(18, 18, 22), edge=(255, 255, 255, 60), r0=.10, r1=.80)
        skin.save_parts(self.ch, self.wg, save, {"black": dict(white, width=4.6), "cream": dict(black, width=4.8), "dblack": dict(white, width=4.2), "dcream": dict(black, width=4.4)}, FONT_SEMI)
        getattr(self, "add_" + (page or "pedal"))(save)
        touch = [w for w in self.wg if w["id"].startswith("deck ") or w["id"] == "foot Freeze"]
        self.rects = [column_rect(touch, c) for c in COLUMNS[page]]

    def add_pedal(self, save):
        st, n, box = self.ch.patch("led", "led fx")
        save("led_fx_morph.png", stomp3d.frame(st, 2, n))
        self.over.append(("still", "effect light, expression set", "led_fx_morph.png", 1, box, None, [("FX On", 1, 2), ("Exp Mode", 1, 2)]))
        x, y = F.FOOT["Mode"]
        r = F.FOOT_D / 2 + 3
        for k in range(5):
            self.hits.append(("mode to " + CHOICES["Mode"][(k + 1) % 5], self.ch.rect(x - r, y - r - 3, 2 * r, 2 * r), H("Mode"), (k + 1) % 5, 5, [("Mode", k, 5)]))

    def add_exp(self, save):
        x, y, w, h = F.VIEW
        box = self.ch.rect(x + 3, y + 3, w - 6, h - 6)
        save("view_glass.png", A.dark(box[2], box[3]))
        self.pics.append(("still", "glass", "view_glass.png", 1, box, None, ()))
        for k, how in enumerate(("waits", "held")):
            save("view_net_%s.png" % how, A.globe(box[2], box[3], k))
            self.pics.append(("still", "net " + how, "view_net_%s.png" % how, 1, box, None, [("Freeze", k, 2)]))
        save("view_lines.png", strip_of([A.lines(box[2], box[3], i / (LINE_N - 1)) for i in range(LINE_N)]))
        self.pics.append(("film", "expression", "view_lines.png", LINE_N, box, "Exp", ()))

    def background(self):
        return self.ch.background()

    def ordered(self):
        return sorted(self.wg, key=lambda w: {"led": 0, "knob": 1, "stomp": 3, "button": 4}[w["kind"]])

    def children(self):
        def pic(q):
            kind, name, image, frames, box, param, conds = q
            c = [when(*v) for v in conds]
            return still(name, image, box, c) if kind == "still" else film(name, image, frames, box, param, c)
        wg = self.ordered()
        remap = lambda w: [("Data", H(w["param"]))]  # noqa: E731
        out = [pic(q) for q in self.pics] + [skin.entry_for(w, H, remap(w)) for w in wg if w["kind"] == "led"] + [pic(q) for q in self.over]
        out += [skin.entry_for(w, H, remap(w)) for w in wg if w["kind"] != "led"]
        return out + [hit(name, box, handle, idx, n, [when(*v) for v in conds]) for name, box, handle, idx, n, conds in self.hits]

    def preview(self, bg, assets, demo, qrect=None):
        norm = lambda p: demo[p][0]  # noqa: E731
        im = bg.convert("RGBA")

        def pic(q):
            kind, _, image, frames, box, param, conds = q
            if all(int(round(norm(p) * (n - 1))) == k for p, k, n in conds):
                a = assets[image]
                im.alpha_composite(a if kind == "still" else stomp3d.frame(a, int(round(norm(param) * (frames - 1))), frames), (int(box[0]), int(box[1])))
        draw = lambda w: skin.preview(im, w, assets, norm, demo[w["param"]][1], font(22), VALUE_COL)  # noqa: E731
        wg = self.ordered()
        for q in self.pics:
            pic(q)
        for w in wg:
            if w["kind"] == "led":
                draw(w)
        for q in self.over:
            pic(q)
        for w in wg:
            if w["kind"] != "led":
                draw(w)
        if qrect:
            x, y, w_, h = map(int, qrect.split())
            ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
        return im


def build_tui(pages, defs):
    defs = list(defs.items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))
    defs.append(("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), BGC)))
    tabs = []
    for i, (tab, name) in enumerate(PAGES):
        pg = pages[name]
        tabs.append(obj(("version", 1), ("tabName", tab), ("fnKeyIndex", i), ("fnKeySubIndex", 0),
                        ("componentDefinition", component_definition([], pg.children(), BGC, bg_image="bg_%s.png" % tab.lower())), ("qlinkBoundsData", pg.rects)))
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", len(PAGES)), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, BGC, bg_image="bg_bent.png")), ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    uniq = dict((k, v) for k, v in reversed(defs))
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", uniq[k])) for k in dict.fromkeys(k for k, _ in defs)]))),
               ("replacementStrings", replacements),
               ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("tabs", tabs))
    return obj(("pageData", page))


def build_qlinks():
    def qmap(cols):
        m = {13 + c - 4 * r: P[p] for c, params in enumerate(cols) for r, p in enumerate(params)}
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))
    maps = [COLUMNS[n] for _, n in PAGES] + [bent_spec.qlink_columns(bent_spec.SPEC)]
    entries = [obj(("Tab", i + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(c))) for i, c in enumerate(maps)]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(COLUMNS[""])))


def read_params(params_json):
    """The plugin's own list, checked against ours; returns {name: (normalised default, its text)}."""
    with open(params_json, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        sys.exit("make_skin: the plugin's parameters are %s, the skin expects %s" % (names, PARAMS))
    for p in params:
        if p["name"] in CHOICES and p["choices"] != CHOICES[p["name"]]:
            sys.exit("make_skin: choices of %s differ: %s" % (p["name"], p["choices"]))
    return {p["name"]: (float(p["default"]), p["display"]) for p in params}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene", help="only write the 3D scene for tools/stomp3d/bake.py into this folder")
    ap.add_argument("--page", default="", help="which scene: '' (PEDAL) or exp")
    a = ap.parse_args()
    demo = read_params(a.params)
    if a.scene:
        (F.build_exp(widgets_of("exp"), COLUMNS["exp"], NAMES) if a.page else F.build(widgets_of(""))).export(a.scene)
        return
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        if name not in assets:
            assets[name] = im
            im.save(os.path.join(a.out, name), optimize=True)

    pages = {name: Page(name, save) for _, name in PAGES}
    bgs = {}
    for tab, name in PAGES:
        bgs[name] = pages[name].background()
        bgs[name].convert("RGB").save(os.path.join(a.out, "bg_%s.png" % tab.lower()), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)
    defs = {}
    for _, name in PAGES:
        for k, v in skin.defs(pages[name].wg, VALUE_COL, height=26.0).items():
            defs[k] = v
    for name, data in (("TUI.json", build_tui(pages, defs)), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        busy = {**demo, "Type": (.8, "Trem 2"), "Mode": (1, "Live FX"), "Exp Mode": (1, "Morph"), "Exp": (.7, "70 %"), "Freeze": (0, "Off"), "Lock": (1, "On"), "Clock": (5 / 6, "1 Bar")}
        for shot, name, q, dm in (("PEDAL", "", 0, demo), ("PEDAL (clean)", "", None, demo), ("PEDAL (live effects)", "", 2, busy), ("EXP", "exp", 0, demo), ("EXP (toe, released)", "exp", 3, busy)):
            pages[name].preview(bgs[name], assets, dm, None if q is None else pages[name].rects[q]).convert("RGB").save(os.path.join(a.preview, "Stillz - %s.png" % shot))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(os.path.join(a.preview, "Stillz - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    raw = sum(im.width * im.height * 4 for im in assets.values()) + (len(PAGES) + 1) * 1280 * 628 * 4
    print("make_skin: %d files, %.1f KB, %.1f MB unpacked" % (len(os.listdir(a.out)), total / 1024, raw / 1048576))


if __name__ == "__main__":
    main()
