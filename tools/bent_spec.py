"""bent_spec.py - Moonbitz's BENT page: what goes on its board (drawn by tools/bent_board.py, the family's shared board;
this file only says what is on this plugin's board).

The bends are the two digital sides' own weak spots:
  JITTER  the master crystal shakes          STUCK   one address line of the repeat memory held
  ROT     stored bits rot a little each pass  WHINE   the clock bleeds into the audio
  CROSS   repeater and ambience cross-wired   STARVE  the supply sags
  SLIP    the sequencer skips and stumbles    BEND    the toggle that switches all of it in
Tangerine-rust solder mask with cream print, a small satellite in the copper, REV GC-209.

Q-Links in COLUMNS; bent_board.py stays byte-identical to the family's master (layout registered at run time).
MIT, (c) 2026 GreasyCratez.
"""
import math

from PIL import Image, ImageDraw

import bent_board as bb

bb.MASKS["tangerinerust"] = dict(sub=(96, 40, 16), pour=(168, 74, 30), hi=(186, 88, 38), hi2=(222, 120, 60), hatch=(204, 100, 46),
                                 panel=(54, 22, 10), line=(255, 244, 226), dim=(246, 214, 184), edge=(46, 18, 8), bevel=(214, 112, 56))

_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    if kind != "satellite":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    oval = lambda cx, cy, rx, ry, fill=255: d.ellipse([at(cx - rx, cy - ry), at(cx + rx, cy + ry)], fill=fill)  # noqa: E731
    line = lambda pts, wd, fill=255: d.line([at(*p) for p in pts], fill=fill, width=int(bb.P(wd * s)), joint="curve")  # noqa: E731
    d.rounded_rectangle([at(62, 62), at(104, 112)], radius=bb.P(6 * s), fill=255)              # body
    for x0 in (2, 116):                                                                        # two solar wings
        d.rectangle([at(x0, 68), at(x0 + 48, 106)], fill=255)
        for k in (1, 2, 3):
            line([(x0 + 12 * k, 68), (x0 + 12 * k, 106)], 2.4, 0)
        line([(x0, 87), (x0 + 48, 87)], 2.4, 0)
    line([(50, 87), (62, 87)], 5)
    line([(104, 87), (116, 87)], 5)
    d.chord([at(58, 14), at(108, 56)], 0, 180, fill=255)                                       # dish
    line([(83, 56), (83, 62)], 5)
    line([(83, 40), (83, 8)], 3)
    oval(83, 8, 5, 5)
    oval(83, 87, 11, 11, 0)                                                                    # porthole
    oval(86, 84, 3.5, 3.5)
    line([(70, 112), (58, 134)], 3)
    line([(96, 112), (108, 134)], 3)
    for r in (16, 28):                                                                         # it is calling home
        d.arc([at(83 - r, 8 - r), at(83 + r, 8 + r)], 200, 250, fill=255, width=int(bb.P(2.6 * s)))
        d.arc([at(83 - r, 8 - r), at(83 + r, 8 + r)], 290, 340, fill=255, width=int(bb.P(2.6 * s)))
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout -----------------------------------------------------------------------------------------
COL_X = (40, 962)
ROW_Y = (44, 186, 328, 470)


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":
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


def parts(d, lyr):
    _ = lyr
    ink = (255, 244, 226, 255)
    green, blue = (60, 240, 190, 255), (120, 200, 255, 255)
    d.rounded_rectangle([bb.P(486), bb.P(556), bb.P(954), bb.P(587)], radius=bb.P(10), fill=(54, 22, 10, 255))
    for i, t in enumerate(("ADR0", "ADR1", "ADR2", "ADR3")):                      # the address lines
        bb.dip(d, 500 + 92 * i, 116, 8, 66, 40, (t,), socket=False, print_size=13)
    for xy, t, c in (((640, 162), "TWO CHIPS, ONE CLOCK", ink), ((452, 74), "held line", green), ((494, 512), "rots", ink), ((800, 512), "starved", blue), ((862, 290), "bleed", ink)):
        bb.silk_text(d, xy, t, 17, fill=c, bold=True, anchor="mm")
    pts = [(bb.P(446 + 8 * k), bb.P(218 + ((k * 7919) % 31) - 15)) for k in range(40)]     # a trace in silkscreen
    d.line(pts, fill=green, width=int(bb.P(2.4)))
    bb.dip(d, 494, 470, 8, 80, 34, ("DELAY",), socket=False, print_size=13)
    bb.dip(d, 800, 470, 8, 80, 34, ("REVERB",), socket=False, print_size=13)
    bb.trimpot(d, 806, 260, 28, 65)
    bb.ceramic(d, 472, 300, 13, "22p")
    bb.glass_diode(d, 470, 380, (178, 110, 80), (30, 30, 30))
    bb.film_box(d, 788, 350, 50, 26, "XTAL")


SPEC = dict(
    mask="tangerinerust",
    title="MOONBITZ",
    rev="REV GC-209",
    mascot=("satellite", 560, 270, 1.05),
    seed=209,
    top=[
        dict(kind="knob", param="Jitter", name="Jitter", pad_dx=LPAD, to=(470, 380), path=[lpad(0), (384, lpad(0)[1]), (384, 364), (400, 380), (470, 380)]),
        dict(kind="knob", param="Stuck", name="Stuck", pad_dx=LPAD, to=(470, 116), path=[lpad(1), (366, lpad(1)[1]), (366, 136), (386, 116), (470, 116)]),
        dict(kind="knob", param="Rot", name="Rot", pad_dx=LPAD, to=(459, 300), path=[lpad(2), (366, lpad(2)[1]), (402, 300), (459, 300)]),
        dict(kind="knob", param="Whine", name="Whine", pad_dx=LPAD, to=(452, 540), path=[lpad(3), (366, lpad(3)[1]), (400, 540), (452, 540)]),
    ],
    bottom=[
        dict(kind="knob", param="Cross", name="Cross", pad_dx=RPAD, to=(806, 246), path=[rpad(0), (906, rpad(0)[1]), (906, 230), (890, 246), (806, 246)]),
        dict(kind="knob", param="Starve", name="Starve", pad_dx=RPAD, to=(838, 470), path=[rpad(1), (920, rpad(1)[1]), (920, 454), (904, 470), (838, 470)]),
        dict(kind="knob", param="Slip", name="Slip", pad_dx=RPAD, to=(813, 350), path=[rpad(2), (936, rpad(2)[1]), (936, 366), (920, 350), (813, 350)]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(532, 116), (560, 116)], [(624, 116), (652, 116)], [(716, 116), (744, 116)],
        [(534, 470), (760, 470)],
        [(486, 300), (540, 300), (560, 320)],
        [(792, 260), (760, 260), (730, 290)],
        [(762, 350), (720, 350)],
    ],
    vias=[(560, 320), (730, 290)],
    parts=parts,
    tape=[],
    wires=[((494, 500), (620, 540), (720, 420), (788, 366), (0, 160, 120))],
    leads=[],
    glue=[],
    kapton=[],
    sticker=(706, 50, 5),
    notes=[],
    arrows=[],
    skulls=[(650, 514, 11)],
    stars=[(560, 52), (930, 560)],
    tag=(744, 512),
    legend=(574, 566),
)

PRODUCT = "Moonbitz"
TABS = ["PEDAL", "SETUP", "BENT"]
ACTIVE = 2
DEMO = {"Jitter": (0.35, "35 %"), "Stuck": (0.5, "50 %"), "Rot": (0.15, "15 %"), "Whine": (0.0, "Off"),
        "Cross": (0.45, "45 %"), "Starve": (0.6, "60 %"), "Slip": (0.2, "20 %"), "Bend": (1, "")}
