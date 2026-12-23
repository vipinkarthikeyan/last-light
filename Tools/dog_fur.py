"""Grow each dog's coat, hair by hair, on the skin that dog_rig.py made: Saved/DogRig/v2/<Name>.npz -> <Name>.fur (+ fur_<Name>.png).

  python Tools/dog_fur.py [Shepherd|Husky]      then Tools/import_dog_fur.py in the editor

The comb direction is the way skin distance from the nose grows: back over the head and body, down the legs, out to the tip
of the tail. Hairs walk over the skin in that direction at a height of their own, so the coat lies along the body, and their
ends are drawn together into locks.
"""
import struct
import sys
from pathlib import Path

import cv2
import numpy as np
from scipy import sparse
from scipy.sparse.csgraph import dijkstra
from scipy.spatial import cKDTree

OUT = Path(__file__).resolve().parents[1] / "Saved" / "DogRig" / "v2"
COUNT, POINTS = 230000, 7
EYES = {"Shepherd": ((56.8, 2.2, 75.6), (56.5, -5.5, 75.2)), "Husky": ((50.9, 3.8, 67.), (50.9, -3.7, 67.5))}
NOSE = {"Shepherd": 3.3, "Husky": 2.6}
SAT = {"Shepherd": .7, "Husky": .88}                       # the same sun-faded coats DogModel.cpp sets on the skin


def ramp(v, a, b):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def unit(v):
    return v / (np.linalg.norm(v, axis=-1, keepdims=True) + 1e-9)


def grow(name, count=COUNT):
    d = np.load(OUT / f"{name}.npz")
    p, n, weld, tri, uv = d["p"], unit(d["n"]), d["weld"], d["tri"], d["uv"]
    f, V, shep = weld[tri], len(d["p"]), name == "Shepherd"
    rng = np.random.default_rng(11 if shep else 12)
    e = np.vstack([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]])
    e = np.unique(np.sort(e, 1), axis=0)
    e = e[e[:, 0] != e[:, 1]]
    L = np.linalg.norm(p[e[:, 0]] - p[e[:, 1]], axis=1) + 1e-6
    G = sparse.coo_matrix((np.r_[L, L], (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), (V, V)).tocsr()
    A = sparse.coo_matrix((np.ones(2 * len(e)), (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), (V, V)).tocsr()
    A = sparse.diags(1 / np.maximum(np.asarray(A.sum(1)).ravel(), 1)) @ A

    def blur(v, times):
        for _ in range(times):
            v = A @ v
        return v

    # ---- the comb
    tip = int(np.argmax(p[:, 0] * d["head"]))
    far = dijkstra(G, indices=tip, directed=False)
    lost = ~np.isfinite(far)
    if lost.any():                                         # loose shells take the value of the nearest skin
        good = np.flatnonzero(~lost)
        far[lost] = far[good[cKDTree(p[good]).query(p[lost])[1]]]
    far = blur(far, 6)
    a, b, c = (p[f[:, k]] for k in range(3))
    N = np.cross(b - a, c - a)
    twice = np.linalg.norm(N, axis=1) + 1e-9
    fn = N / twice[:, None]
    grad = (np.cross(fn, c - b) * far[f[:, 0], None] + np.cross(fn, a - c) * far[f[:, 1], None] + np.cross(fn, b - a) * far[f[:, 2], None]) / twice[:, None]
    flow = np.zeros((V, 3))
    for k in range(3):
        np.add.at(flow, f[:, k], unit(grad) * twice[:, None])
    flow = unit(flow)
    trunk = 1 - np.maximum(np.maximum(d["head"], d["paw"]), np.clip(d["brush"] * (p[:, 0] < (-38 if shep else -20)), 0, 1))
    flow = flow + np.array([0, 0, -.45]) * (trunk * ramp(np.abs(n[:, 1]), .2, .9))[:, None]   # flanks also hang
    flow -= n * (flow * n).sum(1, keepdims=True)
    flow = blur(unit(flow), 40)
    flow -= n * (flow * n).sum(1, keepdims=True)
    flow = unit(flow)

    # ---- how long, how upright
    x, z = p[:, 0], p[:, 2]
    leg = (1 - ramp(z, 14, 40 if shep else 36)) * (1 - d["brush"] * (x < -40))
    eye_x = EYES[name][0][0]
    face = d["head"] * ramp(x, eye_x - 11, eye_x - 3)
    tail = d["brush"] * ramp(x, -38, -46) if shep else d["brush"] * ramp(z, 46, 54) * ramp(x, -12, -22)
    neck = d["throat"] * (1 - d["head"])
    ln = np.full(V, 3.3 if shep else 3.7)
    ln += neck * (1.5 if shep else 1.9)
    ln = ln * (1 - leg) + (.9 if shep else 1.05) * leg
    ln = ln * (1 - d["head"]) + d["head"] * 1.9
    ln = ln * (1 - face) + face * .5
    ln = ln * (1 - d["ear"]) + d["ear"] * .75
    ln = ln * (1 - tail) + tail * (5.4 if shep else 6.2)
    ln = ln * (1 - d["paw"]) + d["paw"] * .55
    ln = np.maximum(blur(ln, 30), .35)
    rim = np.min([np.linalg.norm(p - np.array(q), axis=1) for q in EYES[name]], 0)
    ln = np.minimum(ln, np.maximum(.22, .1 + .13 * rim))   # velvet round the eyes
    lift = .34 + .04 * neck + .22 * np.maximum(face, d["ear"]) + .28 * tail * (1.6 if not shep else .7)
    lift = blur(lift, 20)

    # ---- where nothing grows
    col = d["color"]
    pink = (col[:, 0] > col[:, 1] * 1.22) & (col[:, 2] > col[:, 1] * 1.0) & (col[:, 0] > .16) & (x > eye_x - 6) & (z < EYES[name][0][2] - 4)
    bare = np.maximum(d["strap"], blur(pink.astype(float), 3) * 2 if shep else 0)
    skin = cKDTree(p)
    if d["strap"].max() > .5:                              # the harness, its buckles and the threads round them
        webbing = p[(d["strap"] > .3) | ((col[:, 0] > col[:, 1] * 1.5) & (d["head"] < .1) & (col[:, 0] > .1))]
        bare = np.maximum(bare, cKDTree(webbing).query(p, workers=-1)[0] < .3)
    eyes = []
    for k, eye in enumerate(EYES[name]):                   # read off a side view (x, z) and a front view (y, z)
        near = np.flatnonzero((np.abs(z - eye[2]) < .5) & (np.abs(p[:, 0] - eye[0]) < .5) & (n[:, 1] > .2) if k == 0 else
                              (np.abs(z - eye[2]) < .5) & (np.abs(p[:, 1] - eye[1]) < .5) & (n[:, 0] > .1) & (d["head"] > .5))
        eyes.append(np.median(p[near], 0))
        bare = np.maximum(bare, np.linalg.norm(p - eyes[-1], axis=1) < 1.25)
    print(name, "eyes at", np.round(eyes, 1).tolist())
    bare = np.maximum(bare, np.linalg.norm(p - p[tip], axis=1) < NOSE[name])
    bare = np.maximum(bare, (z < 1.) * 1.)
    fur = np.clip(1 - 1.6 * blur(bare, 4), 0, 1)
    # Pinched folds inside the scan (mouth, under the harness) face away from open air: keep hair off them too.
    probe = p + n * 1.2
    dist, near = skin.query(probe, workers=-1)
    fur *= ramp(dist, .5, .95)

    # ---- roots, evenly over the skin; short coats need more hairs to cover it
    area = twice / 2
    dens = fur[f].mean(1) * (1 + 1.3 * ramp(ln[f].mean(1), 2.2, .5))
    pick = rng.choice(len(f), count, p=area * dens / (area * dens).sum())
    r1, r2 = np.sqrt(rng.random(count)), rng.random(count)
    bc = np.stack([1 - r1, r1 * (1 - r2), r1 * r2], 1)
    at = lambda v: (v[f[pick]] * (bc if v.ndim == 1 else bc[..., None])).sum(1)
    root, rn, rl = at(p), unit(at(n)), at(ln)
    ruv = (uv[tri[pick]] * bc[..., None]).sum(1)
    under = rng.random(count) < .45                        # soft undercoat below the long guard hairs
    length = rl * np.where(under, rng.uniform(.5, .75, count), rng.uniform(.82, 1.18, count))
    high = at(lift) * length * np.where(under, .7, 1.) * rng.uniform(.75, 1.25, count)
    sway = rng.normal(0, .16, count)

    # ---- walk every hair over the skin
    T = np.linspace(0, 1, POINTS)
    path = np.zeros((count, POINTS, 3))
    path[:, 0] = root - rn * np.minimum(.12, .1 * length)[:, None]
    foot = root.copy()
    for k in range(1, POINTS):
        _, i = skin.query(foot, k=3, workers=-1)
        g, m = flow[i].mean(1), unit(n[i].mean(1))
        side = np.cross(m, g)
        g = unit(g + side * (sway * (1 + .8 * T[k]))[:, None])
        foot = foot + g * (length / (POINTS - 1))[:, None]
        _, i = skin.query(foot, k=3, workers=-1)
        m = unit(n[i].mean(1))
        foot = foot - m * ((foot - p[i].mean(1)) * m).sum(1, keepdims=True)
        path[:, k] = foot + m * (high * T[k] ** .6)[:, None]

    # ---- locks
    locks = count // 22
    lead = rng.choice(count, locks, replace=False)
    lead = lead[~under[lead]]
    own = lead[cKDTree(root[lead]).query(root, workers=-1)[1]]
    pull = (.62 * np.clip((length - .8) / 2, 0, 1) * rng.uniform(.5, 1.1, count))[:, None] * T ** 1.6
    frac = np.minimum(length / length[own], 1.)
    goal = path[own, -1] * frac[:, None] + root[own] * (1 - frac[:, None])
    gap = goal - path[:, -1]
    size = np.linalg.norm(gap, axis=1, keepdims=True)
    gap *= np.minimum(1, 1.1 / (size + 1e-6))
    path += gap[:, None] * pull[..., None]

    # ---- colour: the scan's own coat, faded like the skin material, darker at the root, no two hairs quite alike
    s = col ** 2.2
    lum = (s * [.3, .59, .11]).sum(1, keepdims=True)
    s = lum + (s - lum) * SAT[name]
    s = blur(s, 1)
    tint = at(s) * rng.lognormal(0, .2, count)[:, None]
    lock = rng.lognormal(0, .13, count)[own]
    tint = tint * lock[:, None]
    shade = .62 + .5 * T ** .8
    colour = np.clip(tint[:, None] * shade[None, :, None], .0006, .92)

    # Hairs that dive under a strap or a fold only show as dashes: leave them out.
    q = path[:, 1:]
    _, i = skin.query(q.reshape(-1, 3), k=4, workers=-1)
    over = (((q.reshape(-1, 1, 3) - p[i]) * n[i]).sum(2)).min(1).reshape(count, -1)
    keep = (over[:, 2:] > .015).all(1)
    for c, size in [(e, 1.05) for e in eyes] + [(p[tip], NOSE[name] * .9)]:   # nothing hangs over the eyes or the nose
        keep &= (np.linalg.norm(path - c, axis=2) > size).all(1)
    if shep:                                               # or into the mouth
        keep &= ~(cKDTree(p[pink]).query(path.reshape(-1, 3), workers=-1)[0] < .12).reshape(count, -1).any(1)
    path, colour, ruv, under, length, own, high = (v[keep] for v in (path, colour, ruv, under, length, own, high))
    print(name, "left out", count - len(path), "hairs under the skin")
    count = len(path)

    with open(OUT / f"{name}.fur", "wb") as o:
        o.write(struct.pack("<2I", count, POINTS))
        for v in (path, colour, ruv, np.where(under, .8, 1.) * (.6 + .4 * np.clip(length / 2, 0, 1)), own):
            o.write(v.astype("<i4" if v.dtype.kind == "i" else "<f4").tobytes())
    print(name, count, "hairs; length", np.percentile(length, [5, 50, 95]).round(2), "cm; coat stands", round(float(np.percentile(high, 95)), 2),
          "cm; pieces cut off from the nose:", int(lost.sum()), "points")
    picture(name, p, f, path, colour)


def picture(name, p, f, path, colour):
    S, W, H = 13, 1900, 1400
    out = np.full((H, W, 3), .32)
    seg0, seg1, c = path[:, :-1].reshape(-1, 3), path[:, 1:].reshape(-1, 3), colour[:, 1:].reshape(-1, 3)
    keep = np.flatnonzero(seg0[:, 1] > np.median(p[:, 1]) - 1)
    keep = keep[np.argsort(seg0[keep, 1])]
    out = (out * 255).astype(np.uint8).copy()
    q = lambda v: np.stack([W / 2 - 60 + v[:, 0] * S, H - 30 - v[:, 2] * S], 1)
    A_, B_ = (q(seg0[keep]) * 16).astype(int), (q(seg1[keep]) * 16).astype(int)
    C = (np.clip(c[keep] * 1.5, 0, 1) ** (1 / 2.2) * 255)[:, ::-1]
    for i in range(len(keep)):
        cv2.line(out, tuple(map(int, A_[i])), tuple(map(int, B_[i])), C[i].tolist(), 1, cv2.LINE_AA, 4)
    cv2.imwrite(str(OUT / f"fur_{name}.png"), out)


if __name__ == "__main__":
    for who in sys.argv[1:] or ("Shepherd", "Husky"):
        grow(who)
        # The old binding belongs to the old coat; the editor would write a second one beside it.
        (OUT.parents[2] / "Content" / "Characters" / "Dogs" / f"GR_{who}Fur_Binding.uasset").unlink(missing_ok=True)
