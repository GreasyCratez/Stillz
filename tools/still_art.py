"""still_art.py - the drawing the pedal wears and the EXP page moves: a net pulled over a globe, and a sheaf of lines through it.
line work only, so both the printed page (stomp3d.Print, flat pixels) and the live pictures (PIL) use the same curves.
MIT, (c) 2026 GreasyCratez."""
import math

from PIL import Image, ImageDraw, ImageFilter

GREEN, PURPLE = (112, 226, 132), (150, 124, 236)


def bez(a, b, c, d, n=60):
    out = []
    for i in range(n + 1):
        t = i / n
        u = 1 - t
        out.append(tuple(u * u * u * a[k] + 3 * u * u * t * b[k] + 3 * u * t * t * c[k] + t * t * t * d[k] for k in (0, 1)))
    return out


def net(cx, cy, rx, ry, a0, a1, rings=7, spokes=2.6, inner=.60, skew=.12):
    """Short strokes of a net between two angles (degrees, clockwise from the right): rings that lean into one another, and spokes."""
    out = []
    at = lambda q, a: (cx + rx * q * math.cos(math.radians(a)), cy + ry * (q - skew * (1 - q)) * math.sin(math.radians(a)))  # noqa: E731
    n = int((a1 - a0) / spokes)
    qs = [inner + (1 - inner) * (k / (rings - 1)) ** .8 for k in range(rings)]
    for q in qs:
        for i in range(n):
            a = a0 + spokes * i
            out.append([at(q, a), at(q, a + spokes * .72)])
    for i in range(n + 1):
        a = a0 + spokes * i
        for q, r in zip(qs, qs[1:]):
            out.append([at(q + (r - q) * .16, a), at(r - (r - q) * .16, a)])
    return out


def sheaf(p0, p1, sag, lift, n=9, spread=1.0):
    """n lines that leave p0 fanned out and meet in p1."""
    x0, y0 = p0
    x1, y1 = p1
    w = x1 - x0
    return [bez((x0 + 5 * k * spread, y0 + 6.5 * k * spread), (x0 + w * .16, y0 + sag * (.45 + .085 * k)), (x0 + w * .55, y1 + lift * (.35 + .105 * k)), (x1, y1)) for k in range(n)]


SS = 2


def _canvas(w, h):
    im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    return im, ImageDraw.Draw(im)


def _down(im, w, h, glow=0):
    if glow:
        g = im.filter(ImageFilter.GaussianBlur(5 * SS))
        g.putalpha(g.getchannel("A").point(lambda v: min(255, int(v * glow))))
        g.alpha_composite(im)
        im = g
    return im.resize((w, h), Image.LANCZOS)


def dark(w, h):
    """The window's glass: nearly black, a little violet low down."""
    im = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(im)
    for y in range(h):
        t = y / h
        d.line([(0, y), (w, y)], fill=(int(9 + 15 * t), int(11 + 9 * t), int(26 + 32 * t)))
    return im.convert("RGBA")


def globe(w, h, held):
    """The net all the way round. held: the sound stands still (bright), else it waits (dim)."""
    im, d = _canvas(w, h)
    col = GREEN + (255,) if held else (74, 112, 104, 255)
    for line in net(w / 2, h / 2, w * .465, h * .455, 0, 360, rings=8, spokes=3, inner=.52):
        d.line([(x * SS, y * SS) for x, y in line], fill=col, width=3 if held else 2)
    return _down(im, w, h, .8 if held else 0)


def lines(w, h, t):
    """The sheaf at expression position t (0 heel, 1 toe): it swings from low and folded to high and open."""
    im, d = _canvas(w, h)
    y0, y1 = h * (.20 + .56 * t), h * (.74 - .50 * t)
    for k, line in enumerate(sheaf((w * .05, y0), (w * .94, y1), h * (.62 - 1.07 * t), h * (.26 - .59 * t), 10, 1.0 + .5 * t)):
        d.line([(x * SS, y * SS) for x, y in line], fill=PURPLE + (255,), width=4, joint="curve")
    x, y, r = w * .94 * SS, y1 * SS, 8 * SS
    d.ellipse([x - r, y - r, x + r, y + r], fill=(255, 70, 70, 255))
    return _down(im, w, h, .9)
