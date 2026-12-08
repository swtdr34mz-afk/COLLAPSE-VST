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
cv2.imwrite(os.path.join(OUT, "kick_ring.png"), sprite_circle(127, 763, 50))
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
