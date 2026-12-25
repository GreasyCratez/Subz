"""panel_geom.py - where everything sits on Subz's page, in final screen pixels (1280 x 628). The painter, the Blender bake
and the skin all read this one file. Two units of a 1970s hi-fi rack between two walnut cheeks, one page:

    walnut | SUB       | LOW BOOST | 24-36 Hz  + 3 lamps | SUBZ, the mark              | Output  | walnut   (the synthesizer)
           |           |           | 36-56 Hz  + 3 lamps | silver rule, red lamp       | OPERATE |
    -------+-----------+-----------+---------------------+-----------------------------+---------+-------
    walnut | Tail      | Threshold | Tune                | amber glass: note, Hz,      | Phase   | walnut   (the picture unit)
           | Drive     | Tight     | Mode: 2 keys        | the last 3 s of low end     | 3 keys  |
           | Mix       | Mono Lows |                     |                             | LISTEN  |
    Q-Link      1           2              3                                              4      (columns, top to bottom, across both units)
"""
W, H = 1280, 628
SWEEP = 270.0
UNIT1, UNIT2 = (50, 4, 1230, 262), (50, 268, 1230, 624)
CHEEKS = [(4, 2, 50, 626), (1230, 2, 1276, 626)]
RAILS = [(50, 4, 1230, 9), (50, 257, 1230, 262), (50, 268, 1230, 273), (50, 619, 1230, 624)]
COLS = [(54, 244), (248, 440), (444, 614), (1052, 1226)]         # x range of the four Q-Link columns
BIG_R, SMALL_R = 60, 29
BIG = {"Sub": (151, 133), "Low Boost": (344, 133)}
BIG_WIN = {k: (x - 52, 212, x + 52, 247) for k, (x, _y) in BIG.items()}
BIG_CELL = {"Sub": (58, 12, 242, 254), "Low Boost": (250, 12, 438, 254)}

TOP_ROW = (14, 134)
LOW_ROW = (278, 390, 502)
CELL_H = 112


def cell(c, y):
    return (COLS[c][0], y, COLS[c][1], y + CELL_H)


CELLS = {                                                         # knob left, name and glass right
    "24-36 Hz": cell(2, TOP_ROW[0]), "36-56 Hz": cell(2, TOP_ROW[1]),
    "Tail": cell(0, LOW_ROW[0]), "Drive": cell(0, LOW_ROW[1]), "Mix": cell(0, LOW_ROW[2]),
    "Threshold": cell(1, LOW_ROW[0]), "Tight": cell(1, LOW_ROW[1]), "Mono Lows": cell(1, LOW_ROW[2]),
    "Tune": cell(2, LOW_ROW[0]), "Output": cell(3, TOP_ROW[0]),
}
SWITCHES = {"Operate": cell(3, TOP_ROW[1]), "Listen": cell(3, LOW_ROW[2])}      # one wide key: caption above, the key below


def parts(q):
    x0, y0, x1, _ = q
    return dict(knob=(x0 + 40, y0 + 60), name=(x0 + 78, y0 + 30), window=(x0 + 79, y0 + 47, x1 - 8, y0 + 87))


def key_rect(q):
    x0, y0, x1, _ = q
    return (x0 + 12, y0 + 44, x1 - 12, y0 + 94)


def leds(name):
    """the three lamps of a band, under its window: (x, y) from quiet to loud"""
    x0, _, x1, y1 = parts(CELLS[name])["window"]
    return [((x0 + x1) / 2 + k * 24, y1 + 15) for k in (-1, 0, 1)]


LED_R = 5


def led_box(name):
    p = leds(name)
    return (int(p[0][0]) - 11, int(p[0][1]) - 11, int(p[2][0]) + 11, int(p[2][1]) + 11)


MODE_CAPTION = (529, 406)
PHASE_CAPTION = (1139, 298)


def mode_key(i):
    return (456, 428 + i * 96, 506, 466 + i * 96)


def mode_touch(i):
    return (444, 420 + i * 97, 614, 516 + i * 97)


def phase_key(i):
    return (1068, 318 + i * 58, 1118, 356 + i * 58)


def phase_touch(i):
    return (1056, 308 + i * 58, 1222, 366 + i * 58)


LAMP, LAMP_R = (1004, 196), 9
LAMP_BOX = (984, 176, 1024, 216)

GLASS = (624, 286, 1038, 604)
PIC_X, COL_W = 682, 9                                            # 38 columns: what came in stands on the line, the sub hangs from it
PIC_Y, PIC_H = 496, 96                                            # the line, and the height of each half
NOTE = (642, 310, 800, 390)
HERTZ = (806, 330, 1028, 382)


def qrect(c):
    x0, x1 = COLS[c]
    return (x0, 11, x1, 617)
