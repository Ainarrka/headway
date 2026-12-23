"""Sculpt the HeadWay bust (a head wearing the head mouse) and write site/bust.bin.

The shape is a signed distance field built from ellipsoids and capsules, turned into
a triangle mesh with marching cubes. 1 unit = 100 mm, x = right, y = up, z = forward,
so the sensor (21 x 16 mm) and the ESP32 board (52 x 28 mm) are drawn to scale.

Needs: pip install numpy scikit-image
Usage: python3 site/src/bust.py

File format (little endian): uint32 vertex count, uint32 index count, then
int16 x,y,z (value / 10000), int8 normal x,y,z, uint8 part, uint16 indices.
Parts: 0 skin, 1 headband, 2 electronics.
"""
import pathlib
import struct

import numpy as np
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


def local(p, theta):
    """Coordinates of p in the frame of the band at angle theta: along, out, forward."""
    r = np.interp(abs(theta), TH, RR)
    s, c = np.sin(theta), np.cos(theta)
    x, y = p[0] - s * r, p[1] - CY - c * r
    return x * c - y * s, x * s + y * c, p[2] - CZ


def box(q, h, rnd):
    d = [np.abs(q[i]) - h[i] + rnd for i in range(3)]
    out = np.sqrt(sum(np.maximum(v, 0) ** 2 for v in d))
    return out + np.minimum(np.maximum(np.maximum(d[0], d[1]), d[2]), 0) - rnd


def band(p):
    th = np.arctan2(p[0], p[1] - CY)
    r = np.hypot(p[0], p[1] - CY)
    q = (np.maximum(np.abs(th) - 1.72, 0) * r, r - np.interp(np.abs(th), TH, RR) - .01, p[2] - CZ)
    d = box(q, (.02, .028, .085), .026)
    x = np.abs(p[0])
    rad = np.sqrt(((p[1] + .07) / 1.18) ** 2 + (p[2] - CZ) ** 2)
    dx, dr = np.abs(x - .80) - .085, rad - .27
    cup = np.minimum(np.maximum(dx, dr), 0) + np.hypot(np.maximum(dx, 0), np.maximum(dr, 0)) - .045
    return smin(d, cup, .03)


def electronics(p):
    a = local(p, 0.0)                                              # sensor, flat on top
    d = box((a[0], a[1] - .085, a[2]), (.105, .045, .085), .022)
    b = local(p, .72)                                              # ESP32 board on the side
    d = np.minimum(d, box((b[0], b[1] - .085, b[2]), (.26, .045, .14), .022))
    th = np.arctan2(p[0], p[1] - CY)                               # wires between them
    r = np.hypot(p[0], p[1] - CY)
    q = np.hypot(r - np.interp(np.abs(th), TH, RR) - .055, p[2] - CZ) - .02
    return np.minimum(d, np.maximum(q, np.maximum(-th, th - .72)))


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
    mesh(skin, (-1.75, -2.62, -1.25), (1.75, 1.35, 1.2), .054),
    mesh(band, (-1.05, -.5, -.5), (1.05, 1.4, .3), .034),
    mesh(electronics, (-.25, .3, -.35), (1.2, 1.5, .15), .0175),
]
pos, nor, part, idx, base = [], [], [], [], 0
for k, (v, n, t) in enumerate(parts):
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
print("Built", OUT.name, OUT.stat().st_size // 1024, "KB")
