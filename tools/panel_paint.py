"""panel_paint.py - Subz's print (3x screen pixels) and the list of parts for tools/dyn_plates.py.

    python tools/panel_paint.py          writes build/chassis/print.png, key pictures and scene.json

A gloss black face with fine white silkscreen between walnut cheeks, silver rails and spun aluminium knobs: a hi-fi rack of the 1970s.
Our own names, our own scales, the Greasy.wtf mark (tools/gc_mark.py), no maker or product name.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gc_mark  # noqa: E402
import panel_geom as G  # noqa: E402

S = 3
FACE = (8, 8, 9)
WHITE = (255, 253, 245)
SOFT = (196, 193, 186)
AMBER = (255, 158, 44)
INK = (24, 23, 22)
OUT = os.path.join(os.path.dirname(HERE), "build", "chassis")
FONTS = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf", "bold": "TitilliumWeb-Bold.ttf",
         "black": "TitilliumWeb-Black.ttf", "wide": "Montserrat-VF.ttf"}


def font(size, kind="semi"):
    return ImageFont.truetype(os.path.join(HERE, "fonts", FONTS[kind]), int(round(size * S)))


def text(d, x, y, s, size, fill=WHITE, anchor="mm", track=0.6, kind="semi"):
    f = font(size, kind)
    w = sum(f.getlength(c) for c in s) / S + track * (len(s) - 1)
    cx = x - w / 2.0 if anchor[0] == "m" else x - w if anchor[0] == "r" else x
    for c in s:
        d.text((cx * S, y * S), c, font=f, fill=fill, anchor="l" + anchor[1])
        cx += f.getlength(c) / S + track
    return w


def polar(cx, cy, r, deg):
    a = math.radians(deg)
    return cx + r * math.sin(a), cy - r * math.cos(a)


def big_scale(d, x, y, marks):
    """seven fine ticks round the knob, numbers outside, a hairline ring: the hi-fi dial"""
    n = (len(marks) - 1) * 2
    for i in range(n + 1):
        a = -G.SWEEP / 2 + G.SWEEP * i / n
        major = i % 2 == 0
        p, q = polar(x, y, G.BIG_R + 5, a), polar(x, y, G.BIG_R + (13 if major else 9), a)
        d.line([p[0] * S, p[1] * S, q[0] * S, q[1] * S], fill=WHITE if major else SOFT, width=int((2.4 if major else 1.4) * S))
    for i, m in enumerate(marks):
        a = -G.SWEEP / 2 + G.SWEEP * i / (len(marks) - 1)
        px, py = polar(x, y, G.BIG_R + (25 if len(m) > 2 else 22), a)
        text(d, px, py, m, 18, WHITE, track=0)


def small_scale(d, x, y, bipolar=False, steps=0, r0=None):
    r0 = r0 or G.SMALL_R
    n = steps or 11
    for i in range(n):
        a = -G.SWEEP / 2 + G.SWEEP * i / (n - 1)
        major = steps or i in (0, 5, 10)
        p, q = polar(x, y, r0 + 4, a), polar(x, y, r0 + (10 if major else 8), a)
        d.line([p[0] * S, p[1] * S, q[0] * S, q[1] * S], fill=WHITE if major else SOFT, width=int((2.2 if major else 1.4) * S))


def walnut(w, h, seed):
    """oiled walnut standing on end: long wandering figure, fine dark pores"""
    rng = np.random.default_rng(seed)

    def noise(cw, ch):
        return np.asarray(Image.fromarray((rng.random((max(ch, 2), max(cw, 2))) * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC), np.float32) / 255.0
    xx = np.arange(w, dtype=np.float32)[None, :] / S
    bend = (noise(3, 5) - 0.5) * 26 + (noise(4, 14) - 0.5) * 7
    rings = 0.5 + 0.5 * np.sin((xx + bend) * 0.62 + 2.2 * noise(5, 3))
    fine = noise(w // 3, max(2, h // 90))
    pores = np.clip(noise(w // 2, h // 40) - 0.72, 0, 1) * 2.6
    t = np.clip(0.18 + 0.50 * rings ** 1.6 + 0.30 * (fine - 0.5) + 0.20 * (noise(3, 6) - 0.5), 0, 1)[..., None]
    a = np.array((58, 31, 17), np.float32) * (1 - t) + np.array((134, 80, 45), np.float32) * t
    a *= 1 - 0.55 * pores[..., None]
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))


def face():
    """black gloss enamel: a hair of life in it, nothing more; the walnut stands at both ends of the same print"""
    rng = np.random.default_rng(12)
    h, w = G.H * S, G.W * S
    fine = np.asarray(Image.fromarray((rng.random((h // 2, w // 2)) * 255).astype(np.uint8)).resize((w, h), Image.BILINEAR), np.float32)
    im = np.array(FACE, np.float32)[None, None] + ((fine - 127) * 0.014)[..., None]
    im = Image.fromarray(np.clip(im, 0, 255).astype(np.uint8))
    for i, q in enumerate(G.CHEEKS):
        x0, x1 = (0, q[2]) if i == 0 else (q[0], G.W)
        im.paste(walnut((x1 - x0) * S, h, 40 + i), (x0 * S, 0))
    return im


def key_face(size, lit, label=None):
    """the push button: brushed aluminium with a lamp slit; the wide ones carry their word in black"""
    w, h = int(size[0] * S), int(size[1] * S)
    rng = np.random.default_rng(5)
    g = np.linspace(1.08, 0.90, h, dtype=np.float32)[:, None, None]
    brush = np.asarray(Image.fromarray((rng.random((h, max(2, w // 40))) * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC), np.float32)[..., None]
    base = np.array((176, 174, 168) if not lit else (150, 146, 138), np.float32)
    im = Image.fromarray(np.clip(base * g + (brush - 127) * 0.10, 0, 255).astype(np.uint8)).convert("RGB")
    d = ImageDraw.Draw(im)
    if label:
        text(d, size[0] / 2, size[1] / 2 - 6, label, 23, INK, kind="bold", track=0.8)
    sw = min(size[0] - 16, 60)
    y = size[1] - 11 if label else size[1] / 2
    d.rounded_rectangle([(size[0] / 2 - sw / 2 - 1.6) * S, (y - 4.6) * S, (size[0] / 2 + sw / 2 + 1.6) * S, (y + 4.6) * S], radius=4.6 * S, fill=(28, 22, 16))
    d.rounded_rectangle([(size[0] / 2 - sw / 2) * S, (y - 3.0) * S, (size[0] / 2 + sw / 2) * S, (y + 3.0) * S], radius=3.0 * S, fill=AMBER if lit else (62, 40, 22))
    return im


SCALES = {"Sub": ["OFF", "24", "18", "12", "6", "0", "+6"], "Low Boost": ["0", "2", "4", "6", "8", "10", "12"]}
KEY_WORDS = {"Operate": "OPERATE", "Listen": "LISTEN"}
CAPTIONS = {"Operate": "SYNTHESIZER", "Listen": "ONLY THE SUB"}


def paint():
    im = face()
    d = ImageDraw.Draw(im)
    for k, (x, y) in G.BIG.items():
        big_scale(d, x, y, SCALES[k])
        text(d, x, 25, k.upper(), 23, track=1.2)
    for k, q in G.CELLS.items():
        p = G.parts(q)
        small_scale(d, *p["knob"])
        text(d, p["name"][0], p["name"][1], k if k.endswith("Hz") else k.upper(), 22, anchor="lm", track=0.0)
    for k, q in G.SWITCHES.items():
        text(d, (q[0] + q[2]) / 2, q[1] + 27, CAPTIONS[k], 22, track=0.4)
    text(d, *G.MODE_CAPTION, "MODE", 22, track=1.0)
    for i, n in enumerate(("FOLLOW", "NOTE")):
        x0, y0, x1, y1 = G.mode_key(i)
        text(d, x1 + 12, (y0 + y1) / 2, n, 22, anchor="lm", track=0.4)
    text(d, 456, 489, "OCTAVE DOWN", 22, SOFT, anchor="lm", track=0.0)
    text(d, 456, 585, "HITS RING TUNE", 22, SOFT, anchor="lm", track=0.0)
    text(d, *G.PHASE_CAPTION, "PHASE", 22, track=1.0)
    for i, n in enumerate(("AUTO", "PLUS", "MINUS")):
        x0, y0, x1, y1 = G.phase_key(i)
        text(d, x1 + 12, (y0 + y1) / 2, n, 22, anchor="lm", track=0.4)
    # the middle of the synthesizer: the name, the mark, what it is, and the lamp at the end of its silver rule
    text(d, 638, 82, "SUBZ", 92, anchor="lm", track=5.0, kind="black")
    m = gc_mark.mask(136 * S)
    im.paste(Image.new("RGB", m.size, WHITE), (int(890 * S), int((84 - m.size[1] / S / 2) * S)), m)
    text(d, 642, 148, "SUBHARMONIC SYNTHESIZER", 23, anchor="lm", track=2.2)
    text(d, 642, 230, "FOR KICKS, 808S AND BASSES", 22, SOFT, anchor="lm", track=1.0)
    im.save(os.path.join(OUT, "print.png"))


def scene():
    parts = []
    for q in (G.UNIT1, G.UNIT2):
        parts.append(dict(kind="print", picture="print.png", q=q, side=[7, 7, 8], bevel=0.02, mat=dict(rough=0.42, spec=0.25, coat=0.06)))
    for q in G.CHEEKS:
        parts.append(dict(kind="print", picture="print.png", q=q, z=0.56, h=0.5, side=[64, 36, 20], bevel=0.05, mat=dict(rough=0.42, spec=0.35, coat=0.10)))
    for q in G.RAILS:
        parts.append(dict(kind="slab", name="Rail", q=q, z=0.47, h=0.2, mat="rail", bevel=0.012))
    for k, (x, y) in G.BIG.items():
        parts.append(dict(kind="knob", style="hifi", x=x, y=y, r=G.BIG_R))
        parts.append(dict(kind="window", q=G.BIG_WIN[k]))
    for q in G.CELLS.values():
        p = G.parts(q)
        parts.append(dict(kind="knob", style="hifi", x=p["knob"][0], y=p["knob"][1], r=G.SMALL_R))
        parts.append(dict(kind="window", q=p["window"]))
    for k in ("24-36 Hz", "36-56 Hz"):
        for i, (x, y) in enumerate(G.leds(k)):
            parts.append(dict(kind="led", x=x, y=y, r=G.LED_R, color="amber" if i < 2 else "red"))
    parts.append(dict(kind="slab", name="Rule", q=(642, 194, 990, 198), z=0.45, h=0.1, mat="rail", bevel=0.008))
    parts.append(dict(kind="led", x=G.LAMP[0], y=G.LAMP[1], r=G.LAMP_R, color="red"))
    parts.append(dict(kind="glass", q=G.GLASS))
    for q in [G.mode_key(i) for i in range(2)] + [G.phase_key(i) for i in range(3)]:
        parts.append(dict(kind="key", q=q, picture="key_small.png", lit="key_small_lit.png", side=[120, 118, 112], emit=0.10))
    for k, q in G.SWITCHES.items():
        n = KEY_WORDS[k].lower()
        parts.append(dict(kind="key", q=G.key_rect(q), picture="key_%s.png" % n, lit="key_%s_lit.png" % n, side=[120, 118, 112], emit=0.10))
    look = dict(sky=(0.19, 0.18, 0.17), sky_power=0.55, exposure=0.32, lights=[
        [(-8, 6, 15), 900, (1.0, 0.94, 0.85), 9, 6], [(2, -12, 9), 380, (1.0, 0.96, 0.90), 14, 4],
        [(12, 2, 7), 280, (0.95, 0.95, 1.0), 4, 8], [(0, 10, 7), 300, (1.0, 0.92, 0.80), 13, 1.2]])
    return dict(look=look, pages=[dict(name="sub", parts=parts)])


def main():
    os.makedirs(OUT, exist_ok=True)
    paint()
    for lit in (False, True):
        suf = "_lit" if lit else ""
        key_face((50, 38), lit).save(os.path.join(OUT, "key_small%s.png" % suf))
        for k, q in G.SWITCHES.items():
            r = G.key_rect(q)
            key_face((r[2] - r[0], r[3] - r[1]), lit, KEY_WORDS[k]).save(os.path.join(OUT, "key_%s%s.png" % (KEY_WORDS[k].lower(), suf)))
    with open(os.path.join(OUT, "scene.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(scene(), f, indent=1)
    print("panel_paint: print, keys and scene.json in build/chassis")


if __name__ == "__main__":
    main()
