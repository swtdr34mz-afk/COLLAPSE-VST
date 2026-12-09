#!/usr/bin/env python3
"""Builds the panel skin from tools/skin/reference.png (the approved design picture, 1584 x 993):
the picture with every live text and every state cleaned out (resources/skin/bg.jpg, 2x), plus the sprites the
plugin draws on top (knob centres that turn, lit steps, the lit page pill). Run once after the picture changes:
    python3 tools/skin/make_skin.py
"""
import os, cv2, numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "resources", "skin")
os.makedirs(OUT, exist_ok=True)
src = cv2.imread(os.path.join(HERE, "reference.png"))
img = src.copy()
H, W = img.shape[:2]


def text_mask(x0, y0, x1, y1, thr=150, grow=2):
    """the bright letters inside a box (green or white text)"""
    m = np.zeros((H, W), np.uint8)
    roi = img[y0:y1, x0:x1].astype(np.int32)
    lum = roi.max(axis=2)
    m[y0:y1, x0:x1] = ((lum > thr) * 255).astype(np.uint8)
    return cv2.dilate(m, np.ones((2 * grow + 1, 2 * grow + 1), np.uint8))


def inpaint(mask, r=5):
    global img
    img = cv2.inpaint(img, mask, r, cv2.INPAINT_TELEA)


def paste_circle(sx, sy, dx, dy, r0, r1=None, feather=4):
    """copies a disc (or a ring r0..r1) from (sx, sy) to (dx, dy), feathered"""
    global img
    R = int((r1 or r0) + feather + 2)
    patch = img[sy - R:sy + R, sx - R:sx + R].astype(np.float32)
    dst = img[dy - R:dy + R, dx - R:dx + R].astype(np.float32)
    yy, xx = np.mgrid[-R:R, -R:R]
    d = np.sqrt(xx * xx + yy * yy)
    if r1 is None:
        a = np.clip((r0 + feather - d) / (2 * feather), 0, 1)
    else:
        a = np.clip((d - r0 + feather) / (2 * feather), 0, 1) * np.clip((r1 + feather - d) / (2 * feather), 0, 1)
    img[dy - R:dy + R, dx - R:dx + R] = (dst * (1 - a[..., None]) + patch * a[..., None]).astype(np.uint8)


def sprite_circle(x, y, r, feather=3):
    """a round cut-out with soft alpha (BGRA)"""
    R = int(r + feather)
    p = src[y - R:y + R, x - R:x + R].copy()
    yy, xx = np.mgrid[-R:R, -R:R]
    a = np.clip((r + feather - np.sqrt(xx * xx + yy * yy)) / (2 * feather), 0, 1)
    return np.dstack([p, (a * 255).astype(np.uint8)])


# ---- sprites from the untouched picture first ----
KNOBS = {"k0": (892, 393, 40), "k1": (1044, 393, 40), "k2": (1197, 393, 40), "k3": (1348, 393, 40),
         "mass": (668, 478, 33), "chaos": (543, 597, 34),
         "level": (1490, 322, 22), "length": (1490, 432, 22), "link": (1490, 542, 22)}
for name, (x, y, r) in KNOBS.items():           # the glass centre that turns with the value
    cv2.imwrite(os.path.join(OUT, f"{name}.png"), sprite_circle(x, y, r))
STEPS = [122, 187, 255, 323, 393, 460, 530, 598, 667, 735, 805, 872, 940, 1010, 1080, 1148]
SY = 859
for i, x in enumerate((0, 8, 14)):              # the lit steps the picture has
    cv2.imwrite(os.path.join(OUT, f"step_on{i}.png"), sprite_circle(STEPS[x], SY, 27))
pill = src[840:879, 1188:1259].copy()           # the lit page pill, its letters cleaned out
pm = np.zeros(pill.shape[:2], np.uint8)
pm[(pill.astype(np.int32).sum(axis=2) < 260)] = 255
pm = cv2.dilate(pm, np.ones((3, 3), np.uint8))
pm[:6, :] = 0; pm[-6:, :] = 0; pm[:, :8] = 0; pm[:, -8:] = 0
pill = cv2.inpaint(pill, pm, 4, cv2.INPAINT_TELEA)
cv2.imwrite(os.path.join(OUT, "page_on.png"), pill)
ring = sprite_circle(127, 763, 50)               # the cyan ring only: its inside (KICK's glass and name) left out
_R = ring.shape[0] // 2
_yy, _xx = np.mgrid[-_R:_R, -_R:_R]
ring[..., 3] = (ring[..., 3] * np.clip((np.sqrt(_xx * _xx + _yy * _yy) - 34) / 3.0, 0, 1)).astype(np.uint8)
cv2.imwrite(os.path.join(OUT, "kick_ring.png"), ring)
tab = src[193:223, 836:900].copy()             # the lit tab pill, its dark letters out
tm = np.zeros(tab.shape[:2], np.uint8)
tm[(tab.astype(np.int32).sum(axis=2) < 300)] = 255
tm[:5, :] = 0; tm[-5:, :] = 0; tm[:, :7] = 0; tm[:, -7:] = 0
tab = cv2.inpaint(tab, cv2.dilate(tm, np.ones((3, 3), np.uint8)), 4, cv2.INPAINT_TELEA)
cv2.imwrite(os.path.join(OUT, "tab_on.png"), tab)

# ---- the clean background ----
paste_circle(256, 763, 127, 763, 33, 50)        # KICK's cyan ring away: SNARE's chrome collar in its place
for to, frm in ((0, 1), (8, 7), (14, 13)):      # the lit steps dark
    paste_circle(STEPS[frm], SY, STEPS[to], SY, 25)
img[840:879, 1188:1259] = img[840:879, 1268:1339]   # page 1-16 dark like 17-32
m = np.zeros((H, W), np.uint8)
for box in [
    (300, 168, 485, 200), (318, 198, 470, 220),            # lens: pattern name, tempo and state
    (295, 466, 512, 502), (352, 500, 455, 520),            # lens: the pair of values, their names
    (335, 112, 420, 136),                                  # lens: the section name
    (826, 254, 1430, 280),                                 # the line about the instrument
    (840, 464, 1420, 486),                                 # the four knobs' names
    (835, 495, 1415, 521),                                 # their values
    (1205, 728, 1452, 755),                                # PATTERN 01/16 MARBLE RUN
    (1300, 814, 1382, 832),                                # LENGTH 16
    (1190, 845, 1500, 873),                                # the page names
]:
    m |= text_mask(*box)
# the tab row: every name and the lit pill
img[192:225, 834:904] = img[192:225, 1430:1500]   # (the lit pill's place: plain row; its letters go below)
m |= text_mask(834, 195, 1500, 220)
inpaint(m, 5)
big = cv2.resize(img, (W * 2, H * 2), interpolation=cv2.INTER_LANCZOS4)
cv2.imwrite(os.path.join(OUT, "bg.jpg"), big, [cv2.IMWRITE_JPEG_QUALITY, 93])
cv2.imwrite("/tmp/skin_clean.png", img)
print("ok", OUT)

# ---- what moves (8.12. evening) -------------------------------------------------------------------------------
# knobs turned for real: a base that turns (its highlights taken out), the room's light on it that stays
# (a soft luminance map), the highlights that stay; all at 2x for sharpness
up = cv2.resize(src, (W * 2, H * 2), interpolation=cv2.INTER_LANCZOS4)
TURN = {"k0": (892, 393, 54), "k1": (1044, 393, 54), "k2": (1197, 393, 54), "k3": (1348, 393, 54),
        "mass": (668, 478, 57), "chaos": (543, 597, 57),
        "level": (1490, 322, 33), "length": (1490, 432, 33), "link": (1490, 542, 33)}
LABEL = {"mass": (668, 520), "chaos": (543, 643)}
for name, (x, y, r) in TURN.items():
    X, Y, Rr, F = 2 * x, 2 * y, 2 * r, 6
    R = Rr + F
    p = up[Y - R:Y + R, X - R:X + R].copy()
    yy, xx = np.mgrid[-R:R, -R:R]
    a = np.clip((Rr + F - np.sqrt(xx * xx + yy * yy)) / (2 * F), 0, 1)
    if name in LABEL:                           # its printed name stays upright: taken out here, drawn live
        lx, ly = LABEL[name]
        lm = np.zeros(p.shape[:2], np.uint8)
        x0, y0 = 2 * (lx - 34) - (X - R), 2 * (ly - 11) - (Y - R)
        roi = p[y0:y0 + 44, x0:x0 + 136]
        lm[y0:y0 + 44, x0:x0 + 136] = (roi.max(axis=2) > 150).astype(np.uint8) * 255
        p = cv2.inpaint(p, cv2.dilate(lm, np.ones((5, 5), np.uint8)), 6, cv2.INPAINT_TELEA)
    lum = p.max(axis=2).astype(np.float32)
    hi = np.clip((lum - 205.0) / 40.0, 0, 1)    # the highlights: they belong to the room, not the knob
    him = (cv2.dilate((hi > 0.05).astype(np.uint8), np.ones((5, 5), np.uint8)) * 255)
    base = cv2.inpaint(p, him, 5, cv2.INPAINT_TELEA)
    light = cv2.GaussianBlur(base.max(axis=2).astype(np.float32), (0, 0), Rr * 0.28)
    cv2.imwrite(os.path.join(OUT, f"t_{name}_base.png"), np.dstack([base, (a * 255).astype(np.uint8)]))
    cv2.imwrite(os.path.join(OUT, f"t_{name}_light.png"), np.clip(light, 1, 255).astype(np.uint8))
    spec = cv2.GaussianBlur(hi, (0, 0), 1.0) * a
    cv2.imwrite(os.path.join(OUT, f"t_{name}_spec.png"), np.dstack([p, (spec * 255).astype(np.uint8)]))

# the lens: its glass at 2x, for the liquid to move (centre 397,345, radius 204)
LC, LR = (397, 345), 204
clean2 = cv2.resize(img, (W * 2, H * 2), interpolation=cv2.INTER_LANCZOS4)   # (the cleaned glass: its words are live)
lens = clean2[2 * (LC[1] - LR):2 * (LC[1] + LR), 2 * (LC[0] - LR):2 * (LC[0] + LR)]
cv2.imwrite(os.path.join(OUT, "lens.jpg"), lens, [cv2.IMWRITE_JPEG_QUALITY, 93])

# the acid: where the green liquid is (R), and the phase its pulse travels by (G): out from the lens, downwards
hsv = cv2.cvtColor(img, cv2.COLOR_BGR2HSV).astype(np.float32)
acid = np.clip((hsv[..., 1] - 110) / 80, 0, 1) * np.clip((hsv[..., 2] - 90) / 90, 0, 1) * \
       ((hsv[..., 0] > 28) & (hsv[..., 0] < 75)).astype(np.float32)
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
phase = 0.9 * np.sqrt((xx - LC[0]) ** 2 + (yy - LC[1]) ** 2) + 0.6 * yy
acid *= np.clip((np.sqrt((xx - LC[0]) ** 2 + (yy - LC[1]) ** 2) - LR + 4) / 8, 0, 1)   # (the lens moves by itself)
for (kx, ky, kr) in TURN.values():               # (nor under the knobs: they turn)
    acid *= np.clip((np.sqrt((xx - kx) ** 2 + (yy - ky) ** 2) - kr) / 4, 0, 1)
phase += 25 * cv2.GaussianBlur(np.random.RandomState(7).rand(H, W).astype(np.float32), (0, 0), 18) * 40
small = (720, 450)
am = cv2.resize(acid, small, interpolation=cv2.INTER_AREA)
ph = cv2.resize(phase, small, interpolation=cv2.INTER_AREA)
out = np.dstack([np.zeros(small[::-1], np.uint8), (np.mod(ph, 256)).astype(np.uint8), (am * 255).astype(np.uint8)])
cv2.imwrite(os.path.join(OUT, "acid.png"), out)
print("moving parts ok")

# ---- liquid (8.12. night): the marked places flow, pulse, drip; the brain floats on its own -----------------------
# boxes (picture px) where the acid flows, and which way: tubes along themselves, drips down, the bar sideways
FLOW = [(455, 25, 800, 185, 0.94, 0.35), (1100, 60, 1290, 165, 0, -1), (1380, 40, 1530, 165, 0, -1),
        (55, 245, 155, 400, 0, 1), (25, 450, 170, 670, 0, 1), (220, 550, 410, 715, 0.45, 0.9),
        (745, 370, 875, 630, 0, 1), (1300, 540, 1420, 605, -1, 0), (900, 600, 1584, 690, -1, 0),
        (1440, 520, 1584, 640, 0, 1), (25, 895, 215, 993, 0, 1), (555, 895, 710, 993, 0, 1),
        (1060, 890, 1530, 993, 0, 1)]
hsv2 = cv2.cvtColor(img, cv2.COLOR_BGR2HSV).astype(np.float32)
acid2 = np.clip((hsv2[..., 1] - 90) / 80, 0, 1) * np.clip((hsv2[..., 2] - 70) / 90, 0, 1) * \
        ((hsv2[..., 0] > 26) & (hsv2[..., 0] < 78)).astype(np.float32)
acid2 = cv2.GaussianBlur(acid2, (0, 0), 1.2)
lines = []
for i, (x0, y0, x1, y1, dx, dy) in enumerate(FLOW):
    m = acid2[y0:y1, x0:x1].copy()
    # soft edges of the box itself
    hh, ww = m.shape
    ey = np.minimum(np.arange(hh), np.arange(hh)[::-1])[:, None]
    ex = np.minimum(np.arange(ww), np.arange(ww)[::-1])[None, :]
    m *= np.clip(np.minimum(ey, ex) / 10.0, 0, 1)
    cv2.imwrite(os.path.join(OUT, f"flow{i}.png"), (m * 255).astype(np.uint8))
    lines.append(f"{x0} {y0} {x1} {y1} {dx} {dy}")
open(os.path.join(OUT, "flow.txt"), "w").write("\n".join(lines) + "\n")
# the drips' tips in the marked places at the bottom and down the sides: where acid ends with air below
tips = []
for (x0, y0, x1, y1, dx, dy) in FLOW:
    if dy < 0.9 or y0 < 880:                      # (the hanging drips at the bottom only)
        continue
    for x in range(x0 + 4, x1 - 4):
        col = acid2[y0:y1, x] > 0.45
        for y in range(len(col) - 8, 8, -1):
            if col[y] and not col[y + 1:y + 8].any() and col[y - 8:y].all():
                tips.append((x, y0 + y))
                break
sel = []
for (x, y) in sorted(tips, key=lambda p: -p[1]):
    if all(abs(x - a) > 18 for a, b in sel):
        sel.append((x, y))
open(os.path.join(OUT, "tips.txt"), "w").write("\n".join(f"{x} {y}" for x, y in sel[:28]) + "\n")
# the brain: lifted out of the lens (2x, soft edge), and the lens behind it left with only its glow
BC, BR = (401, 330), 112
bx0, by0 = 2 * (BC[0] - BR), 2 * (BC[1] - BR)
br = clean2[by0:by0 + 4 * BR, bx0:bx0 + 4 * BR].copy()
yy2, xx2 = np.mgrid[-2 * BR:2 * BR, -2 * BR:2 * BR].astype(np.float32)
da = np.sqrt(xx2 ** 2 + yy2 ** 2) / (2 * BR)
alpha = np.clip((1.0 - da) / 0.22, 0, 1)
cv2.imwrite(os.path.join(OUT, "brain.png"), np.dstack([br, (alpha * 255).astype(np.uint8)]))
lens2 = lens.copy()
ox, oy = bx0 - 2 * (LC[0] - LR), by0 - 2 * (LC[1] - LR)
blurred = cv2.GaussianBlur(lens2, (0, 0), 18)
reg = lens2[oy:oy + 4 * BR, ox:ox + 4 * BR].astype(np.float32)
w2 = np.clip((0.9 - da) / 0.25, 0, 1)[..., None]
lens2[oy:oy + 4 * BR, ox:ox + 4 * BR] = (reg * (1 - w2) + blurred[oy:oy + 4 * BR, ox:ox + 4 * BR] * w2).astype(np.uint8)
cv2.imwrite(os.path.join(OUT, "lens.jpg"), lens2, [cv2.IMWRITE_JPEG_QUALITY, 93])
print("liquid ok", len(sel), "tips")
