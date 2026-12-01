"""Writes the Moire panel and component art into res/Moire/ (docs/Moire/SPEC.md §8, layout E).

Rack can't draw SVG <text>, so all text is outlined here with fontTools.
Run: make art   (uses `uv run --with fonttools`)
Font: Barlow Condensed (SIL Open Font License, tools/fonts/OFL.txt).
The chrome toggle is Rack's own Befaco switch art (VCV component library, CC BY-NC 4.0), recoloured and scaled;
the jacks and knob backs are Rack's PJ301M (PJ301M-dark for the outputs) and Befaco tiny knob, each with its nut turned to its own angle.
They are read from tools/Moire/vendor/ (copied from VCVRack/Rack, see its README). Set RACK_SYSTEM to read them from a
Rack install instead.
"""
import math
import os
import random
import re
from pathlib import Path

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[2]  # repo root (this file is tools/Moire/panel.py)
RES = ROOT / "res" / "Moire"
FONTS = ROOT / "tools" / "fonts"
VENDOR = Path(__file__).resolve().parent / "vendor"  # Rack component SVGs this script reads
RACK_SYSTEM = os.environ.get("RACK_SYSTEM")             # optional: read them from a Rack install instead

W, H = 20.32, 128.5
SX = W / 20.0  # layout E is drawn on a 20 mm panel; Rack's 4HP is 20.32 mm


def X(x):
    return x * SX


PANEL = "#1b1b1d"
INK = "#e9e6df"
INK2 = "#a29d93"  # Shift functions and the brand
DIM = "#6a665f"   # unlit dots in the switch icons
RINGS = "#2c2b2a" # faint moiré across the panel


def f(v):
    return f"{v:.3f}".rstrip("0").rstrip(".")


# ---- text to outlines ----
class Face:
    def __init__(self, path):
        font = TTFont(path)
        self.glyphs = font.getGlyphSet()
        self.cmap = font.getBestCmap()
        self.upm = font["head"].unitsPerEm
        self.cap = font["OS/2"].sCapHeight / self.upm


SEMI = Face(FONTS / "BarlowCondensed-SemiBold.ttf")
BOLD = Face(FONTS / "BarlowCondensed-Bold.ttf")


def text_width(s, size, track=0.08, face=SEMI):
    return sum(face.glyphs[face.cmap[ord(c)]].width for c in s) * size / face.upm + track * (len(s) - 1)


def text(s, x, y, size, fill=INK, anchor="middle", track=0.08, face=SEMI):
    """s with its baseline at y; size is the font size in mm, track the extra mm between letters."""
    sc = size / face.upm
    names = [face.cmap[ord(c)] for c in s]
    width = text_width(s, size, track, face)
    pen_x = x - {"start": 0, "middle": width / 2, "end": width}[anchor]
    out = []
    for n in names:
        pen = SVGPathPen(face.glyphs)
        face.glyphs[n].draw(TransformPen(pen, (sc, 0, 0, -sc, pen_x, y)))
        if pen.getCommands():
            out.append(pen.getCommands())
        pen_x += face.glyphs[n].width * sc + track
    return f'<path fill="{fill}" d="{" ".join(out)}"/>'


def svg(w, h, body, units="mm"):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{f(w)}{units}" height="{f(h)}{units}" '
            f'viewBox="0 0 {f(w)} {f(h)}">\n{body}\n</svg>\n')


def write(name, content):
    (RES / name).write_text(content)


def rings(cx, cy, r0, r1, step, sw, col):
    out, r = [], r0
    while r <= r1 + 1e-9:
        out.append(f'<circle cx="{f(cx)}" cy="{f(cy)}" r="{f(r)}"/>')
        r += step
    return f'<g fill="none" stroke="{col}" stroke-width="{sw}">{"".join(out)}</g>'


# ---- switch icons (2.4 x 1.8 mm; x is the left edge, y the vertical centre) ----
def necklace(x, y, on):  # 6 steps round a ring; the playing ones lit and bigger
    out = []
    for i in range(6):
        a = i * math.pi / 3 - math.pi / 2
        lit = i in on
        out.append(f'<circle cx="{f(x + 1.2 + 0.72 * math.cos(a))}" cy="{f(y + 0.72 * math.sin(a))}" '
                   f'r="{".3" if lit else ".2"}" fill="{INK if lit else DIM}"/>')
    return "".join(out)


def route_icon(x, y, kind):
    st = f'fill="none" stroke="{INK}" stroke-width=".26" stroke-linecap="round" stroke-linejoin="round"'
    if kind == "split":    # one stream forks into two
        d = f"M{f(x + .3)} {f(y)}H{f(x + 1.1)}L{f(x + 2)} {f(y - .65)}M{f(x + 1.1)} {f(y)}L{f(x + 2)} {f(y + .65)}"
    elif kind == "accent":  # the musical accent mark
        d = f"M{f(x + .6)} {f(y - .6)}L{f(x + 1.8)} {f(y)}L{f(x + .6)} {f(y + .6)}"
    else:                   # invert: the two outputs swap
        d = (f"M{f(x + .4)} {f(y - .55)}L{f(x + 2)} {f(y + .55)}M{f(x + .4)} {f(y + .55)}L{f(x + 2)} {f(y - .55)}"
             f"M{f(x + 1.65)} {f(y + .6)}H{f(x + 2.05)}V{f(y + .2)}M{f(x + 1.65)} {f(y - .6)}H{f(x + 2.05)}V{f(y - .2)}")
    return f'<path d="{d}" {st}/>'


# ---- the vertical grid ----
# The 4 x 4 step LEDs are the centre of the module: their middle sits at exactly H / 2, with LED_GAP of air above
# and below, the largest gap on the panel. Everything else lives in the two jack columns (JACK_X):
#   above the LEDs: the output pills and four rows of jacks, HEADER_GAP under the header;
#   below the LEDs: the two toggles lying on their side, then PULSES, LENGTH and RESET zigzagging A, B, A at ZIG degrees.
# Every legend (a jack name, a two-line knob legend, the row of switch icons) sits LABEL_GAP above its control, and
# each control clears the next legend below it by ROW_CLEAR. The controls sit LED_GAP under the switch bezels; the
# rest of the space goes under RESET.
# Knob caps, black (the bezel stays chrome, like the jacks'): the cap's rim, side and face gradients (top, bottom),
# the face's highlight opacity, and the pointer dot. The switch levers use the same colours.
KNOB_RIM, KNOB_SIDE, KNOB_FACE = ("#202022", "#0c0c0d"), ("#5a5a5c", "#2a2a2c"), ("#3a3a3c", "#252528")
KNOB_SHINE, KNOB_DOT = 0.2, "#f2efe8"
# Shift knobs (Stride, Phase): the same knob with an amber cap, the colour of the lit output pills, and a dark dot.
# They sit where PULSES and STEPS are and are shown instead of them while Shift is on.
SHIFT_RIM, SHIFT_SIDE, SHIFT_FACE = ("#6b4a0e", "#2e1f05"), ("#f0b850", "#9c6c1c"), ("#d69a34", "#b5801f")
SHIFT_SHINE, SHIFT_DOT = 0.3, "#1b1b1d"
LEGEND = 2.2                       # font size of every legend
CAP = LEGEND * SEMI.cap            # capital height of a legend
LINE_GAP = 0.55                    # between the two lines of a knob or button legend
LABEL_GAP = 0.8                    # legend baseline (or icon row bottom) to the top of its control
ROW_CLEAR = 1.5                    # control bottom to the next legend below it
HEADER_GAP = 2.0                   # header row to the first block
JACK_R, KNOB_R, BUTTON_R = 3.8, 4.3, 3.6   # Rack's PJ301M, Befaco tiny knob, VCV bezel (drawn radius)
SWITCH_SCALE = 11.688 / 12.750               # bezel the size of the PJ301M jack's (11.688 vs 12.750 px)
SWITCH_W, SWITCH_H = 31.5642 / 75 * 25.4 * SWITCH_SCALE, 27.99345 / 75 * 25.4 * SWITCH_SCALE  # lying on its side
PILL_H, LED_PITCH, LED_R = 2.3, 3.2, 0.95
ICON_W, ICON_H, ICON_STEP = 2.4, 2.0, 2.8   # switch icons, in a row above each toggle
HEADER_BOTTOM, BOTTOM_ROW_TOP = 5.6, 124.7
JACK_PITCH = 2 * JACK_R + ROW_CLEAR + CAP + LABEL_GAP
JACK_X = (X(5.2), X(14.8))
DIAG = JACK_X[1] - JACK_X[0]       # the column spacing
LEGEND2_H = 2 * CAP + LINE_GAP     # a two-line legend

JACKS_H = PILL_H + LABEL_GAP + 2 * JACK_R + 3 * JACK_PITCH
LEDS_H = 3 * LED_PITCH + 2 * LED_R
SWITCHES_H = ICON_H + LABEL_GAP + SWITCH_H
# The zigzag's angle below horizontal: 40 is the steepest that leaves room for the controls to sit LED_GAP under the
# switch bezels (the same air as between the LEDs and the switch icons).
ZIG = 40.0
STEP = DIAG * math.tan(math.radians(ZIG))   # each step down
CONTROLS_H = LEGEND2_H + LABEL_GAP + KNOB_R + 2 * STEP + BUTTON_R   # PULSES top legend to RESET bottom

JACKS_TOP = HEADER_BOTTOM + HEADER_GAP
LEDS_TOP = H / 2 - LEDS_H / 2
LED_GAP = LEDS_TOP - (JACKS_TOP + JACKS_H)
SWITCHES_TOP = LEDS_TOP + LEDS_H + LED_GAP
FREE = BOTTOM_ROW_TOP - SWITCHES_TOP - SWITCHES_H - CONTROLS_H
SWITCH_EDGE = SWITCH_H / 2 - 12.750 / 75 * 25.4 * SWITCH_SCALE   # the switch art's box runs past its bezel by this
GAP_ABOVE = LED_GAP - SWITCH_EDGE
GAP_BELOW = FREE - GAP_ABOVE
assert GAP_BELOW >= 0, "zigzag too steep for the controls to sit LED_GAP under the switches"
CONTROLS_TOP = SWITCHES_TOP + SWITCHES_H + GAP_ABOVE

PILL_Y = JACKS_TOP + PILL_H / 2
ROWS = tuple(JACKS_TOP + PILL_H + LABEL_GAP + JACK_R + i * JACK_PITCH for i in range(4))  # outputs, then inputs
LED_Y0 = LEDS_TOP + LED_R
ICON_Y = SWITCHES_TOP + ICON_H / 2
SW_Y = SWITCHES_TOP + ICON_H + LABEL_GAP + SWITCH_H / 2
KNOB_X = JACK_X
KNOB_Y = (CONTROLS_TOP + LEGEND2_H + LABEL_GAP + KNOB_R,) * 2
KNOB_Y = (KNOB_Y[0], KNOB_Y[0] + STEP)
BUTTON_X, BUTTON_Y = JACK_X[0], KNOB_Y[0] + 2 * STEP
ART_TOP_Y = SW_Y + SWITCH_H / 2 + 1.0
# RESET's legend must clear the PULSES knob above it
assert BUTTON_Y - BUTTON_R - LABEL_GAP - LEGEND2_H >= KNOB_Y[0] + KNOB_R + ROW_CLEAR - 1e-6


# ---- bottom artwork: ring moiré from the bottom-right corner, behind the knobs, RESET and the brand ----
# Rack's renderer can't clip or mask, so every shape becomes polylines that are cut to the bottom zone here, and
# faded in over its first few mm by drawing the top bands in darker steps.
ART_TOP = ART_TOP_Y      # just under the switches
ART_FADE = 7.0          # mm over which the art fades in
ART_INK = "#3d3c39"     # full strength: still well behind the legends
ART_STEPS = ("#2e2d2b", "#323130", "#363533", "#3a3936")


def _mix(i):
    return ART_STEPS[i] if i < len(ART_STEPS) else ART_INK


def polylines_clipped(lines, y0, sw=0.13):
    """lines: lists of (x, y). Keep the parts below y0, fading in over ART_FADE."""
    bands = [y0 + ART_FADE * k / len(ART_STEPS) for k in range(len(ART_STEPS) + 1)] + [1e9]
    out = {i: [] for i in range(len(bands) - 1)}
    for pts in lines:
        for i in range(len(bands) - 1):
            lo, hi = bands[i], bands[i + 1]
            run = []
            for x, y in pts:
                if lo <= y < hi and -1 <= x <= W + 1:
                    run.append((x, y))
                else:
                    if len(run) > 1:
                        out[i].append(run)
                    run = []
            if len(run) > 1:
                out[i].append(run)
    res = []
    for i, runs in out.items():
        if runs:
            d = "".join("M" + "L".join(f"{f(x)} {f(y)}" for x, y in r) for r in runs)
            res.append(f'<path d="{d}" fill="none" stroke="{_mix(i)}" stroke-width="{sw}" stroke-linejoin="round"/>')
    return "".join(res)


def circle_pts(cx, cy, r, n=None):
    n = n or max(24, int(r * 12))
    return [(cx + r * math.cos(2 * math.pi * k / n), cy + r * math.sin(2 * math.pi * k / n)) for k in range(n + 1)]


def ring_set(cx, cy, r0, r1, step):
    out, r = [], r0
    while r <= r1:
        out.append(circle_pts(cx, cy, r))
        r += step
    return out


def bottom_art():
    L = ring_set(W - 0.4, H, 0.4, 34, 0.42) + ring_set(W + 0.4, H, 0.4, 34, 0.42)
    return polylines_clipped(L, ART_TOP)


def above(y, r):  # legend baseline for a control centred at y with radius r
    return y - r - LABEL_GAP


def layout_hpp():
    v = lambda xs: ", ".join(f"{x:.3f}f" for x in xs)
    return f"""// Generated by tools/Moire/panel.py (make art). Panel positions in mm; the panel art uses the same numbers.
#pragma once

namespace layout {{
constexpr float JACK_X[2] = {{{v(JACK_X)}}};
constexpr float PILL_Y = {PILL_Y:.3f}f;
constexpr float JACK_Y[4] = {{{v(ROWS)}}}; // outputs, then GATE/CLOCK, RESET/FLIP, PULSES/PHASE
constexpr float LED_X0 = {X(5.2):.3f}f, LED_Y0 = {LED_Y0:.3f}f, LED_PITCH_X = {LED_PITCH * SX:.3f}f, LED_PITCH_Y = {LED_PITCH:.3f}f;
constexpr float SWITCH_X[2] = {{{v(JACK_X)}}};
constexpr float SWITCH_Y = {SW_Y:.3f}f;
constexpr float KNOB_X[2] = {{{v(KNOB_X)}}};
constexpr float KNOB_Y[2] = {{{v(KNOB_Y)}}};
constexpr float BUTTON_X = {BUTTON_X:.3f}f, BUTTON_Y = {BUTTON_Y:.3f}f;
}} // namespace layout
"""


def panel():
    b = [f'<rect width="{f(W)}" height="{H}" fill="{PANEL}"/>']
    # the faint moiré over the whole panel (Rack clips what falls outside the panel)
    b.append(rings(-14, 40, 1, 140, 0.55, 0.14, RINGS))
    b.append(rings(-12, 46, 1, 140, 0.55, 0.14, RINGS))
    b.append(bottom_art())
    # mounting holes: small dark ovals
    b.append(f'<rect x="1.2" y="2.2" width="2.8" height="1.6" rx=".8" fill="#0c0c0d"/>')
    b.append(f'<rect x="1.2" y="124.7" width="2.8" height="1.6" rx=".8" fill="#0c0c0d"/>')
    # logo: two ring sets beating, bleeding off the top-right corner
    b.append(f'<circle cx="{f(W)}" cy="1" r="4.6" fill="{PANEL}"/>')
    b.append(rings(W - 0.38, 1, 0.3, 4.5, 0.32, 0.11, INK))
    b.append(rings(W + 0.38, 1, 0.3, 4.5, 0.32, 0.11, INK))
    b.append(text("MOIRE", W / 2, 4.4, 3.1, track=0.4, face=BOLD))

    # input legends; outputs are named by their backlit pills (drawn by the module)
    for y, l, r in [(ROWS[1], "GATE", "CLOCK"), (ROWS[2], "RESET", "FLIP"), (ROWS[3], "PULSES", "PHASE")]:
        b.append(text(l, JACK_X[0], above(y, JACK_R), LEGEND))
        b.append(text(r, JACK_X[1], above(y, JACK_R), LEGEND))
    # GATE is normalled to CLOCK: an arrow between the two jacks
    y = above(ROWS[1], JACK_R) - CAP / 2  # middle of the capitals
    pad = 0.5  # air between the arrow and the words
    x0 = JACK_X[0] + text_width("GATE", LEGEND) / 2 + pad
    x1 = JACK_X[1] - text_width("CLOCK", LEGEND) / 2 - pad
    b.append(f'<path d="M{f(x0)} {f(y)}H{f(x1 - 0.6)}" stroke="{INK}" stroke-width=".3"/>')
    b.append(f'<path d="M{f(x1)} {f(y)}l-.85 -.55v1.1z" fill="{INK}"/>')

    # switch icons in a row above each toggle, one over each lever position (left, middle, right)
    for k, on in enumerate(([0, 1, 2], [0, 2, 4], [0, 3, 4])):        # PATTERN: burst, euclid, random
        b.append(necklace(JACK_X[0] + (k - 1) * ICON_STEP - ICON_W / 2, ICON_Y, on))
    for k, kind in enumerate(("accent", "split", "invert")):          # ROUTE
        b.append(route_icon(JACK_X[1] + (k - 1) * ICON_STEP - ICON_W / 2, ICON_Y, kind))

    # knob and button legends: two lines right above the control, the function and then its Shift function in grey
    for x, y, r, main, sub in ((KNOB_X[0], KNOB_Y[0], KNOB_R, "PULSES", "STRIDE"),
                               (KNOB_X[1], KNOB_Y[1], KNOB_R, "STEPS", "PHASE"),
                               (BUTTON_X, BUTTON_Y, BUTTON_R, "RESET", "SHIFT")):
        b.append(text(sub, x, above(y, r), LEGEND, fill=INK2))
        b.append(text(main, x, above(y, r) - CAP - LINE_GAP, LEGEND))
    # brand, bottom right on two lines, right edge matching the holes' margin
    size = 2.2
    b.append(text("AUDIO", W - 1.2, 126.2, size, fill=INK2, anchor="end", track=0.3))
    b.append(text("DORMANT", W - 1.2, 126.2 - size * SEMI.cap - 0.55, size, fill=INK2, anchor="end", track=0.3))
    return svg(W, H, "\n".join(b))


# ---- components ----
def path_points(d):
    """The end points of a path's segments (M/L/H/V/C/S, absolute or relative): enough to bound Befaco's round blobs."""
    xs, ys, x, y, sx, sy = [], [], 0.0, 0.0, 0.0, 0.0
    for cmd, args in re.findall(r"([MLHVCSmlhvcsZz])([^MLHVCSmlhvcsZz]*)", d):
        n = [float(v) for v in re.findall(r"-?\d*\.?\d+", args)]
        if cmd in "Zz":
            x, y = sx, sy
            continue
        if cmd in "HhVv":
            for v in n:
                if cmd == "H": x = v
                elif cmd == "h": x += v
                elif cmd == "V": y = v
                else: y += v
                xs.append(x)
                ys.append(y)
            continue
        step = {"M": 2, "m": 2, "L": 2, "l": 2, "C": 6, "c": 6, "S": 4, "s": 4}[cmd]
        for k in range(0, len(n), step):
            ex, ey = n[k + step - 2], n[k + step - 1]
            x, y = (ex, ey) if cmd.isupper() else (x + ex, y + ey)
            if cmd in "Mm":
                sx, sy = x, y
            xs.append(x)
            ys.append(y)
    return xs, ys


def turned(svg, px, py, angle=90):
    return f'<g transform="rotate({angle:.2f} {px:.5f} {py:.5f})">{svg}</g>'


def upright_shadow(m):
    """A Befaco drop shadow (a black blob hanging below the part that casts it) turned +90 degrees about that part,
    so it still falls down once the switch is turned on its side. The part is the circle at the blob's top end."""
    xs, ys = path_points(m.group(1))
    return turned(m.group(0), (min(xs) + max(xs)) / 2, min(ys) + (max(xs) - min(xs)) / 2)


def upright_crescents(m):
    """The two dark crescents along the bottom of the bezel ring (as on Rack's PJ301M jack), turned the same way
    about the ring's centre: their tips lie on its horizontal diameter."""
    xs, ys = path_points(" ".join(re.findall(r' d="([^"]+)"', m.group(0))))
    return turned(m.group(0), (min(xs) + max(xs)) / 2, min(ys))


def turn_nut(src, angle):
    """Rack's jack, knob and switch art share one nut: a bar across the part whose ends show as two notches in
    the ring. Turn it by `angle` degrees about its middle, so neighbouring parts don't all sit square."""
    def turn(m):
        xs, ys = path_points(m.group(1))
        return turned(m.group(0), (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, angle)

    # the bar is drawn 'l20.7,0.0' (PJ301M, knob, switch) or 'h20.7' (PJ301M-dark)
    # the knob's art carries a second copy of everything (an unused off-page layer): turn every bar
    src, n = re.subn(r'<path\b[^>]*?\sd="([^"]*(?:l2\d\.\d+,0\.0|h2\d\.\d)[^"]*)"[^>]*/>', turn, src, flags=re.S)
    assert n >= 1
    return src


# Every jack, knob and switch gets its own nut angle, as it ends up on the panel: twelve slots 15 degrees apart and
# offset 7.5 so none sits square, each jittered by up to 3 degrees, so no two nuts sit within 9 degrees of each other.
# The two switches, side by side, take diagonal slots (30-60 degrees off square); the rest are dealt out at random.
# A fixed seed keeps the panel the same from build to build.
NUT = random.Random(7)
SLOTS = [i * 15 + 7.5 + NUT.uniform(-3, 3) for i in range(12)]
DIAGONAL = [a for a in SLOTS if 30 < a % 90 < 60]
# ... and not mirror images of each other (a + b near 180 reads as a deliberate V)
SWITCH_NUTS = NUT.choice([(a, b) for a in DIAGONAL for b in DIAGONAL if a != b and abs(a + b - 180) > 20])
REST = [a for a in SLOTS if a not in SWITCH_NUTS]
NUT.shuffle(REST)
JACK_NUTS, KNOB_NUTS = REST[:8], REST[8:]                 # jacks in the order MoireWidget adds them
SWITCH_NUTS = [a + 90 for a in SWITCH_NUTS]               # the switch art is turned -90 after its nut is turned


def component(name):
    base = Path(RACK_SYSTEM) / "res" / "ComponentLibrary" if RACK_SYSTEM else VENDOR
    return (base / name).read_text()


def restop(src, gid, top, bottom):
    """Recolour the two stops of gradient `gid`."""
    m = re.search(rf'<linearGradient id="{gid}".*?</linearGradient>', src, re.S)
    g = re.sub(r"stop-color:#[0-9A-Fa-f]{6}", "stop-color:#__", m.group(0)).replace("#__", top, 1).replace("#__", bottom, 1)
    return src[:m.start()] + g + src[m.end():]


def knob_bg(nut, colours=(KNOB_RIM, KNOB_SIDE, KNOB_FACE), shine=KNOB_SHINE):
    """Rack's Befaco tiny knob back (bezel and cap; only the pointer dot turns), with a black cap by default."""
    src = turn_nut(component("BefacoTinyKnobWhite_bg.svg"), nut)
    for gid, (top, bottom) in zip(("path109732_7_", "path109732_8_", "path109732_9_"), colours):
        src = restop(src, gid, top, bottom)
    return src.replace('<ellipse opacity="0.9" fill="url(#SVGID_8_)"', f'<ellipse opacity="{shine}" fill="url(#SVGID_8_)"')


def knob_pointer(dot=KNOB_DOT):
    src = component("BefacoTinyPointBlack.svg")
    old = '<circle fill="#383838" cx="12.71435"'
    assert old in src
    return src.replace(old, f'<circle fill="{dot}" cx="12.71435"')


def upright_light(src):
    """Re-light the switch art from what ends up as the top once it is turned on its side: each gradient turns +90
    degrees about its own middle and each highlight about the dome it sits on. The nut bar keeps its gradient, since it
    already turns with the nut."""
    keep = set(re.findall(r'<ellipse[^>]*fill="url\(#([^)]+)\)', src))
    keep |= set(re.findall(r'<path\b[^>]*?fill="url\(#([^)]+)\)"[^>]*?\sd="[^"]*l2\d\.\d+,0\.0', src, re.S))

    def gradient(m):
        g = m.group(0)
        if m.group(1) in keep:
            return g
        x1, y1, x2, y2 = (float(re.search(rf'\b{k}="([^"]+)"', g).group(1)) for k in ("x1", "y1", "x2", "y2"))
        mx, my = (x1 + x2) / 2, (y1 + y2) / 2
        t = re.search(r'gradientTransform="matrix\(([^)]+)\)"', g)
        if t:
            a, b, c, d, e, f_ = (float(v) for v in re.split(r"[\s,]+", t.group(1).strip()))
            mx, my = a * mx + c * my + e, b * mx + d * my + f_
            return g.replace(t.group(0), f'gradientTransform="rotate(90 {mx:.5f} {my:.5f}) matrix({t.group(1)})"')
        return g.replace("<linearGradient ", f'<linearGradient gradientTransform="rotate(90 {mx:.5f} {my:.5f})" ', 1)

    src = re.sub(r'<linearGradient id="([^"]+)"[^>]*>', gradient, src)

    def highlight(m):  # a highlight sits on the top of a dome whose centre is about 2.4 half-heights below it
        cx, cy, ry = (float(re.search(rf'\b{k}="([^"]+)"', m.group(0)).group(1)) for k in ("cx", "cy", "ry"))
        return turned(m.group(0), cx, cy + 2.4 * ry)

    return re.sub(r"<ellipse[^>]*/>", highlight, src)


def chrome_switch(i, nut):
    """Rack's Befaco 3-way toggle, scaled and turned on its side (Befaco's top position, its value 2, points left),
    with the red lever recoloured like the knob caps; the base and nut stay chrome."""
    src = upright_light(turn_nut(component(f"BefacoSwitch_{i}.svg"), nut))
    for red, grey in (("#ED0000", KNOB_SIDE[0]), ("#C40D0D", KNOB_FACE[0]), ("#A10000", KNOB_FACE[1]), ("#730000", KNOB_RIM[1])):
        src = src.replace(red, grey).replace(red.lower(), grey)
    head = re.search(r"<svg[^>]*>", src, re.S)
    attrs = head.group(0)
    w = float(re.search(r'\bwidth="([0-9.]+)px"', attrs).group(1))
    h = float(re.search(r'\bheight="([0-9.]+)px"', attrs).group(1))
    vb = [float(v) for v in re.search(r'viewBox="([^"]+)"', attrs).group(1).split()]
    attrs = re.sub(r'\bwidth="[^"]*"', f'width="{h * SWITCH_SCALE:.4f}px"', attrs)
    attrs = re.sub(r'\bheight="[^"]*"', f'height="{w * SWITCH_SCALE:.4f}px"', attrs)
    attrs = re.sub(r'viewBox="[^"]*"', f'viewBox="0 0 {vb[3]} {vb[2]}"', attrs)
    inner = re.sub(r'<path opacity="0\.28"(?: enable-background="[^"]*")? d="([^"]+)"/>', upright_shadow,
                   src[head.end():src.rindex("</svg>")])
    inner = re.sub(r'<g opacity="0\.43">.*?</g>', upright_crescents, inner, flags=re.S)
    return f'{attrs}<g transform="translate(0 {vb[2]}) rotate(-90)">{inner}</g></svg>\n'


def reset_button(pressed):
    """RESET: a dark ring with a grey edge; the lit cap inside is the cycle LED, drawn by the module."""
    s = 2 * BUTTON_R
    c = s / 2
    edge = "#47474c" if pressed else "#55555a"
    return svg(s, s, f'<circle cx="{f(c)}" cy="{f(c)}" r="3.3" fill="#2b2b2e" stroke="{edge}" stroke-width=".2"/>')


def pill_letter(ch):
    """The letter printed over the pill window (dark, drawn over the unlit window)."""
    w, h = 4.6, 2.3
    return svg(w, h, text(ch, w / 2, h / 2 + 0.62, 1.7, fill="#1b1b1d"))


def pill_lit(ch):
    """The lit window. Rack adds lights onto what's below, so the letter is a hole in the light, not ink on it."""
    w, h = 4.6, 2.3
    letter = text(ch, w / 2, h / 2 + 0.62, 1.7)
    d = letter[letter.index(' d="') + 4:-3]
    pill = f"M1.15 0H3.45A1.15 1.15 0 0 1 3.45 2.3H1.15A1.15 1.15 0 0 1 1.15 0Z"
    return svg(w, h, f'<path fill="#ffc14d" fill-rule="evenodd" d="{pill} {d}"/>')


write("Moire.svg", panel())
(ROOT / "src" / "Moire" / "layout.hpp").write_text(layout_hpp())
print(f"LED gap {LED_GAP:.2f} mm, gaps above/below the controls {GAP_ABOVE:.2f}/{GAP_BELOW:.2f} mm, LED centre {LEDS_TOP + LEDS_H / 2:.2f}")
for n, nut in enumerate(SWITCH_NUTS):
    for v in range(3):  # file suffix = switch value; value 0 is the lever left, which is Befaco's value 2
        write(f"ChromeSwitch{n}_{v}.svg", chrome_switch(2 - v, nut))
for n, nut in enumerate(JACK_NUTS):  # Jack_0 and Jack_1 are the A and B outputs: Rack's dark-centre jack
    write(f"Jack_{n}.svg", turn_nut(component("PJ301M-dark.svg" if n < 2 else "PJ301M.svg"), nut))
for n, nut in enumerate(KNOB_NUTS):
    write(f"KnobBg_{n}.svg", knob_bg(nut))
    write(f"KnobBgShift_{n}.svg", knob_bg(nut, (SHIFT_RIM, SHIFT_SIDE, SHIFT_FACE), SHIFT_SHINE))
write("KnobPointer.svg", knob_pointer())
write("KnobPointerShift.svg", knob_pointer(SHIFT_DOT))
write("Button_0.svg", reset_button(False))
write("Button_1.svg", reset_button(True))
write("PillA.svg", pill_letter("A"))
write("PillB.svg", pill_letter("B"))
write("PillA_lit.svg", pill_lit("A"))
write("PillB_lit.svg", pill_lit("B"))
print("wrote", ", ".join(sorted(p.name for p in RES.glob("*.svg"))))
