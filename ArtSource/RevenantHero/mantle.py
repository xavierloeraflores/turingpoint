"""Woven shoulder wrap with a forked train, weighted folds and loose warp ends."""
from math import cos, exp, pi, sin
import random
from geometry import V, TAU, WEAVE, SCAN_CLOTH


def garment_weight(p):
    upper = min(1, max(0, (p.z - 135) / 18))
    lower = min(1, max(0, (118 - p.z) / 25))
    return {"chest": upper, "mantle_mid": 1 - upper - lower, "mantle_tail": lower}


def drape(a, t, nick=0):
    side, front = sin(a), cos(a)
    back = max(0, -front)
    top = 174.0 - 1.2 * front + .8 * sin(a + .3)
    hem = (161.5 + .6 * max(0, front) - 15.4 * exp(-((a - .87) / .37)**2)
           - 10.8 * exp(-((a - 5.5) / .40)**2) - back * (10 + 13 * back**3)
           - 80 * exp(-((a - pi - .06) / .30)**2) - 23 * exp(-((a - 2.72) / .19)**2)
           - 20 * exp(-((a - 3.67) / .18)**2))
    hem += (1.2 * sin(12 * a) + .9 * cos(19 * a) + nick) * (1 + .32 * back)
    # Start on a rounded neckline, spreading across the shoulders before the
    # hanging section. Sag the folds toward the sternum, with an offset gather.
    spread = 1 - (1 - min(1, t / .57))**1.45
    drop = max(0, (t - .4) / .6)
    shoulder = 168.1 - 3.25 * max(0, front)
    z = top + (shoulder - top) * min(1, t / .40)
    z += drop * (hem - shoulder)
    diagonal = .36 * sin(a - .9) + .50 * cos(2 * a - .7)
    folds = ((1.02 * sin(30 * t + 3.9 * diagonal) + .38 * sin(57 * t + 5 * diagonal))
             * (1 - t)**1.15 * min(1, 9 * t))
    pleats = (1.1 * sin(16 * a + 3.5 * t) + .50 * cos(27 * a - 2 * t)) * (.12 + .76 * drop)
    # Broad bias folds hang between the shoulder anchor points in back.
    sag = z - 2.4 * sin(a + .5) + 12.5 * back**2
    bias = (1.65 * sin(sag * .85) + .43 * cos(sag * 1.65)) * exp(-((z - 156) / 14)**2)
    ripple = folds + pleats + back**.65 * bias
    width = 7.0 + 13.9 * spread + 1.1 * drop + ripple
    depth = 7.0 + (5.9 + .8 * back) * spread + (2.9 * back - .35) * drop + ripple
    return V((side * width + .85 * back * drop, -1.2 - front * depth,
              z + (1 - drop) * (.70 * sin(2 * a + 1.7) + .35 * cos(5 * a + 3 * t))))


def mantle(g):
    rng = random.Random(121)
    count, levels = 168, 62
    nicks = [rng.uniform(-1.6, 1.6) - (rng.uniform(1.8, 4.4) if i % 13 == 4 else 0) for i in range(count)]
    tears = [(rng.uniform(0, count), rng.uniform(.60, .99) * levels,
              rng.uniform(.8, 2.2), rng.uniform(1.2, 4.0)) for _ in range(41)]

    def hole(i, j):
        return any(((i + .5 - x) / w)**2 + ((j + .5 - y) / h)**2 < 1 for x, y, w, h in tears)

    pts = []
    for j in range(levels + 1):
        t = j / levels
        pts.append([drape(i * TAU / count, t, nicks[i]) for i in range(count)])
    # The straight grain runs down the garment. Measure the distance along each
    # column so the long train has the same yarn pitch as the shoulder wrap.
    rows = [row + [row[0]] for row in pts]
    coords = []
    lengths = [0.] * (count + 1)
    for j, row in enumerate(rows):
        if j:
            lengths = [d + (p - q).length for d, p, q in zip(lengths, row, rows[j - 1])]
        coords.append([(i * 4.0 / count, -d / 24) for i, d in enumerate(lengths)])
    g.grid(garment_weight, SCAN_CLOTH, rows, uv=coords, skip=hole)
    # Hem curl and stray yarns share the same skin weights as their anchors.
    for i in range(count):
        k = (i + 1) % count
        for j in range(levels // 2, levels + 1):
            edge = j == levels or hole(i, j)
            if not edge or hole(i, j - 1):
                continue
            a, b = pts[j][i], pts[j][k]
            g.cable(garment_weight, WEAVE, [a, a.lerp(b, .5) + V((0, .02, -.06)), b], .095, 5, 2)
            for _ in range(3 if j == levels else 2):
                p = a.lerp(b, rng.random())
                length = rng.uniform(.35, 2.8) * (1.3 if p.z < 135 else 1.)
                end = V((rng.uniform(-.62, .62), rng.uniform(-.38, .38), -length))
                g.cable(garment_weight, WEAVE, [p, p + .54 * end + V((.12, 0, 0)), p + end],
                        rng.uniform(.033, .065), 4, 2)
    # Rolled edge around the neck opening, turned under against the lining.
    rows = []
    for j in range(9):
        radius = j * TAU / 8
        rows.append([pts[0][i] + V((sin(i * TAU / count) * .39 * cos(radius),
                                      -cos(i * TAU / count) * .39 * cos(radius), .41 * sin(radius)))
                     for i in range(count)])
    g.grid("chest", WEAVE, rows, True)
