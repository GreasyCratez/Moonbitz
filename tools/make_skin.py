#!/usr/bin/env python3
"""Moonbitz skin: writes the Plugin Skins folder (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL  the pedal's own face (twelve knobs, three footswitches, three ring lamps) and a Q-Link deck of four columns.
  SETUP  sequencer clock, routing and character, three Q-Link columns.
  BENT   the circuit-bent board (tools/bent_board.py + tools/bent_spec.py).

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir> [--page setup]]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import os
import shutil
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import Obj, obj, dump_json, component_definition, knob_overlay_data, overlay_component  # noqa: E402
import bent_board  # noqa: E402
import bent_spec   # noqa: E402
import face3d as F  # noqa: E402
import params as T  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

PAGES = ("pedal", "setup")
TITLES = ("PEDAL", "SETUP")
CHASSIS = {"pedal": "chassis", "setup": "chassis_setup"}
VALUE_COL = (240, 244, 248)
P = {n: i for i, n in enumerate(T.NAMES)}
BGC = "ff4a3424"                                        # the desk's brown, so a late picture never flashes grey

# Q-Link columns, top to bottom
COLUMNS = {
    "pedal": [["Step Size", "Mode", "Rate", "Sequencer"], ["Clock", "Crush", "Sample Rate", "Volume"],
              ["Repeat Level", "Time", "Feedback", "Repeater"], ["Reverb Level", "Diffusion", "Filter", "Ambience"]],
    "setup": [["Seq Clock", "Division", "Tap", "Step"], ["Clock Moves", "Kill Dry Rep", "Kill Dry Amb", "Tails"],
              ["Step Glide", "Width", "Clock Noise", "Volume"]],
}
# the deck's printed words (the pedal page's two levels are told apart by their column heads)
LABELS = {"Step Size": "STEP SIZE", "Sample Rate": "SAMPLE RATE", "Repeat Level": "FX LEVEL", "Reverb Level": "FX LEVEL",
          "Seq Clock": "SEQ CLOCK", "Step": "STEP ONCE", "Tap": "TAP TEMPO", "Clock Moves": "CLOCK MOVES",
          "Kill Dry Rep": "REPEATER DRY", "Kill Dry Amb": "AMBIENCE DRY", "Tails": "TAILS", "Step Glide": "STEP GLIDE",
          "Clock Noise": "CLOCK NOISE", "Volume": "VOLUME", "Sequencer": "SEQUENCER", "Repeater": "REPEATER", "Ambience": "AMBIENCE"}
# cap colours of the deck knobs
CAPS = {"Step Size": "orange", "Mode": "orange", "Rate": "orange", "Clock": "orange", "Seq Clock": "orange", "Division": "orange",
        "Diffusion": "white", "Reverb Level": "white", "Filter": "white", "Volume": "white"}
# keys: parameter -> (word unlit, word lit, lamp colour, momentary)
KEYS = {"Sequencer": ("OFF", "RUN", (255, 120, 40), False), "Repeater": ("OFF", "ON", (255, 120, 40), False),
        "Ambience": ("OFF", "ON", (255, 120, 40), False), "Tap": ("TAP", None, (255, 120, 40), True),
        "Step": ("STEP", None, (255, 120, 40), True), "Kill Dry Rep": ("KEPT", "KILLED", (255, 70, 46), False),
        "Kill Dry Amb": ("KEPT", "KILLED", (255, 70, 46), False), "Tails": ("CUT", "RING", (255, 120, 40), False)}
LAMPS = (("Tap", True), ("Kill Dry Rep", False), ("Kill Dry Amb", False))
FEET = ("Sequencer", "Repeater", "Ambience")


def H(name):
    return "Parameter %d" % P[name]


def lamp_art(d, cx, cy, s, on):
    """The engraved line on the chrome ring over a footswitch (its lens is lens_picture)."""
    r = 11 * s
    d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(46, 48, 54, 255), width=int(1.8 * s))


def deck(wg, names, x, row, ys):
    p = names
    lab, knob_y, val_y = (v[row] for v in ys)
    if p in KEYS:
        off, on, col, mom = KEYS[p]
        wg.append(dict(kind="button", id="d " + p, param=p, cx=x, cy=knob_y + 22, w=100, h=64, sizes=[21], text=off, text_on=on, lit=col,
                       color=(32, 33, 38), ink=F.WHITE, ink_on=(12, 8, 6), off="key_%s_off.png" % p.replace(" ", "_").lower(),
                       on="key_%s_on.png" % p.replace(" ", "_").lower(), pad=3, pad_y=10, pure=1.1, glow=.6, momentary=mom,
                       label=LABELS.get(p, p.upper()), label_at=(x, lab), label_size=18 if p in FEET else 20))
    else:
        wg.append(dict(kind="knob", id="d " + p, param=p, cx=x, cy=knob_y, size=54, style=CAPS.get(p, "grey"), wy=val_y, ww=104, wh=28,
                       label=LABELS.get(p, p.upper()), label_at=(x, lab), label_size=17 if p == "Sample Rate" else 20))


def page_widgets(page):
    wg = []
    if page == "setup":
        for c, names in enumerate(COLUMNS[page]):
            for r, p in enumerate(names):
                deck(wg, p, F.SETUP_X[c], r, (F.S_LABEL, F.S_KNOB, F.S_VAL))
        return wg
    for (p, mom), x in zip(LAMPS, F.FOOT_X):
        n = p.replace(" ", "_").lower()
        wg.append(dict(kind="button", id="lamp key " + p, param=p, cx=x, cy=F.LAMP_Y, size=34, draw=lamp_art, lit=(255, 84, 40),
                       color=(206, 208, 214), off="ring_%s_off.png" % n, on="ring_%s_on.png" % n, pad=16, pad_y=16, glow=.5, momentary=mom))
    for p, x in zip(FEET, F.FOOT_X):
        wg.append(dict(kind="stomp", id="stomp " + p, param=p, cx=x, cy=F.FOOT_Y, size=F.FOOT_D))
    for p, (x, y, d, style) in F.FACE.items():
        wg.append(dict(kind="knob", id="p " + p, param=p, cx=x, cy=y, size=d, style=style, wy=None))
    for c, names in enumerate(COLUMNS[page]):
        for r, p in enumerate(names):
            deck(wg, p, F.COL_X[c], r, (F.ROW_LABEL, F.ROW_KNOB, F.ROW_VAL))
    return wg


def parts(ch, face, save):
    skin.save_parts(ch, face, save, F.POINTERS, F.SEMI)


def lens_picture(w, on):
    """The clear lamp in a chrome ring: smoked glass, or lit orange with its glow spilling over the ring."""
    S = 4
    bw, bh = w["box"][2:]
    im = Image.new("RGBA", (bw * S, bh * S), (255, 96, 30, 0))
    c = (bw * S / 2, bh * S / 2)
    disc = lambda d, r, **kw: d.ellipse([c[0] - r * S, c[1] - r * S, c[0] + r * S, c[1] + r * S], **kw)  # noqa: E731
    if on:
        glow = Image.new("L", im.size, 0)
        disc(ImageDraw.Draw(glow), 17, fill=150)
        im.putalpha(glow.filter(ImageFilter.GaussianBlur(5 * S)))
    lens = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(lens)
    ramp = [(9.5, (30, 31, 35)), (8.2, (255, 84, 24)), (6.0, (255, 132, 60)), (3.6, (255, 214, 160))] if on else \
           [(9.5, (30, 31, 35)), (8.2, (104, 108, 116)), (6.0, (140, 144, 152)), (3.6, (166, 170, 178))]
    for r, col in ramp:
        disc(d, r, fill=col + (255,))
    d.ellipse([c[0] - 4.6 * S, c[1] - 5.6 * S, c[0] - .8 * S, c[1] - 2.8 * S], fill=(255, 255, 255, 210))
    im.alpha_composite(lens)
    return im.resize((bw, bh), Image.LANCZOS)


def ring_picture(im, on):
    """Only the ring of a lamp key (the lens shows through its middle); killed dry = the ring turns red."""
    S = 4
    w, h = im.size
    mask = Image.new("L", (w * S, h * S), 0)
    d = ImageDraw.Draw(mask)
    disc = lambda dr, r, **kw: dr.ellipse([w * S / 2 - r * S, h * S / 2 - r * S, w * S / 2 + r * S, h * S / 2 + r * S], **kw)  # noqa: E731
    disc(d, 19, fill=255)
    disc(d, 8.6, fill=0)
    out = im.convert("RGBA")
    out.putalpha(ImageChops.multiply(out.getchannel("A"), mask.resize((w, h), Image.LANCZOS)))
    if on:
        ring = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
        disc(ImageDraw.Draw(ring), 16.4, outline=(232, 32, 24, 255), width=int(4.6 * S))
        out.alpha_composite(ring.resize((w, h), Image.LANCZOS))
    return out


def lamps(face, assets, save):
    """The lamp over each switch says whether its section runs, as on the pedal; its ring is the TAP / KILL DRY key."""
    for (p, _), foot in zip(LAMPS, FEET):
        w = next(v for v in face if v["id"] == "lamp key " + p)
        led = dict(kind="led", id="lamp " + foot, param=foot, box=list(w["box"]), strip="pedal_led_%s.png" % foot.lower(), frames=2)
        a, b = lens_picture(led, False), lens_picture(led, True)
        strip = Image.new("RGBA", (a.width, a.height * 2))
        strip.paste(a, (0, 0))
        strip.paste(b, (0, a.height))
        save(led["strip"], strip)
        off = assets[w["off"]]
        save(w["off"], ring_picture(off, False))
        if not w.get("momentary"):
            save(w["on"], ring_picture(off, True))
        face.insert(0, led)


def page_children(face):
    order = {"led": 0, "knob": 1, "button": 2, "stomp": 3}
    return [skin.entry_for(w, H, [("Data", H(w["param"]))]) for w in sorted(face, key=lambda w_: order[w_["kind"]])]


def name_cells(ch, face):
    """A named knob's cell takes in its name, so the Q-Link frame fits what is seen."""
    for w in face:
        if w["kind"] == "knob" and w.get("label"):
            x, y, cw, h = w["cell"]
            up = max(0, y - int(round(ch.at(*w["label_at"])[1] - 11)))
            w["cell"] = [x, y - up, cw, h + up]
            for k in ("knob", "value"):
                w[k] = [w[k][0], w[k][1] + up] + list(w[k][2:])


def rects_of(page, face):
    """One frame per Q-Link column, round its deck controls and their names; all of one height."""
    q = [list(map(int, skin.qrect([w for w in face if " d " in w["id"]], c, pad=0).split())) for c in COLUMNS[page]]
    top, bot = min(v[1] for v in q) - 5, max(v[1] + v[3] for v in q) + 5
    side = 2 if page == "pedal" else 24
    return ["%d %d %d %d" % (x - side, top, w + 2 * side, bot - top) for x, y, w, h in q]


def build_tui(faces, cells, rects):
    defs = list(cells.items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))

    def tab(name, i, kids, bg, q):
        return obj(("version", 1), ("tabName", name), ("fnKeyIndex", i), ("fnKeySubIndex", 0),
                   ("componentDefinition", component_definition([], kids, BGC, bg_image=bg)), ("qlinkBoundsData", q))
    tabs = [tab(t, i, page_children(faces[p]), "bg_%s.png" % p, rects[p]) for i, (p, t) in enumerate(zip(PAGES, TITLES))]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(tab("BENT", len(PAGES), bchildren, "bg_bent.png", brects))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in T.CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in T.BOOLS]
    names = [k for k, _ in defs]
    if len(set(names)) != len(names):
        sys.exit("make_skin: a definition name is used twice")
    return obj(("pageData", obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []), ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))))


def build_qlinks():
    def qmap(cols):
        m = {}
        for c, params in enumerate(cols):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    pages = [(i + 1, COLUMNS[p]) for i, p in enumerate(PAGES)] + [(len(PAGES) + 1, bent_spec.qlink_columns(bent_spec.SPEC))]
    entries = [obj(("Tab", t), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(c))) for t, c in pages]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(COLUMNS["pedal"])))


def render_preview(bg, face, assets, rects=(), demo=None, texts=None):
    norm = lambda p: float((demo or {}).get(p, T.DEFAULTS.get(p, 0)))  # noqa: E731
    text = {**T.TEXTS, **(texts or {})}
    im = bg.convert("RGBA")
    font = ImageFont.truetype(F.SEMI, 22)
    for w in face:
        skin.preview(im, w, assets, norm, text.get(w["param"], ""), font, VALUE_COL)
    for q in rects:
        x, y, w_, h = map(int, q.split())
        ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene")
    ap.add_argument("--page")
    a = ap.parse_args()
    if a.scene:
        page = a.page or "pedal"
        F.build(page, [{k: v for k, v in w.items() if k != "draw"} for w in page_widgets(page)]).export(a.scene)
        return
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    faces, bgs, rects = {}, {}, {}
    for p in PAGES:
        ch = stomp3d.Chassis(os.path.join(HERE, CHASSIS[p]))
        face = skin.place(ch, page_widgets(p))
        name_cells(ch, face)
        for w in face:
            if w["kind"] == "button":
                w["on"], w["off"] = p + "_" + w["on"], p + "_" + w["off"]
            if w["kind"] == "led":
                w["strip"] = p + "_" + w["strip"]
            if w["kind"] == "knob":
                w["strip"] = p + "_" + w["strip"]
        parts(ch, face, save)
        if p == "pedal":
            lamps(face, assets, save)
        for w in face:                                        # two pages share one component list
            w["id"] = "%s %s" % (p, w["id"])
        faces[p] = face
        rects[p] = rects_of(p, face)
        bgs[p] = ch.background()
        bgs[p].convert("RGB").save(os.path.join(a.out, "bg_%s.png" % p), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    cells = {}
    for p in PAGES:
        cells.update(skin.defs(faces[p], VALUE_COL, height=23.0))
    tui = build_tui(faces, cells, rects)
    for name, data in (("TUI.json", tui), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        if os.path.isdir(a.preview):
            shutil.rmtree(a.preview)
        os.makedirs(a.preview)
        shots = []
        for p, t in zip(PAGES, TITLES):
            shots.append((t, render_preview(bgs[p], faces[p], assets)))
            shots.append((t + " (Q-Links)", render_preview(bgs[p], faces[p], assets, rects[p])))
        shots.append(("BENT", bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO)))
        for name, im in shots:
            im.convert("RGB").save(os.path.join(a.preview, "Moonbitz - %s.png" % name))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
