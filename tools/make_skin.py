#!/usr/bin/env python3
"""Subz skin: writes skins/ (TUI.json, Q-Links.json, every PNG) from the baked panel, plus page previews.

THE RACK (tab SUB) is one page with two units of a 1970s hi-fi rack, rendered in Blender (tools/dyn_plates.py): on top the
synthesizer (Sub, Low Boost, a knob and three lamps per band), below it a picture unit with an amber screen. Four Q-Link columns run
down through both units. This file adds what moves: pointers, keys, lamps, the note and the picture. BENT is the family's circuit
board (tools/bent_board.py + bent_spec.py).

Usage:  make_skin.py [<build/params.json> [<out skins dir>]] [--preview <dir>]
After a change to panel_geom.py or panel_paint.py:  python tools/panel_paint.py, then blender -b -P tools/dyn_plates.py
"""
import argparse
import json
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import dyn_skin as D  # noqa: E402
import panel_geom as G  # noqa: E402
import panel_paint as PP  # noqa: E402
import bent_board  # noqa: E402
import bent_spec  # noqa: E402

CHASSIS = os.path.join(HERE, "chassis")
GAS = (255, 164, 66)                                              # the amber of a gas discharge display
DIM = (176, 116, 56)
FOCUS = (255, 164, 66)
COLS = [["Sub", "Tail", "Drive", "Mix"], ["Low Boost", "Threshold", "Tight", "Mono Lows"], ["24-36 Hz", "36-56 Hz", "Tune", "Mode"], ["Output", "Operate", "Phase", "Listen"]]
COLUMNS, ROWS = 38, 12


def demo():
    """a kick every half second, the second one just begun: what the previews show"""
    d = {"Note": (0.5, "A0"), "Hz": (0.5, "27.5 Hz"), "24-36 Lamps": (1.0, None), "36-56 Lamps": (1 / 3, None), "Synthesize": (1, None)}
    for i in range(COLUMNS):
        t = ((i + 2) % 7) / 14.0
        a = 0.95 * math.exp(-t * 2.6) if i % 14 < 12 else 0.5
        b = 0.80 * math.exp(-t * 1.5) * (0.75 if i % 7 == 5 else 1)
        dark = i in (27, 28)
        d["In %d" % (i + 1)] = (0 if dark else round(a * ROWS) / ROWS, None)
        d["Low %d" % (i + 1)] = (0 if dark else round(b * ROWS) / ROWS, None)
    return d


def key_stack(off, lit, rects, box):
    """a column of push buttons as one picture per choice: which of them is pressed in"""
    fr = []
    for i, q in enumerate(rects):
        im = off.crop(box)
        p = D.grow(q, 6)
        im.paste(lit.crop(p), (p[0] - box[0], p[1] - box[1]))
        fr.append(im.convert("RGBA"))
    return D.strip_of(fr)


def lamp_strip(off, lit, box, xs, split):
    """lamps in a row, one more lit per frame, with the light they throw on the panel"""
    fr = []
    for n in range(len(xs) + 1):
        im = off.crop(box).convert("RGBA")
        if n:
            im.paste(lit.crop((box[0], box[1], split[n - 1], box[3])), (0, 0))
            glow = Image.new("RGBA", im.size, (0, 0, 0, 0))
            d = ImageDraw.Draw(glow)
            for k in range(n):
                x, y, r, c = xs[k]
                d.ellipse([x - box[0] - 2 * r, y - box[1] - 2 * r, x - box[0] + 2 * r, y - box[1] + 2 * r], fill=c + (120,))
            glow = glow.filter(ImageFilter.GaussianBlur(xs[0][2] * 0.8))
            over = Image.alpha_composite(im, glow)
            m = Image.new("L", im.size, 0)                          # the lamp itself stays as rendered
            for k in range(n):
                x, y, r, c = xs[k]
                ImageDraw.Draw(m).ellipse([x - box[0] - r, y - box[1] - r, x - box[0] + r, y - box[1] + r], fill=255)
            over.paste(im, (0, 0), m.filter(ImageFilter.GaussianBlur(0.6)))
            im = over
        fr.append(im)
    return D.strip_of(fr)


def picture_strips():
    """one column of the picture: what came in stands on the line (dim), the new sub hangs from it (bright)"""
    w, h, p = G.COL_W, G.PIC_H, G.PIC_H // ROWS
    up, down = [], []
    for f in range(ROWS + 1):
        a, b = Image.new("RGBA", (w, h), (0, 0, 0, 0)), Image.new("RGBA", (w, h), (0, 0, 0, 0))
        da, db = ImageDraw.Draw(a), ImageDraw.Draw(b)
        for r in range(f):
            da.rectangle([1, h - (r + 1) * p + 1, w - 2, h - r * p - 2], fill=(168, 96, 36, 255))
            db.rectangle([1, r * p + 1, w - 2, (r + 1) * p - 2], fill=(255, 158, 56, 255))
            db.rectangle([1, r * p + 3, w - 2, (r + 1) * p - 4], fill=(255, 190, 100, 255))
        up.append(a)
        down.append(b)
    return D.strip_of(up), D.strip_of(down)


def follow_card():
    """what Tune's window says while Subz follows the source: the knob rests"""
    x0, y0, x1, y1 = G.parts(G.CELLS["Tune"])["window"]
    S = 3
    im = Image.new("RGB", ((x1 - x0) * S, (y1 - y0) * S), (13, 12, 12))
    PP.text(ImageDraw.Draw(im), (x1 - x0) / 2, (y1 - y0) / 2, "FOLLOW", 22, DIM, track=0.2)
    im = im.resize((x1 - x0, y1 - y0), Image.LANCZOS).convert("RGBA")
    return D.strip_of([im, im])


def glass_print(im):
    """what stands on the amber screen for good: names, the line, the unlit segments"""
    S = 2
    big = Image.new("RGBA", (im.width * S, im.height * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    save, PP.S = PP.S, S
    PP.text(d, G.NOTE[0], 306, "NEW NOTE", 22, DIM, anchor="lm", track=0.8)
    PP.text(d, G.HERTZ[2] - 2, 306, "OCTAVE BELOW", 22, DIM, anchor="rm", track=0.8)
    PP.text(d, G.NOTE[0], G.PIC_Y - G.PIC_H / 2, "IN", 22, DIM, anchor="lm", track=0.0)
    PP.text(d, G.NOTE[0], G.PIC_Y + G.PIC_H / 2, "SUB", 22, GAS, anchor="lm", track=-0.2)
    PP.S = save
    p = G.PIC_H // ROWS
    for i in range(COLUMNS):
        x = G.PIC_X + i * G.COL_W
        for r in range(ROWS):
            for y in (G.PIC_Y - 1 - (r + 1) * p, G.PIC_Y + 1 + r * p):
                d.rectangle([(x + 1) * S, (y + 1) * S, (x + G.COL_W - 1) * S - 1, (y + p - 1) * S - 1], fill=(255, 150, 60, 13))
    x0, x1 = G.PIC_X, G.PIC_X + COLUMNS * G.COL_W
    d.line([x0 * S, G.PIC_Y * S, x1 * S, G.PIC_Y * S], fill=DIM + (255,), width=S)
    gx0, gy0, gx1, gy1 = G.GLASS                                    # one long soft reflection, as on a real pane
    sheen = Image.new("L", big.size, 0)
    ImageDraw.Draw(sheen).polygon([(gx0 * S, gy0 * S), ((gx0 + 250) * S, gy0 * S), ((gx0 + 90) * S, gy1 * S), (gx0 * S, gy1 * S)], fill=9)
    big = Image.alpha_composite(Image.merge("RGBA", [Image.new("L", big.size, 255)] * 3 + [sheen.filter(ImageFilter.GaussianBlur(10))]), big)
    cut = Image.new("L", big.size, 0)
    ImageDraw.Draw(cut).rectangle([gx0 * S, gy0 * S, gx1 * S - 1, gy1 * S - 1], fill=255)
    big = Image.composite(big, Image.new("RGBA", big.size, (0, 0, 0, 0)), cut)
    return Image.alpha_composite(im, big.resize(im.size, Image.LANCZOS))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params", nargs="?", default=os.path.join(PROJ, "build", "params.json"))
    ap.add_argument("out", nargs="?", default=os.path.join(PROJ, "skins"))
    ap.add_argument("--preview", default=os.path.join(PROJ, "docs", "skin-preview"))
    a = ap.parse_args()
    with open(os.path.join(CHASSIS, "scene.json"), encoding="utf-8") as f:
        if json.load(f) != json.loads(json.dumps(PP.scene())):
            sys.exit("make_skin: tools/chassis is out of date: run tools/panel_paint.py, then tools/dyn_plates.py in Blender")
    with open(os.path.join(CHASSIS, "pointer.json"), encoding="utf-8") as f:
        ptr = json.load(f)
    sk = D.Skin("Subz", a.params, a.out, demo())
    sk.display = [p for p in sk.P if sk.P[p] >= sk.P["Note"]]
    off = Image.open(os.path.join(CHASSIS, "sub.png")).convert("RGB")
    lit = Image.open(os.path.join(CHASSIS, "sub_lit.png")).convert("RGB")
    sk.asset("bg_sub.png", glass_print(off.convert("RGBA")).convert("RGB"))
    ink = (16, 14, 13)
    big = 2 * (G.BIG_R + 8)
    sk.asset("pointer_big.png", D.pointer(ptr["hifi_%d" % G.BIG_R], big, 73, G.SWEEP, [(0.34, 0.82, 0.085, ink)]), 73)
    sk.asset("pointer_small.png", D.pointer(ptr["hifi_%d" % G.SMALL_R], 72, 101, G.SWEEP, [(0.26, 0.82, 0.17, ink)]), 101)
    pg = sk.page("SUB", 0, "bg_sub.png")

    for k, (x, y) in G.BIG.items():
        pg.knob(k, G.BIG_CELL[k], (x, y), big, "pointer_big.png", G.BIG_WIN[k], 27, GAS, FOCUS)
    for k, q in G.CELLS.items():
        p = G.parts(q)
        pg.knob(k, q, p["knob"], 72, "pointer_small.png", p["window"], 25, GAS, FOCUS)
    sk.asset("tune_rests.png", follow_card(), 2)
    pg.strip("tune rests", "Mode", "tune_rests.png", G.parts(G.CELLS["Tune"])["window"], cond=(0, 2, "Mode"))
    for k, q in G.SWITCHES.items():
        n = PP.KEY_WORDS[k].lower()
        sk.asset("key_%s_off.png" % n, off.crop(q))
        sk.asset("key_%s_on.png" % n, lit.crop(q))
        pg.switch(k, q, "key_%s_on.png" % n, "key_%s_off.png" % n)

    for p, key, touch, n in (("Mode", G.mode_key, G.mode_touch, 2), ("Phase", G.phase_key, G.phase_touch, 3)):
        rects = [key(i) for i in range(n)]
        box = (rects[0][0] - 7, rects[0][1] - 7, rects[-1][2] + 7, rects[-1][3] + 7)
        if p == "Mode":                                             # with its captions, so the Q-Link frame stands evenly around the column
            box = (box[0], box[1], G.COLS[2][1] - 6, G.LOW_ROW[2] + G.CELL_H)
        sk.asset("keys_%s.png" % p.lower(), key_stack(off, lit, rects, box), n)
        pg.strip("%s keys" % p.lower(), p, "keys_%s.png" % p.lower(), box)
        for i in range(n):
            pg.pick("%s %d" % (p.lower(), i), p, i, n, touch(i))

    amber, red = (255, 130, 30), (255, 50, 30)
    for band, p in (("24-36 Hz", "24-36 Lamps"), ("36-56 Hz", "36-56 Lamps")):
        box, dots = G.led_box(band), G.leds(band)
        n = "lamps_%s.png" % band[:2]
        sk.asset(n, lamp_strip(off, lit, box, [(x, y, G.LED_R, amber if i < 2 else red) for i, (x, y) in enumerate(dots)],
                               [int(x) + 12 for x, _ in dots[:2]] + [box[2]]), 4)
        pg.strip("lamps " + band, p, n, box)
    sk.asset("lamp.png", lamp_strip(off, lit, G.LAMP_BOX, [(G.LAMP[0], G.LAMP[1], G.LAMP_R, red)], [G.LAMP_BOX[2]]), 2)
    pg.strip("lamp", "Synthesize", "lamp.png", G.LAMP_BOX)
    pg.label("note", "Note", G.NOTE, 82, GAS, "left")
    pg.label("hertz", "Hz", G.HERTZ, 48, GAS, "right")
    up, down = picture_strips()
    sk.asset("pic_in.png", up, ROWS + 1)
    sk.asset("pic_sub.png", down, ROWS + 1)
    for i in range(COLUMNS):
        x = G.PIC_X + i * G.COL_W
        pg.strip("in %d" % i, "In %d" % (i + 1), "pic_in.png", (x, G.PIC_Y - 1 - G.PIC_H, x + G.COL_W, G.PIC_Y - 1))
        pg.strip("sub %d" % i, "Low %d" % (i + 1), "pic_sub.png", (x, G.PIC_Y + 1, x + G.COL_W, G.PIC_Y + 1 + G.PIC_H))
    for c in range(4):
        pg.column(COLS[c], G.qrect(c))

    if hasattr(bent_spec, "SPEC"):
        add_bent(sk)
    sk.write(a.preview, COLS)


def add_bent(sk):
    board = bent_board.render_page(bent_spec.SPEC).convert("RGB")
    sk.asset("bg_bent.png", board)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        sk.asset(n, im, 127 if n == "knob_bend.png" else 1)
    defs, ch, rects = bent_board.tui_page(bent_spec.SPEC, sk.H)
    sk.defs.update(defs)
    pg = sk.page("BENT", 1, "bg_bent.png")
    pg.ch, pg.rects, pg.cols = list(ch), list(rects), bent_spec.qlink_columns(bent_spec.SPEC)
    pg.render = lambda: bent_board.page_with_widgets(board.convert("RGBA"), bent_spec.SPEC, sk.A, bent_spec.DEMO).convert("RGBA")


if __name__ == "__main__":
    main()
