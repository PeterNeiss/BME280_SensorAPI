#!/usr/bin/env python3
"""Compares the variants of the compensation (simulate.c, on stdin) with the data sheet's formulas in exact fractions.

Fails unless the libq variant gives the nearest value: always for the temperature and the humidity, and for the
pressure, whose intermediate results are rounded too, in all but 0.5 % of the readings and within 0.0051 Pa.
"""
import sys
from fractions import Fraction as F
from math import floor, trunc

VARIANTS = ["LIBQ", "64BIT", "32BIT", "DOUBLE"]
STEP = {"T": F(1, 100), "P": F(1, 100), "H": F(1, 1024)}


def nearest(x):
    return floor(x + F(1, 2)) if x >= 0 else -floor(-x + F(1, 2))


def exact(c, raw):
    t1, t2, t3, p1, p2, p3, p4, p5, p6, p7, p8, p9, h1, h2, h3, h4, h5, h6 = c
    fine = (F(raw[0], 16384) - F(t1, 1024)) * t2 + (F(raw[0], 131072) - F(t1, 8192)) ** 2 * t3
    t = F(trunc(fine), 2) - 64000
    offset = (t * t * p6 / 32768 + t * p5 * 2) / 4 + p4 * 65536
    scale = (1 + (F(p3) * t * t / 524288 + p2 * t) / 524288 / 32768) * p1
    p = (1048576 - raw[1] - offset / 4096) * 6250 / scale
    p += (p9 * p * p / 2147483648 + p * p8 / 32768 + p7) / 16
    x = F(trunc(fine) - 76800)
    slope = 1 + F(h3) * x / 67108864
    h = (raw[2] - (h4 * 64 + F(h5) * x / 16384)) * h2 / 65536 * slope * (1 + F(h6) * x * slope / 67108864)
    h *= 1 - h1 * h / 524288
    return {
        "T": min(max(fine / 5120, -40), 85),
        "P": min(max(p, 30000), 110000),
        "H": min(max(h, 0), 100),
    }


missed = {(v, q): 0 for v in VARIANTS for q in "TPH"}
worst = {(v, q): F(0) for v in VARIANTS for q in "TPH"}
count = 0
for line in sys.stdin:
    words = line.split()
    count += 1
    want = exact([int(w) for w in words[:18]], [int(w) for w in words[18:21]])
    for i, v in enumerate(VARIANTS):
        for q, w in zip("TPH", words[21 + 3 * i :]):
            got = F(float(w)) if v == "DOUBLE" else int(w) * (F(1) if (v, q) == ("32BIT", "P") else STEP[q])
            worst[v, q] = max(worst[v, q], abs(got - want[q]))
            missed[v, q] += nearest(got / STEP[q]) != nearest(want[q] / STEP[q])
print(count, "readings: largest error, and how many are not the nearest value")
for v in VARIANTS:
    print(f"{v:7}", "  ".join(f"{q} {float(worst[v, q]):10.4g} {100 * missed[v, q] / count:6.2f} %" for q in "TPH"))
ok = missed["LIBQ", "T"] == missed["LIBQ", "H"] == 0
ok = ok and missed["LIBQ", "P"] <= count * 0.005 and worst["LIBQ", "P"] <= F(51, 10000)
sys.exit(not ok or count == 0)
