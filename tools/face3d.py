"""Moonbitz's two pages as stomp3d scenes, in flat page positions: a wide silver powder-coated pedal (orange, white and
grey knobs, three footswitches under three ring lamps) with a charcoal Q-Link deck beside it, and a SETUP deck.
make_skin.py --scene exports them, tools/stomp3d/bake.py bakes tools/chassis*/. The control layout is fixed here;
lettering, step drawings, wordmark and subline are our own. MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import random
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin     # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
MED = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")
BOLD = os.path.join(HERE, "fonts", "TitilliumWeb-Bold.ttf")

SILVER, DECK = (203, 207, 212), (40, 42, 46)
INK = (18, 19, 22)
WHITE, GREY = (240, 242, 244), (178, 182, 188)
ORANGE = (255, 106, 26)
GLASS = (7, 8, 10)

# knob caps: style name -> Blender style, pointer colours
KNOB_STYLES = {
    "orange": dict(shape="fluted", height=.34, skirt=ORANGE, cap_color=ORANGE, cap=.84, flutes=30, depth=.045, rough=.34, coat=.45),
    "white": dict(shape="fluted", height=.34, skirt=(236, 237, 236), cap_color=(244, 245, 243), cap=.84, flutes=30, depth=.045, rough=.32, coat=.45),
    "grey": dict(shape="fluted", height=.34, skirt=(184, 187, 191), cap_color=(196, 199, 203), cap=.84, flutes=30, depth=.045, rough=.36, coat=.35),
}
POINTERS = {"orange": dict(color=(255, 250, 244), edge=(130, 36, 10, 200), width=4.4, r1=.82),
            "white": dict(color=(14, 15, 18), edge=(255, 255, 255, 120), width=4.4, r1=.82),
            "grey": dict(color=(255, 255, 255), edge=(40, 42, 48, 230), width=4.4, r1=.82)}

PEDAL = (13, 90, 757, 494)
SHEET = (790, 14, 476, 600)
NUTS = ((157, "CV OUT"), (270, "OUTPUT"), (448, "+9VDC"), (531, "INPUT"), (634, "EXP / CV IN"), (726, "SYNC IN"))

# the face: parameter -> (x, y, diameter, style); positions are fixed here
FACE = {"Step Size": (86, 176, 60, "orange"), "Mode": (241, 210, 60, "orange"), "Rate": (162, 280, 60, "orange"),
        "Crush": (86, 344, 60, "grey"), "Sample Rate": (241, 380, 60, "grey"), "Clock": (392, 180, 82, "orange"),
        "Repeat Level": (392, 318, 60, "grey"), "Time": (540, 380, 60, "grey"), "Feedback": (704, 344, 60, "grey"),
        "Diffusion": (540, 210, 60, "white"), "Reverb Level": (624, 276, 60, "white"), "Filter": (704, 180, 60, "white")}
# what is printed under each face knob (both "FX LEVEL")
NAMES = {"Step Size": "STEP SIZE", "Mode": "MODE", "Rate": "RATE", "Crush": "CRUSH", "Sample Rate": "SAMPLE RATE", "Clock": "CLOCK",
         "Repeat Level": "FX LEVEL", "Time": "TIME", "Feedback": "FEEDBACK", "Diffusion": "DIFFUSION", "Reverb Level": "FX LEVEL", "Filter": "FILTER"}
NAME_DY = {"Step Size": 73, "Mode": 66, "Clock": 61}
LAMP_Y, TAP_Y, FOOT_Y, FOOT_D, FOOT_NAME_Y = 436, 464, 520, 68, 567
FOOT_X = (86, 392, 702)
STEP_WORDS = ("tiny", "m2", "M2", "m3", "M3", "P4", "P5", "m6", "M6", "m7", "M7", "oct")

# deck
COL_X = (850, 968, 1087, 1206)
HEADS = (("SEQUENCE", ORANGE), ("CLOCK", ORANGE), ("REPEAT", GREY), ("AMBIENCE", WHITE))
ROW_LABEL, ROW_KNOB, ROW_VAL = (72, 208, 344, 478), (118, 254, 390, 524), (166, 302, 438, 572)
SETUP_X = (250, 640, 1030)
S_LABEL, S_KNOB, S_VAL = (130, 248, 368, 488), (174, 292, 412, 532), (220, 338, 458, 578)


def _scene(slabs):
    return stomp3d.Scene(slabs=slabs, styles=KNOB_STYLES, camera=dict(zoom=.985, sy=-.006, tilt=11.0))


def _speckle(pr, rect, seed, n, dark=(0, 60, 110), op=.14):
    """The grain of the powder coat."""
    r = random.Random(seed)
    x, y, w, h = rect
    with pr.layer(opacity=op) as d:
        for _ in range(n):
            cx, cy = r.uniform(x + 8, x + w - 8), r.uniform(y + 8, y + h - 8)
            v = r.choice(dark + (255,))
            d.ellipse([cx - .7, cy - .7, cx + .7, cy + .7], fill=(v, v, v))


def _at(cx, cy, r, v, sweep=300.0):
    """The point at radius r where a knob's pointer stands at value v."""
    a = math.radians(-sweep / 2 + sweep * v)
    return cx + r * math.sin(a), cy - r * math.cos(a)


def _step_glyph(pr, cx, cy, mode):
    """A little staircase for each of the eleven sequencer modes."""
    up = {0: [0, 1], 1: [0, 1, 2], 2: [0, 1, 2, 3], 3: [0, 1]}
    if mode < 4:
        steps = up[mode]
    elif mode < 8:
        steps = up[mode - 4][::-1]
    else:
        steps = {8: [1, 2, 1, 0], 9: [1, 2, 0], 10: [2, 0, 3, 1]}[mode]
    n, top = len(steps), max(steps) or 1
    w, h = (17.0, 13.0) if mode in (3, 7, 9) else (14.0, 11.0)
    x0, y0 = cx - w / 2, cy + h / 2
    pts = []
    for i, s in enumerate(steps):
        y = y0 - h * s / top
        pts += [(x0 + w * i / n, y), (x0 + w * (i + 1) / n, y)]
    pr.d.line(pts, fill=INK + (255,), width=2.1, joint=None, caps=False)
    if mode in (3, 7, 9):                                    # "all the way": a small lying eight on the riser
        ix = cx if mode != 9 else x0 + w * 2 / 3
        pr.d.ellipse([ix - 6, cy - 3.6, ix + 6, cy + 3.6], fill=SILVER + (255,))
        pr.d.line([(ix + 5 * math.sin(t), cy + 2.7 * math.sin(2 * t)) for t in [i * math.pi / 20 for i in range(41)]], fill=INK + (255,), width=1.5, caps=False)


def _slanted(sc, xy, s, size, fill, shear=.21):
    """Sloped capitals, centred on xy (no italic cut of this face ships, so the upright one is sheared)."""
    f = ImageFont.truetype(SEMI, int(size * stomp3d.K))
    cap = f.getbbox("H")
    w, h = f.getlength(s) + .4 * stomp3d.K * (len(s) - 1), cap[3] - cap[1]
    pad = int(h)
    im = Image.new("RGBA", (int(w) + 2 * pad, int(h) + 2 * pad), tuple(fill) + (0,))
    d = ImageDraw.Draw(im)
    x = pad
    for c in s:
        d.text((x, pad - cap[1]), c, font=f, fill=tuple(fill) + (255,))
        x += f.getlength(c) + .4 * stomp3d.K
    im = im.transform(im.size, Image.AFFINE, (1, shear, -shear * (pad + h / 2), 0, 1, 0), resample=Image.BICUBIC)
    K = stomp3d.K
    sc.print.paste(im, xy[0] - im.width / K / 2, xy[1] - im.height / K / 2)
    sc.print.note(s, (xy[0] - w / K / 2, xy[1] - h / K / 2, xy[0] + w / K / 2, xy[1] + h / K / 2), size, fill)


def wordmark(sc, x, y):
    """MOON light, BITZ bold, and a subline of little moon phases for bits."""
    pr = sc.print
    wa, wb = stomp3d.text_width(MED, 38, "MOON", 1.0), stomp3d.text_width(BOLD, 36, "BITZ", 1.0)
    left = x - (wa + wb + 2) / 2
    pr.text((left, y), "MOON", MED, 38, INK, track=1.0, anchor="lm")
    pr.text((left + wa + 2, y), "BITZ", BOLD, 36, INK, track=1.0, anchor="lm")
    bits = "1011001110100101"
    step = (wa + wb - 2) / (len(bits) - 1)
    for i, b in enumerate(bits):
        cx = left + 2 + i * step
        pr.d.ellipse([cx - 3.2, y + 24, cx + 3.2, y + 30.4], fill=INK + (255,))
        if b == "0":
            pr.d.ellipse([cx - .9, y + 24.6, cx + 2.9, y + 29.8], fill=SILVER + (255,))
    pr.note("wordmark subline", [left - 2, y + 23, left + wa + wb, y + 31], 17, INK)


def pedal_print(sc):
    pr = sc.print
    _speckle(pr, PEDAL, 9, 7000, op=.19)
    for x, t in NUTS:
        pr.text((x, PEDAL[1] + 19), t, BOLD, 17, INK, track=.2)
    # the supply's polarity sign under +9VDC: plus, centre pin, minus
    x, y = NUTS[2][0], PEDAL[1] + 36
    for cx, t in ((x - 17, "+"), (x + 17, "-")):
        pr.d.ellipse([cx - 5.5, y - 5.5, cx + 5.5, y + 5.5], outline=INK + (255,), width=1.5)
        pr.d.line([(cx - 3, y), (cx + 3, y)], fill=INK + (255,), width=1.5, caps=False)
        if t == "+":
            pr.d.line([(cx, y - 3), (cx, y + 3)], fill=INK + (255,), width=1.5, caps=False)
    pr.d.arc([x - 6, y - 6, x + 6, y + 6], 40, 320, fill=INK + (255,), width=1.6)
    pr.d.ellipse([x - 2, y - 2, x + 2, y + 2], fill=INK + (255,))
    pr.d.line([(x - 11.5, y), (x - 2, y)], fill=INK + (255,), width=1.4, caps=False)
    pr.d.line([(x + 6, y), (x + 11.5, y)], fill=INK + (255,), width=1.4, caps=False)
    pr.note("polarity sign", [x - 23, y - 7, x + 23, y + 7], 17, INK)
    for p, (x, y, d, _) in FACE.items():
        pr.text((x, y + NAME_DY.get(p, 48)), NAMES[p], BOLD, 20, INK, track=.2)
    # a soft glow ring under the three sequencer knobs and the clock
    for p in ("Step Size", "Mode", "Rate", "Clock"):
        x, y, d, _ = FACE[p]
        with pr.layer(opacity=.30, blur=6) as g:
            g.ellipse([x - d / 2 - 5, y - d / 2 - 3, x + d / 2 + 5, y + d / 2 + 7], fill=ORANGE + (255,))
    # step size: the twelve intervals round the knob
    x, y, d, _ = FACE["Step Size"]
    for i, t in enumerate(STEP_WORDS):
        v = i / 11
        th = -150 + 300 * v                                  # words run round the knob, upright side out at the top
        turn = -th if abs(th) <= 100 else 180 - th
        cx, cy = _at(x, y, d / 2 + 24, v)
        pr.text((cx, cy), t, SEMI, 17, INK, track=0, angle=turn, check=False)
        half = max(7.0, stomp3d.text_width(SEMI, 17, t, 0) / 2 * abs(math.cos(math.radians(th))) + 6 * abs(math.sin(math.radians(th))))
        pr.note(t, (cx - half, cy - 7, cx + half, cy + 7), 17, INK)
        if i < 11:                                           # a bar between each pair
            a, b = _at(x, y, d / 2 + 24, v + 1 / 22)
            pr.d.ellipse([a - 1.6, b - 1.6, a + 1.6, b + 1.6], fill=ORANGE + (255,))
    # mode: eleven little staircases
    x, y, d, _ = FACE["Mode"]
    for i in range(11):
        v = i / 10
        pr.d.line([_at(x, y, d / 2 + 4, v), _at(x, y, d / 2 + 11, v)], fill=INK + (255,), width=1.4)
        _step_glyph(pr, *_at(x, y, d / 2 + 24, v), mode=i)
        a, b = _at(x, y, d / 2 + 23, v)
        pr.note("mode glyph %d" % i, [a - 8, b - 8, a + 9, b + 8], 17, INK)
    x, y, d, _ = FACE["Clock"]
    pr.text((x, y - d / 2 - 17), "36k", SEMI, 17, INK, track=0)
    pr.text((x - 49, y + 36), "1k", SEMI, 17, INK, track=0)
    pr.text((x + 51, y + 36), "72k", SEMI, 17, INK, track=0)
    x, y, d, _ = FACE["Crush"]
    pr.text((x - 41, y + 27), "DELAY", SEMI, 17, INK, track=0)
    pr.text((x + 45, y + 25), "DRY", SEMI, 17, INK, track=0)
    x, y, d, _ = FACE["Feedback"]
    ix, iy = x + 42, y + 24
    pr.d.line([(ix + 10 * math.sin(t), iy + 5 * math.sin(2 * t)) for t in [i * math.pi / 30 for i in range(61)]], fill=INK + (255,), width=2.2, caps=False)
    pr.note("infinity", [ix - 11, iy - 6, ix + 11, iy + 6], 17, INK)
    for x, t in zip(FOOT_X, ("TAP", "KILL DRY", "KILL DRY")):
        _slanted(sc, (x, TAP_Y), t, 20, INK)
    for x, t in zip(FOOT_X, ("SEQUENCER", "DIGITAL REPEATER", "AMBIENCE")):
        pr.text((x, FOOT_NAME_Y), t, BOLD, 20, INK, track=.4)
    wordmark(sc, 236, 508)
    pr.mark(gc_mark, 556, 516, 96, INK)


def deck_print(sc):
    pr = sc.print
    _speckle(pr, SHEET, 21, 1800, dark=(0, 0, 90), op=.16)
    for x, (t, c) in zip(COL_X, HEADS):
        pr.text((x, 40), t, BOLD, 19, c, track=1.0)
        pr.d.rounded_rectangle([x - 56, 54, x + 56, 606], radius=10, outline=(104, 108, 116, 255), width=1.6)
        pr.d.line([(x - 40, 54), (x + 40, 54)], fill=c + (255,), width=3.0)


def setup_print(sc):
    pr = sc.print
    _speckle(pr, (26, 14, 1228, 600), 31, 3600, dark=(0, 0, 90), op=.16)
    wa = stomp3d.text_width(MED, 34, "MOON", 1.0)
    pr.text((56, 46), "MOON", MED, 34, WHITE, track=1.0, anchor="lm")
    pr.text((56 + wa + 2, 46), "BITZ", BOLD, 32, WHITE, track=1.0, anchor="lm")
    pr.text((640, 46), "SEQUENCER, DRY PATHS AND CLOCK", BOLD, 21, GREY, track=1.8)
    pr.mark(gc_mark, 1178, 46, 92, WHITE)
    for x, (t, c) in zip(SETUP_X, (("SEQUENCER CLOCK", ORANGE), ("ROUTING", WHITE), ("CHARACTER", GREY))):
        pr.d.rounded_rectangle([x - 178, 76, x + 178, 608], radius=12, outline=(104, 108, 116, 255), width=1.6)
        pr.d.line([(x - 130, 76), (x + 130, 76)], fill=c + (255,), width=3.0)
        pr.text((x, 98), t, BOLD, 20, c, track=2.0)


def _labels(sc, widgets):
    for w in widgets:
        if w.get("label"):
            sc.print.text(w["label_at"], w["label"], BOLD, w.get("label_size", 20), w.get("label_col", WHITE), track=.3)


def build(page, widgets):
    if page == "pedal":
        slabs = [dict(id="pedal", rect=list(PEDAL), height=.55, radius=12, color=SILVER, finish="powder", bevel=.09),
                 dict(id="deck", rect=list(SHEET), height=.30, radius=16, color=DECK, finish="satin", bevel=.06)]
        slabs += [dict(id="nut%d" % i, rect=[x - 16, PEDAL[1] - 24, 32, 23], height=.66, radius=8, color=(150, 153, 160), finish="brushed", bevel=.1)
                  for i, (x, _) in enumerate(NUTS)]
        sc = _scene(slabs)
        pedal_print(sc)
        deck_print(sc)
    else:
        sc = _scene([dict(id="setup", rect=[26, 14, 1228, 600], height=.34, radius=16, color=DECK, finish="satin", bevel=.06)])
        setup_print(sc)
    _labels(sc, widgets)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=(92, 96, 104), key=(30, 31, 35))
    return sc
