"""wordmark.py - "stillz" in our own lettering: every stroke is three parallel lines, like a groove seen from above. No font file.
MIT, (c) 2026 GreasyCratez."""
from PIL import Image, ImageChops, ImageDraw

TOP, X, BASE = -21.0, 0.0, 38.0                # ascender, x-height, baseline, in letter units (y down)
STROKE, GAP = 13.0, 5.0
LETTERS = {  # strokes per letter, width
    "s": ([[(36, X), (0, X), (0, 19), (36, 19), (36, BASE), (0, BASE)]], 36),
    "t": ([[(11, TOP), (11, BASE), (27, BASE)], [(0, X), (27, X)]], 27),
    "i": ([[(0, X), (0, BASE)], [(0, TOP), (0, TOP + .1)]], 0),
    "l": ([[(0, TOP), (0, BASE), (11, BASE)]], 11),
    "z": ([[(0, X), (36, X), (36, 6), (0, BASE - 6), (0, BASE), (36, BASE)]], 36),
}
WORD = "stillz"
WIDE = sum(LETTERS[c][1] + STROKE for c in WORD) + GAP * (len(WORD) - 1)
HIGH = BASE - TOP + STROKE
ASPECT = WIDE / HIGH


def mask(width):
    """The word as an "L" mask `width` px wide."""
    s = 4
    u = width * s / WIDE
    size = (int(width * s), int(HIGH * u))
    out = Image.new("L", size, 0)
    x0 = STROKE / 2
    for c in WORD:
        strokes, w = LETTERS[c]
        letter = None
        for wide in (STROKE, STROKE - 3.6, 2.4):                    # the outer pair, the gap between, the line in the middle
            m = Image.new("L", size, 0)
            d = ImageDraw.Draw(m)
            r = wide * u / 2
            for line in strokes:
                p = [((x0 + x) * u, (y - TOP + STROKE / 2) * u) for x, y in line]
                d.line(p, fill=255, width=int(2 * r))
                for x, y in p:
                    d.ellipse([x - r, y - r, x + r, y + r], fill=255)
            letter = m if letter is None else (ImageChops.subtract(letter, m) if wide > 3 else ImageChops.lighter(letter, m))
        out = ImageChops.lighter(out, letter)
        x0 += w + STROKE + GAP
    return out.resize((int(width), int(round(out.height / s))), Image.LANCZOS)


def art(width, fill=(246, 249, 253)):
    m = mask(width)
    im = Image.new("RGBA", m.size, tuple(fill) + (255,))
    im.putalpha(m)
    return im
