"""Sculpt the HeadWay bust (a head wearing the head mouse) and write site/bust.bin.

The shape is a signed distance field built from ellipsoids and capsules, turned into
a triangle mesh with marching cubes. 1 unit = 100 mm, x = right, y = up, z = forward,
so the case (140 x 42 mm), the sensor (21 x 16 mm) and the ESP32 board (52 x 28 mm)
are drawn to scale. The case follows the formulas of the project's own 3D-printable model.

Needs: pip install numpy scikit-image manifold3d
Usage: python3 site/src/bust.py

File format (little endian): uint32 vertex count, uint32 index count, then
int16 x,y,z (value / 10000), int8 normal x,y,z, uint8 part, uint16 indices.
Parts: 0 skin, 1 headband, 2 lid, 3 case, 4 sensor, 5 ESP32 board, 6 metal on the board.
"""
import pathlib
import struct

import numpy as np
from manifold3d import Manifold, Mesh
from skimage import measure

OUT = pathlib.Path(__file__).resolve().parent.parent / "bust.bin"


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def smax(a, b, k):
    return -smin(-a, -b, k)


def ell(p, c, r):
    q = [(p[i] - c[i]) / r[i] for i in range(3)]
    k0 = np.sqrt(sum(v * v for v in q))
    k1 = np.sqrt(sum((v / r[i]) ** 2 for i, v in enumerate(q)))
    return k0 * (k0 - 1) / np.maximum(k1, 1e-6)


def cap(p, a, b, ra, rb):
    a, b = np.array(a, float), np.array(b, float)
    d = b - a
    t = np.clip(sum((p[i] - a[i]) * d[i] for i in range(3)) / d.dot(d), 0, 1)
    dist = np.sqrt(sum((p[i] - a[i] - d[i] * t) ** 2 for i in range(3)))
    return dist - (ra + (rb - ra) * t)


def skin(p):
    x, y, z = np.abs(p[0]), p[1], p[2]
    p = (x, y, z)
    d = ell(p, (0, .36, -.14), (.73, .80, .92))                    # cranium
    d = smin(d, ell(p, (0, -.22, .20), (.55, .80, .60)), .22)      # face
    d = smin(d, ell(p, (.20, -.62, .16), (.30, .30, .44)), .20)    # jaw
    d = smin(d, ell(p, (0, -.93, .50), (.20, .15, .19)), .20)      # chin
    d = smin(d, ell(p, (.35, -.20, .50), (.17, .13, .20)), .16)    # cheekbone
    d = smin(d, cap(p, (.06, .15, .74), (.34, .14, .62), .07, .05), .12)   # brow
    d = smax(d, -ell(p, (.23, -.02, .93), (.17, .10, .20)), .14)   # eye socket
    d = smin(d, ell(p, (.235, -.04, .63), (.135, .09, .12)), .05)  # closed lid
    d = smin(d, cap(p, (0, .10, .74), (0, -.24, .915), .05, .085), .11)    # nose
    d = smin(d, ell(p, (.085, -.275, .83), (.065, .055, .08)), .06)  # nostril
    d = smin(d, ell(p, (0, -.505, .755), (.17, .045, .075)), .05)  # upper lip
    d = smin(d, ell(p, (0, -.60, .745), (.14, .05, .075)), .05)    # lower lip
    d = smax(d, -cap(p, (0, -.548, .86), (.17, -.545, .76), .012, .008), .035)
    d = smin(d, cap(p, (0, -.62, -.22), (0, -1.55, -.36), .43, .47), .18)  # neck
    body = cap(p, (0, -1.86, -.42), (1.16, -2.10, -.44), .46, .41)
    body = smin(body, ell(p, (0, -2.50, -.22), (1.15, .85, .55)), .3)
    return smin(d, body, .42)


# the headband follows the skull a few millimetres above the skin
CY, CZ = .10, -.10


def ring_radius(theta):
    r = np.linspace(.4, 1.6, 1200)
    out = []
    for th in np.atleast_1d(theta):
        q = (np.sin(th) * r, CY + np.cos(th) * r, np.full_like(r, CZ))
        out.append(r[np.argmax(skin(q) > .035)])
    return np.array(out)


TH = np.linspace(0, np.pi, 181)
RR = np.convolve(np.pad(ring_radius(TH), 12, "edge"), np.ones(25) / 25, "valid")


def cups(p):
    x = np.abs(p[0])
    rad = np.sqrt(((p[1] + .07) / 1.18) ** 2 + (p[2] - CZ) ** 2)
    dx, dr = np.abs(x - .80) - .085, rad - .27
    return np.minimum(np.maximum(dx, dr), 0) + np.hypot(np.maximum(dx, 0), np.maximum(dr, 0)) - .045


# The case, in the frame of its own model: x along the headband, y to the back, z up from the top of the headband.
# The model is drawn for a headband with a radius of 90 mm, so on() bends every point onto the headband of this head.
LEN, WIDE, HIGH, SEAM, BEND = .70, .21, .232, .10, .90
TOP = CY + RR[0] + .038
ARC = np.concatenate([[0], np.cumsum((RR[1:] + RR[:-1]) / 2 + .038) * (TH[1] - TH[0])])


def on(v):
    turn = np.arctan2(v[:, 0], v[:, 2] + BEND)
    over = np.hypot(v[:, 0], v[:, 2] + BEND) - BEND
    th = np.interp(np.abs(turn) * BEND, ARC, TH)
    r = np.interp(th, TH, RR) + .038 + over
    return np.stack([np.sign(turn) * np.sin(th) * r, CY + np.cos(th) * r, CZ - v[:, 1]], 1)


def soft(c):
    return np.sign(c) * np.abs(c) ** .625


def form(rows=72, cols=80):
    """One smooth surface through rounded sections, the same formulas as the part "form" of the case model."""
    u = np.sin(np.radians(np.linspace(-84, 84, rows)))
    a = np.linspace(0, 2 * np.pi, cols, endpoint=False)
    fade, x = 1 - u ** 4, LEN * u
    rise = (HIGH + 1.1 * LEN ** 2 / (2 * BEND) * u * u) * fade ** 2
    drop = np.sqrt(BEND ** 2 - x * x) - BEND - .03
    y = (WIDE * fade ** .375)[:, None] * soft(np.cos(a))
    s = soft(np.sin(a))
    z = drop[:, None] + (rise + .03)[:, None] * np.maximum(s, 0) + .06 * np.minimum(s, 0)
    v = np.concatenate([np.stack([np.repeat(x[:, None], cols, 1), y, z], 2).reshape(-1, 3), [[x[0], 0, drop[0]], [x[-1], 0, drop[-1]]]])
    t, n, last = [], rows * cols, (rows - 1) * cols
    for i in range(cols):
        k = (i + 1) % cols
        t += [(n, i, k), (n + 1, last + k, last + i)]
        t += [q for r in range(0, last, cols) for q in ((r + i, r + cols + i, r + k), (r + k, r + cols + i, r + cols + k))]
    return Manifold(Mesh(v.astype("f4"), np.array(t, "u4")[:, ::-1]))


def block(at, size):
    return Manifold.cube(size, True).translate(at)


def roll(r, z, deep):
    return Manifold.cylinder(deep, r, r, 240, True).rotate((90, 0, 0)).translate((0, 0, z - r))


outer = form()
outer = outer if outer.volume() > 0 else Manifold()
room = block((0, 0, .11), (.568, .328, .17)) ^ outer.scale((.94, .88, .88))   # never breaks through the lid
wrap = roll(1.038, -.03, 1) ^ block((0, 0, 0), (1.10, 2, 2))       # the case holds the headband by its edges, less towards the tips
lid = outer - block((0, 0, SEAM - .996), (2, 2, 2)) - room - block((.494, 0, .371), (.40, .13, .40))
case = outer - block((0, 0, SEAM + 1), (2, 2, 2)) - room - roll(BEND, 0, .312) - wrap \
    - (roll(BEND, 0, 1) - block((0, 0, 0), (1.10, 2, 2)))
sensor = block((0, 0, .05), (.21, .16, .016)) + block((0, 0, .062), (.04, .04, .012))
board = block((.005, 0, .149), (.52, .28, .016))
for side in (-.127, .127):
    board += block((.005, side, .125), (.381, .025, .05))
metal = block((-.105, 0, .172), (.18, .16, .031)) + block((.245, 0, .17), (.06, .085, .028))


def solid(m, long=.05, crease=32):
    """Bends a solid onto the headband. Normals are smooth, but edges sharper than the crease angle stay sharp."""
    m = m.refine_to_length(long).to_mesh()
    v, t = on(np.asarray(m.vert_properties)[:, :3].astype(float)), np.asarray(m.tri_verts).astype(int)
    f = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
    unit = f / (np.linalg.norm(f, axis=1, keepdims=True) + 1e-12)
    around = [[] for _ in v]
    for i, q in enumerate(t):
        for j in q:
            around[j].append(i)
    seen, vv, nn, tt = {}, [], [], np.empty_like(t)
    for i, q in enumerate(t):
        for c, j in enumerate(q):
            near = [k for k in around[j] if unit[k] @ unit[i] > np.cos(np.radians(crease))]
            n = f[near].sum(0)
            n /= np.linalg.norm(n) + 1e-12
            key = (j, *np.round(n * 12).astype(int))
            if key not in seen:
                seen[key] = len(vv)
                vv.append(v[j]), nn.append(n)
            tt[i, c] = seen[key]
    return np.array(vv), np.array(nn), tt


def strap(cols=20, rows=150):
    """The headband itself: a rounded strip swept from cup to cup."""
    a = np.linspace(0, 2 * np.pi, cols, endpoint=False)
    th = np.linspace(-1.75, 1.75, rows)
    mid = np.interp(np.abs(th), TH, RR) + .01
    up, wide = .028 * np.sign(np.sin(a)) * np.abs(np.sin(a)) ** .5, .135 * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** .5
    r = mid[:, None] + up
    v = np.stack([np.sin(th)[:, None] * r, CY + np.cos(th)[:, None] * r, np.broadcast_to(CZ + wide, r.shape)], 2)
    da, dt = np.roll(v, -1, 1) - np.roll(v, 1, 1), np.gradient(v, axis=0)
    n = np.cross(da, dt)
    n /= np.linalg.norm(n, axis=2, keepdims=True) + 1e-12
    out = np.stack([np.sin(th)[:, None] * up, np.cos(th)[:, None] * up, np.broadcast_to(wide, r.shape)], 2)
    n *= np.sign((n * out).sum(2).mean())
    t = [q for i in range(rows - 1) for c in range(cols)
         for q in ((i * cols + c, (i + 1) * cols + c, i * cols + (c + 1) % cols),
                   (i * cols + (c + 1) % cols, (i + 1) * cols + c, (i + 1) * cols + (c + 1) % cols))]
    return v.reshape(-1, 3), n.reshape(-1, 3), np.array(t)


def mesh(f, lo, hi, step):
    ax = [np.arange(lo[i], hi[i] + step, step) for i in range(3)]
    g = np.meshgrid(*ax, indexing="ij")
    v, t, _, _ = measure.marching_cubes(f(g), 0, spacing=(step,) * 3)
    v += np.array(lo)
    e = 2e-3
    n = np.stack([f([v[:, j] + (e if j == i else 0) for j in range(3)])
                  - f([v[:, j] - (e if j == i else 0) for j in range(3)]) for i in range(3)], 1)
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-9
    return v, n, t


parts = [
    (0, *mesh(skin, (-1.75, -2.62, -1.25), (1.75, 1.35, 1.2), .054)),
    (1, *mesh(cups, (-1.05, -.5, -.5), (1.05, .4, .3), .034)),
    (1, *strap()),
    (2, *solid(lid)), (3, *solid(case)), (4, *solid(sensor)), (5, *solid(board)), (6, *solid(metal)),
]
pos, nor, part, idx, base = [], [], [], [], 0
for k, v, n, t in parts:
    print("part", k, len(v), "vertices")
    pos.append(v), nor.append(n), part.append(np.full(len(v), k, np.uint8)), idx.append(t + base)
    base += len(v)
pos, nor, part, idx = map(np.concatenate, (pos, nor, part, idx))
assert base < 65536
with open(OUT, "wb") as f:
    f.write(struct.pack("<II", len(pos), idx.size))
    f.write(np.round(pos * 10000).astype("<i2").tobytes())
    f.write(np.round(nor * 127).astype("i1").tobytes())
    f.write(part.tobytes())
    f.write(b"\0" * (-f.tell() % 4))
    f.write(idx.astype("<u2").tobytes())
print("Top of the headband at y =", round(TOP, 3))
print("Built", OUT.name, OUT.stat().st_size // 1024, "KB")
