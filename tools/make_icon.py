#!/usr/bin/env python3
"""Draws the VersionForge icon (256x256): two arrows of glowing hot metal (update up,
downgrade down) being worked on an anvil, with forge light and sparks.

Shapes are signed distance fields, so edges are anti-aliased and corners rounded.
Writes a binary PPM; convert with `sips -s format jpeg icon.ppm --out icon.jpg` (macOS)
or any image tool.

Usage: python3 make_icon.py icon.ppm
"""
import math
import random
import sys

N = 256


# --- helpers -----------------------------------------------------------------

def clamp(v, lo=0.0, hi=1.0):
    return lo if v < lo else hi if v > hi else v


def smoothstep(e0, e1, x):
    t = clamp((x - e0) / (e1 - e0))
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    t = clamp(t)
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)


def add(a, b, k):
    return (a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k)


def hexc(s):
    return (int(s[0:2], 16), int(s[2:4], 16), int(s[4:6], 16))


def sd_polygon(px, py, poly):
    """Signed distance to a closed polygon (negative inside)."""
    d = float("inf")
    sign = 1.0
    n = len(poly)
    j = n - 1
    for i in range(n):
        ax, ay = poly[j]
        bx, by = poly[i]
        ex, ey = bx - ax, by - ay
        wx, wy = px - ax, py - ay
        t = clamp((wx * ex + wy * ey) / (ex * ex + ey * ey))
        dx, dy = wx - ex * t, wy - ey * t
        d = min(d, dx * dx + dy * dy)
        c1 = py >= ay
        c2 = py < by
        c3 = ex * wy > ey * wx
        if (c1 and c2 and c3) or (not c1 and not c2 and not c3):
            sign = -sign
        j = i
    return sign * math.sqrt(d)


def sd_capsule(px, py, ax, ay, bx, by, r):
    ex, ey = bx - ax, by - ay
    wx, wy = px - ax, py - ay
    t = clamp((wx * ex + wy * ey) / (ex * ex + ey * ey))
    return math.hypot(wx - ex * t, wy - ey * t) - r


def coverage(d):
    return clamp(0.5 - d)


# --- palette -----------------------------------------------------------------

BG_EDGE = hexc("0d0908")
BG_MID = hexc("24120b")
FORGE = hexc("ff5a14")
EMBER = hexc("ff8a2a")

METAL_RIM = hexc("8f1f08")     # thin scale on the outline
METAL_EDGE = hexc("e43d0b")    # cooler rim of the hot metal
METAL_MID = hexc("ff7a18")
METAL_HOT = hexc("ffc23a")
METAL_CORE = hexc("fff7de")    # white-hot centre

IRON_LIGHT = hexc("5d544e")
IRON_DARK = hexc("1c1715")
IRON_OUTLINE = hexc("0b0807")
ANVIL_FACE_HOT = hexc("ffb15a")
ANVIL_FACE = hexc("8c847e")
ANVIL_FACE_EDGE = hexc("c9c1ba")


# --- shapes ------------------------------------------------------------------

def arrow(cx, tip_y, base_y, tail_y, head_w=66.0, shaft_w=26.0):
    hw, sw = head_w / 2, shaft_w / 2
    return [(cx, tip_y), (cx + hw, base_y), (cx + sw, base_y), (cx + sw, tail_y),
            (cx - sw, tail_y), (cx - sw, base_y), (cx - hw, base_y)]


ARROW_R = 3.5                     # corner rounding
UP = arrow(94, 40, 84, 141)       # update, standing on the anvil
DOWN = arrow(162, 141, 96, 40)    # downgrade, pressing into the anvil

ANVIL_TOP = 146.0
ANVIL = [
    (16, 151), (40, 147), (62, 145), (214, 145), (218, 149), (218, 166), (214, 170),
    (182, 170), (164, 182), (162, 196), (190, 208), (196, 222), (60, 222), (66, 208),
    (94, 196), (92, 182), (74, 170), (60, 170), (42, 163),
]
ANVIL_R = 2.0

random.seed(11)
SPARKS = []
for origin in (94, 162):
    for _ in range(16):
        side = random.choice((-1, 1))
        vx = side * random.uniform(25, 95)
        vy = -random.uniform(60, 150)
        t = random.uniform(0.25, 0.75)
        g = 160.0

        def pos(tt, vx=vx, vy=vy, o=origin):
            return o + vx * tt, ANVIL_TOP - 2 + vy * tt + g * tt * tt

        x1, y1 = pos(t)
        x0, y0 = pos(max(0.0, t - 0.05))
        if y1 > ANVIL_TOP - 4 or not (8 < x1 < 248) or y1 < 10:
            continue
        SPARKS.append((x0, y0, x1, y1, random.uniform(0.9, 1.8)))


# --- shading -----------------------------------------------------------------

def background(x, y):
    # Forge light rising from below the anvil, darker toward the corners.
    d = math.hypot((x - 128) / 1.25, (y - 205) / 1.0)
    col = mix(BG_MID, BG_EDGE, smoothstep(30, 230, d))
    col = add(col, FORGE, 0.42 * math.exp(-d / 55.0))
    vignette = math.hypot(x - 128, y - 128) / 181.0
    k = 1 - 0.35 * smoothstep(0.55, 1.0, vignette)
    return (col[0] * k, col[1] * k, col[2] * k)


def metal(d, y):
    """Hot metal: white-hot deep inside, orange toward the edges, hottest near the anvil."""
    heat = 0.55 + 0.45 * smoothstep(30, 145, y)
    col = mix(METAL_EDGE, METAL_MID, smoothstep(0.5, 4.0, -d))
    col = mix(col, METAL_HOT, smoothstep(3.0, 8.0, -d) * heat)
    col = mix(col, METAL_CORE, smoothstep(8.0, 13.0, -d) * heat)
    return mix(METAL_RIM, col, smoothstep(0.0, 1.6, -d))


def anvil_color(x, y, d):
    t = (y - ANVIL_TOP) / (222 - ANVIL_TOP)
    col = mix(IRON_LIGHT, IRON_DARK, smoothstep(0.0, 1.0, t))
    # Forge light from below-left catches the left flank.
    col = add(col, EMBER, 0.18 * smoothstep(110, 20, x) * smoothstep(0.2, 1.0, t))
    # Rim light from the forge along the lower edges.
    col = add(col, FORGE, 0.30 * smoothstep(-5.0, -1.0, d) * smoothstep(175, 222, y))
    # Polished working face, glowing where the hot arrows touch it.
    if y < ANVIL_TOP + 10:
        heat = max(math.exp(-((x - 94) / 26.0) ** 2), math.exp(-((x - 162) / 26.0) ** 2))
        face = mix(ANVIL_FACE, ANVIL_FACE_HOT, heat)
        face = mix(face, ANVIL_FACE_EDGE, smoothstep(ANVIL_TOP + 3.5, ANVIL_TOP + 1.5, y) * (1 - heat))
        col = mix(col, face, smoothstep(ANVIL_TOP + 10, ANVIL_TOP + 8, y))
        # Shadow line under the face plate.
        col = mix(col, IRON_DARK, 0.6 * math.exp(-((y - (ANVIL_TOP + 10.5)) / 1.2) ** 2))
    # Thin dark outline for definition.
    return mix(col, IRON_OUTLINE, smoothstep(-2.2, -0.2, d))


def shade(x, y):
    col = background(x, y)

    d_up = sd_polygon(x, y, UP) - ARROW_R
    d_down = sd_polygon(x, y, DOWN) - ARROW_R
    d_arrows = min(d_up, d_down)
    d_anvil = sd_polygon(x, y, ANVIL) - ANVIL_R

    # Glow around the hot metal and on the anvil face below it.
    col = add(col, FORGE, 0.55 * math.exp(-max(d_arrows, 0.0) / 9.0) * (d_arrows > 0))

    # Sparks (glow, then core).
    for x0, y0, x1, y1, r in SPARKS:
        ds = sd_capsule(x, y, x0, y0, x1, y1, r)
        if ds < 12:
            col = add(col, EMBER, 0.45 * math.exp(-max(ds, 0.0) / 3.5))
            col = mix(col, METAL_HOT, coverage(ds))
            col = mix(col, METAL_CORE, coverage(ds + 0.6))

    a = coverage(d_anvil)
    if a > 0:
        col = mix(col, anvil_color(x, y, d_anvil), a)

    a = coverage(d_arrows)
    if a > 0:
        col = mix(col, metal(d_arrows, y), a)

    return tuple(clamp(c / 255.0) * 255.0 for c in col)


def main():
    out = bytearray()
    for py in range(N):
        for px in range(N):
            c = shade(px + 0.5, py + 0.5)
            out += bytes(int(v + 0.5) for v in c)
    with open(sys.argv[1], "wb") as f:
        f.write(b"P6\n256 256\n255\n" + bytes(out))


if __name__ == "__main__":
    main()
