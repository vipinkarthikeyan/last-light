"""Cuts clothes for the MetaHumans of Day One from their own bodies: trousers, a knitted top, socks, trainers.

The MetaHuman presets come barefoot in a T-shirt and shorts. This turns each body part into a solid on a grid, grows
and smooths it into cloth or shoe leather, skins the grid with surface nets and presses folds into it. Everything is
measured from the wearer, so it fits any preset.

  1. editor:   -run=pythonscript -script=Tools/import_wear.py    with WEAR=dump   (bodies  -> Saved/Cloth)
  2. python Tools/people_wear.py Celeste:sweater Mateo:tee Aera:coat Kelvin:hoodie:lite   (garments -> Saved/Cloth)
     tops: tee, sweater, hoodie, coat, flannel, rolled (a flannel with the sleeves turned up), jacket (open over a tee)
     "lite" is a coarser cut for the crowd; a fourth word cuts the trousers: jeans, slim, chino or cargo
     a fifth names a second outfit for the same person: Mateo:hoodie:lite:cargo:B -> Mateo_wearB_*
  3. editor:   the same script with WEAR=build                                    (skinned meshes, git-ignored)
"""
import sys
from pathlib import Path
import cv2
import numpy as np
from scipy import ndimage as nd
from scipy.spatial import cKDTree

OUT = Path(__file__).resolve().parent.parent / "Saved/Cloth"
DENIM, KNIT, CANVAS, RUBBER, LACE, SOCK, TEE, HOODIE, COAT, FLANNEL, JACKET, CHINO, CARGO = range(13)
CLOTH = dict(tee=TEE, sweater=KNIT, hoodie=HOODIE, coat=COAT, flannel=FLANNEL, rolled=FLANNEL, jacket=JACKET, jeans=DENIM, slim=DENIM, chino=CHINO, cargo=CARGO)


def load(who, tag):
    v = np.fromfile(OUT / f"{who}_{tag}_v.bin").reshape(-1, 3)
    t = np.fromfile(OUT / f"{who}_{tag}_t.bin", "i4").reshape(-1, 3)
    m = np.fromfile(OUT / f"{who}_{tag}_m.bin", "i4")
    return v, t, m


class Grid:
    """A box of cells of size h with its corner at lo; arrays are indexed [z, y, x]."""
    def __init__(self, lo, hi, h):
        self.lo, self.h = np.array(lo, float), h
        self.n = np.ceil((np.array(hi) - lo) / h).astype(int) + 1

    def axes(self):
        return [self.lo[k] + np.arange(self.n[k]) * self.h for k in range(3)]

    def solid(self, v, t):
        """Everything the triangles close off, slice by slice; open ends and double layers do not matter."""
        out = np.zeros(self.n[::-1], bool)
        q = v[t]
        zlo, zhi = q[..., 2].min(1), q[..., 2].max(1)
        for k, z in enumerate(self.axes()[2] + 1e-5):
            c = q[(zlo < z) & (zhi > z)]
            if not len(c):
                continue
            ends = []
            for a, b in ((0, 1), (1, 2), (2, 0)):
                za, zb = c[:, a, 2], c[:, b, 2]
                cross = (za - z) * (zb - z) < 0
                f = np.where(cross, (z - za) / np.where(cross, zb - za, 1), np.nan)
                ends.append(c[:, a, :2] + f[:, None] * (c[:, b, :2] - c[:, a, :2]))
            e = np.stack(ends, 1)
            order = np.argsort(np.isnan(e[..., 0]), 1)[:, :2]
            seg = np.take_along_axis(e, order[..., None], 1)
            px = np.round((seg - self.lo[:2]) / self.h * 16).astype(np.int32)
            wall = np.zeros((self.n[1] + 2, self.n[0] + 2), np.uint8)
            for a, b in px:
                cv2.line(wall, tuple(int(i) + 16 for i in a), tuple(int(i) + 16 for i in b), 1, 1, cv2.LINE_8, 4)
            cv2.floodFill(wall, None, (0, 0), 2)
            out[k] = wall[1:-1, 1:-1] != 2
        return out

    def dist(self, s):
        """Signed distance to a solid in cm, negative inside."""
        return (nd.distance_transform_edt(~s) - nd.distance_transform_edt(s)) * self.h

    def skin(self, d):
        """Surface nets: one vertex per cell the surface passes through, one quad per edge it crosses."""
        s = d < 0
        z, y, x = [n - 1 for n in d.shape]
        corner = [(a, b, c) for a in (0, 1) for b in (0, 1) for c in (0, 1)]
        cut = lambda o: np.s_[o[0]:z + o[0], o[1]:y + o[1], o[2]:x + o[2]]
        n_in = sum(s[cut(o)].astype(int) for o in corner)
        live = (n_in > 0) & (n_in < 8)
        idx = -np.ones(live.shape, int)
        idx[live] = np.arange(live.sum())
        at = np.argwhere(live)
        total, count = np.zeros((len(at), 3)), np.zeros(len(at))
        val = {o: d[tuple((at + o).T)] for o in corner}
        for a in corner:
            for k in range(3):
                if a[k]:
                    continue
                b = tuple(1 if i == k else a[i] for i in range(3))
                hit = (val[a] < 0) != (val[b] < 0)
                f = val[a][hit] / (val[a][hit] - val[b][hit])
                p = np.tile(np.array(a, float), (hit.sum(), 1))
                p[:, k] = f
                total[hit] += p
                count[hit] += 1
        v = (at + total / count[:, None])[:, ::-1] * self.h + self.lo
        tris = []
        for k in range(3):
            i, j = [m for m in range(3) if m != k]
            a = np.argwhere(np.take(s, range(d.shape[k] - 1), k) != np.take(s, range(1, d.shape[k]), k))
            a = a[(a[:, i] > 0) & (a[:, j] > 0) & (a[:, i] < d.shape[i] - 1) & (a[:, j] < d.shape[j] - 1)]
            ei, ej = np.eye(3, dtype=int)[i], np.eye(3, dtype=int)[j]
            q = np.stack([idx[tuple((a - o).T)] for o in (ei + ej, ej, 0 * ei, ei)], 1)
            flip = s[tuple(a.T)] ^ (k == 1)
            q[flip] = q[flip][:, ::-1]
            tris += [q[:, [0, 1, 2]], q[:, [0, 2, 3]]]
        t = np.concatenate(tris)
        # Outward: the enclosed volume must be positive once wound for a left-handed engine (checked in main).
        return v, t


def normals(v, t):
    n = np.zeros_like(v)
    f = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
    for k in range(3):
        np.add.at(n, t[:, k], f)
    return n / (np.linalg.norm(n, axis=1)[:, None] + 1e-12)


def outward(v, t):
    vol = np.einsum("ij,ij->i", v[t[:, 0]], np.cross(v[t[:, 1]], v[t[:, 2]])).sum()
    return t if vol > 0 else t[:, ::-1]


def relax(v, t, rounds=4):
    from scipy.sparse import coo_matrix
    i, j = np.r_[t[:, 0], t[:, 1], t[:, 2]], np.r_[t[:, 1], t[:, 2], t[:, 0]]
    a = coo_matrix((np.ones(2 * len(i)), (np.r_[i, j], np.r_[j, i])), (len(v),) * 2).tocsr()
    a.data[:] = 1
    w = np.asarray(a.sum(1))
    for k in range(rounds):                         # Taubin: smooths without shrinking
        v = v + .5 * (a @ v / w - v)
        v = v - .52 * (a @ v / w - v)
    return v


def noise(p, seed):
    """Smooth value noise in 3D, about -1..1."""
    r = np.random.default_rng(seed).uniform(-1, 1, (32, 32, 32))
    return nd.map_coordinates(nd.gaussian_filter(r, .7, mode="wrap"), p.T % 31, order=1, mode="wrap") * 3.2


def warp(p, seed, much=.9):
    """Bends the pattern, so that no two folds run parallel and none repeats across the body."""
    return p + much * np.c_[noise(p * .45 + 3, seed), noise(p * .45 + 11, seed + 1), noise(p * .45 + 19, seed + 2)]


def creases(p, seed):
    """Folds: sharp-bottomed valleys between soft rolls, 0 in the valley and 1 on the roll."""
    return np.clip(np.abs(noise(p, seed)) * 1.9, 0, 1) ** .55


def smooth(a, b, x):
    x = np.clip((x - a) / (b - a), 0, 1)
    return x * x * (3 - 2 * x)


def trousers(who, body, outfit, h=.5, kind="jeans"):
    bv, bt, _ = body
    ov, ot, om = outfit
    legs = bt[bv[bt][..., 2].max(1) < 90]
    legs = legs[np.abs(bv[legs][..., 0]).max(1) < 30]
    shorts = ot[om == 1]
    top = ov[shorts][..., 2].max()
    top += 6                                         # a waistband under the shirt, so bending shows no gap
    g = Grid([-29, -20, 1], [29, 28, top + 2], h)
    x, y, z = g.axes()
    calf = g.solid(bv, legs)
    ankle = int(np.searchsorted(z, 13.5))
    calf[:ankle] = calf[ankle]                       # below the ankle the cloth hangs; it does not follow the foot
    d_leg = g.dist(calf)
    seat_ = g.solid(ov, shorts)
    waist = int(np.searchsorted(z, top - 10.5))
    seat_[waist:] = seat_[waist]
    under = ov[ot[om == 0]][..., 2].min() + 5        # from here up the shirt hangs over it
    d_short = g.dist(seat_) + 1.1 * smooth(under - 1, under + 4, z)[:, None, None]
    Z = z[:, None, None]
    # Cut: close at the thigh, straight below the knee, breaking over the shoe.
    wide = dict(jeans=1., slim=.25, chino=1.25, cargo=1.9)[kind]
    ease = .8 + .35 * (kind == "cargo") + 1.3 * wide * smooth(62, 12, Z) + .5 * min(wide, 1) * smooth(14, 6, Z)
    leg = nd.gaussian_filter(d_leg, 2.4) - ease
    seat = nd.gaussian_filter(d_short, 1.2) + 1.6 * smooth(82, 68, Z)
    k = 3.
    blend = np.clip(.5 + .5 * (leg - seat) / k, 0, 1)
    d = leg * (1 - blend) + seat * blend - k * blend * (1 - blend)
    if kind == "cargo":                              # a bellows pocket on the outside of each thigh, with a flap
        kz = bv[legs][..., 2].max() * .62 + 13
        ax_ = np.abs(x)[None, None, :]
        box = np.maximum(np.abs(Z - kz) - 9, np.abs(y[None, :, None] - 0) - 7.5) * smooth(4, 9, ax_) + 9 * smooth(9, 4, ax_)
        d = d - (.85 + .35 * smooth(kz + 3.2, kz + 3.8, Z)) * smooth(.5, -.5, box) * smooth(6, 9, ax_)
    d = np.maximum(np.maximum(d, 4.4 + 2.6 * smooth(0, 8, y)[None, :, None] - Z), Z - (top - .8))
    v, t = g.skin(d)
    t = outward(v, t)
    v = relax(v, t)
    n = normals(v, t)
    side = np.sign(v[:, 0]) * 7
    # Cloth gathers above the shoe, behind the knee and into the hip, and hangs flat between.
    knee = bv[legs][..., 2].max() * .62
    H = v[:, 2]
    stack = smooth(26, 9, H)
    bend = np.exp(-((H - knee) / 9) ** 2) * (.45 + .55 * smooth(3, -4, v[:, 1] - 2))
    hip = np.exp(-((H - 80) / 8) ** 2)
    hip = hip * smooth(under + 3, under - 3, H)
    q = warp(np.c_[v[:, 0] * .085 + side, v[:, 1] * .085, H * .21 + .09 * np.abs(v[:, 0]) + .07 * v[:, 1]], 40)
    f = creases(q, 3) - .6
    fine = creases(q * 1.9 + 7, 5) - .55
    loose = dict(jeans=1.25, slim=.85, chino=1.15, cargo=1.45)[kind]
    v = v + n * ((stack * .95 + bend * .75 + hip * .5 + .16) * loose * f + .3 * loose * (stack + bend + .5 * hip + .2) * fine)[:, None]
    dirt = np.clip(.85 + .6 * f * (stack + bend + hip + .3), .3, 1)
    # Worn pale on the thigh and knee; seams down the sides; a turned hem.
    fade = np.exp(-((H - knee - 12) / 17) ** 2) * smooth(0, 5, v[:, 1] - 2)
    hem = smooth(1.9, 1.5, H - 4.4 - 2.6 * smooth(0, 8, v[:, 1]))
    # Where the needle went: the side seams, and a patch pocket on each side of the seat.
    row = np.clip(((H - z[0]) / g.h).astype(int), 0, len(z) - 1)
    middle = nd.gaussian_filter1d(np.array([np.average(y, weights=(d[i] < 0).sum(1) + 1e-6) for i in range(len(z))]), 6)
    crotch = z[np.argmax((d[:, :, np.argmin(np.abs(x))] < 0).any(1))]
    pocket = np.c_[np.abs(v[:, 0]) - 8.6, H - (crotch + 13)]
    front = v[:, 1] > middle[row]                    # in front: measured from the fly, 200 apart so the shader can tell
    pocket[front] = np.c_[v[:, 0] + 200, H - (crotch + 13)][front]
    return v, t, np.full(len(t), CLOTH[kind]), np.c_[dirt * (1 - .25 * hem), fade, v[:, 1] - middle[row], pocket, .5 + .5 * front]


def top(who, body, outfit, kind="sweater", h=.62):
    bv, bt, _ = body
    ov, ot, om = outfit
    shirt = ot[om == 0]
    arms = bt[np.abs(bv[bt][..., 0]).min(1) > 14]
    arms = arms[bv[arms][..., 2].min(1) > 80]
    wrist = {}
    hi = ov[shirt][..., 2].max()
    lo = ov[shirt][..., 2].min()
    coat, hood, tee, jacket = kind == "coat", kind == "hoodie", kind == "tee", kind == "jacket"
    rolled, shirt_ = kind == "rolled", kind in ("flannel", "rolled")
    hem = lo - 16 if coat else lo + (6 if hood else 3.5 if shirt_ else 5 if jacket else 7.5)     # clear of the lap, or it clings when they sit
    g = Grid([-60, -24, hem - 3], [60, 34, hi + (9 if hood or coat or shirt_ or jacket else 2.5)], h)
    x, y, z = g.axes()
    Z, Y, X = np.meshgrid(z, y, x, indexing="ij", sparse=True)
    d_arm = nd.gaussian_filter(g.dist(g.solid(bv, arms)), 2.)
    d_shirt = nd.gaussian_filter(g.dist(g.solid(ov, shirt)), 1.3)
    # The sleeve ends a little past the wrist bone, two thirds of the way from the elbow to the fingertips.
    p = bv[arms].reshape(-1, 3)
    p = p[p[:, 0] > 0]
    tip = p[np.argmax(p[:, 0])]
    root = p[p[:, 0] < p[:, 0].min() + 1].mean(0)
    along = (tip - root) / np.linalg.norm(tip - root)
    reach = np.linalg.norm(tip - root)
    s = (np.abs(X) - root[0]) * along[0] + (Y - root[1]) * along[1] + (Z - root[2]) * along[2]
    end = 15. if tee else reach * .47 if rolled else reach - (16.5 if coat else 17.5)
    thick = dict(tee=.35, sweater=.45, hoodie=.8, coat=1.5, flannel=.75, rolled=.75, jacket=1.45)[kind]
    sleeve = np.maximum(d_arm - thick - (1.9 if tee else .55 + (0 if coat else .7) * smooth(end - 16, end - 7, s) * smooth(end - 2.5, end - 5.5, s)) - (.5 * smooth(end - 5.6, end - 5.2, s) if rolled else 0), s - end)
    k = 3.
    a, b = d_shirt - thick, sleeve
    if coat:                                        # carried on down over the hips, a little flared
        d_hip = nd.gaussian_filter(g.dist(g.solid(ov, ot)), 2.) - thick * smooth(lo + 16, lo + 9, Z) - 3.2 * smooth(lo + 15, hem, Z) + 1.2 * smooth(lo + 9, lo + 16, Z)
        a = np.minimum(a, np.maximum(d_hip, Z - (lo + 17)))
        row = nd.gaussian_filter(np.where(a[np.argmin(np.abs(z - (lo + 3)))] < 0, -1., 1.), 1.5)[None]
        a = np.where(Z < lo + 3, np.maximum(row * 2 - .6 * smooth(lo, hem, Z), hem - Z), a)
        a = nd.gaussian_filter(a, [3, 1, 1])
    m = np.clip(.5 + .5 * (a - b) / k, 0, 1)
    d = a * (1 - m) + b * m - k * m * (1 - m)
    collar = d_shirt[np.argmin(np.abs(z - (hi - 1.2)))][None]         # the neck opening, carried up
    if hood:                                        # lying folded on the shoulders, open at the throat
        roll = np.sqrt((np.abs(collar + .4) - 0) ** 2 + ((Z - hi + .2 + 1.2 * smooth(4, -7, Y)) * .5) ** 2) - (1.0 + 1.5 * smooth(5, -5, Y))
        d = np.minimum(np.maximum(d, Z - (hi - .4)), np.where(Y > 9.5, 9, roll))
    elif shirt_:                                    # a collar that stands and folds back over itself
        gap = -9 + 18 * (np.abs(X) < .5 + .5 * np.clip(hi + 2 - Z, 0, 6) * .35) * (Y > 3)
        stand = np.maximum(np.abs(collar - .2) - .38, np.maximum(Z - (hi + 2.1 - 1.2 * smooth(2, 9, Y)), hi - 3 - Z))
        drop = hi - 1.2 - 2.4 * smooth(3, 10, Y)    # the points hang lower in front
        leaf = np.maximum(np.abs(collar - 1.15 - .22 * np.clip(hi + 1.8 - Z, 0, 6)) - .4, np.maximum(Z - (hi + 2.2 - 1.2 * smooth(2, 9, Y)), drop - Z))
        d = np.minimum(np.maximum(d, Z - (hi - .4)), np.maximum(np.minimum(stand, leaf), gap))
    elif jacket:                                    # a ribbed band, standing open
        stand = np.maximum(np.abs(collar - .7) - .5, np.maximum(Z - (hi + 2. - 1.6 * smooth(2, 9, Y)), hi - 4 - Z))
        d = np.minimum(np.maximum(d, Z - (hi - .4)), stand)
    elif coat:                                      # a stand collar
        stand = np.maximum(np.abs(collar - .3) - .45, np.maximum(Z - (hi + 3.2 - 2.4 * smooth(3, 9, Y)), hi - 4 - Z))
        d = np.minimum(np.maximum(d, Z - (hi - .4)), stand)
    else:
        d = np.maximum(d, Z - (hi - .4))
    # A shirt is cut higher at the sides than in front.
    d = np.maximum(d, hem + (3.2 * smooth(7, 17, np.abs(X)) * smooth(26, 19, np.abs(X)) if shirt_ else 0) - Z)
    lo = hem
    span = lambda z_: 3.4 + 3.6 * smooth(hi - 2, lo + 6, z_)         # how far the open front has fallen apart, each side
    if jacket:
        d = d + 1.05 * smooth(.35, -.35, np.abs(X) - span(Z)) * (Y > 2)
    if shirt_:                                      # the placket, and a pocket on the chest
        d = d - .16 * smooth(1.75, 1.45, np.abs(X)) * (Y > 2) * (Z < hi - 1) - .14 * smooth(.2, -.2, np.maximum(np.abs(X - 8.4) - 5, np.abs(Z - hi + 23) - 5.6)) * (Y > 2)
    if hood:                                        # the pouch
        slope = 11.5 - 5 * smooth(lo + 11, lo + 21, Z)
        d = d - .55 * smooth(.3, -.3, np.maximum(np.abs(X) - slope, np.abs(Z - lo - 13.5) - 8)) * (Y > 2)
    front = np.sign(Y - 2) > 0
    if coat:                                        # the front edge laps over
        d = d - .28 * smooth(1.2, .8, X - 1) * smooth(-9, -8.6, X - 1 + 6) * front * (Z < hi - 1)
    v, t = g.skin(d)
    t = outward(v, t)
    v = relax(v, t)
    n = normals(v, t)
    s = (np.abs(v[:, 0]) - root[0]) * along[0] + (v[:, 1] - root[1]) * along[1] + (v[:, 2] - root[2]) * along[2]
    arm = smooth(16, 24, np.abs(v[:, 0]))
    elbow = np.exp(-((s - end * .42) / 8) ** 2) * arm
    gather = smooth(end - 17, end - 6, s) * smooth(end - 2.2, end - 5, s) * arm
    waist = smooth(lo + 22, lo + 6, v[:, 2]) * (1 - arm)
    pit = np.exp(-((np.abs(v[:, 0]) - 17) / 6) ** 2) * smooth(hi - 40, hi - 18, v[:, 2])
    q = np.where(arm[:, None] > .5, np.c_[s * .24, v[:, 1] * .08, v[:, 2] * .06 + np.sign(v[:, 0]) * 7],
                 np.c_[v[:, 0] * .09 + 5, v[:, 1] * .09, v[:, 2] * .13 + .04 * v[:, 0]])
    q = warp(q, 60)
    f = creases(q, 11) - .55
    loose = dict(tee=.9, sweater=1., hoodie=1.25, coat=1.1, flannel=1.35, rolled=1.35, jacket=1.35)[kind]
    fine = creases(q * 2.1 + 5, 13) - .55
    v = v + n * (loose * ((elbow * .8 + gather * .85 + waist * .6 + pit * .55 + .16) * f + .2 * (elbow + gather + waist + pit + .3) * fine))[:, None]
    # Ribbed bands at the cuff, the hem and the neck.
    bare = tee or coat or shirt_
    rib = np.maximum.reduce([0 * s if bare else smooth(end - 5.2, end - 4.8, s) * arm, 0 * s if bare else smooth(lo + 5.4, lo + 5, v[:, 2]) * (1 - arm),
                             0 * s if hood or coat or shirt_ else smooth(hi - 2.2, hi - 1.8, v[:, 2])])
    # Where each point sits on the cloth as it lay on the table: round the body from the front, or round the sleeve from
    # the top, and down from the neck. Patterns are woven in these, so a stripe follows the sleeve.
    w = np.c_[np.abs(v[:, 0]) - root[0], v[:, 1] - root[1], v[:, 2] - root[2]]
    off = w - s[:, None] * along
    sleeve_ = (s > 3.5) & (np.abs(v[:, 0]) > root[0] + 3.5) & (np.linalg.norm(off, axis=1) < 13)
    chest = v[~sleeve_ & (v[:, 2] > lo + 8) & (v[:, 2] < hi - 22)]
    yc = np.median(chest[:, 1])
    ra, rb = np.percentile(np.abs(chest[:, 0]), 97), np.percentile(np.abs(chest[:, 1] - yc), 97)
    u_ = np.linspace(0, np.pi, 400)
    arc = np.r_[0, np.cumsum(np.hypot(ra * np.diff(np.sin(u_)), rb * np.diff(np.cos(u_))))]
    round_ = np.interp(np.arctan2(np.abs(v[:, 0]) / ra, (v[:, 1] - yc) / rb), u_, arc)
    up = np.array([0, 0, 1.]) - along * along[2]
    up /= np.linalg.norm(up)
    round_ = np.where(sleeve_, np.abs(np.arctan2(off @ np.cross(along, up), off @ up)) * 6.5, round_)
    down = np.where(sleeve_, s + 12, hi - v[:, 2])
    part = np.where(sleeve_, 0, np.where(v[:, 1] > yc, 1., .5))
    open_ = np.where((part == 1) & jacket, np.abs(v[:, 0]) - span(v[:, 2]), 99.)
    return v, t, np.full(len(t), CLOTH[kind]), np.c_[np.clip(.88 + .5 * f * (elbow + gather + waist + pit + .25), .35, 1), rib, open_, round_, down, part]


def tube(path, r, sides=8):
    path = np.asarray(path)
    d = np.gradient(path, axis=0)
    d /= np.linalg.norm(d, axis=1)[:, None]
    a = np.cross(d, [0, 0, 1.])
    a /= np.linalg.norm(a, axis=1)[:, None] + 1e-9
    b = np.cross(d, a)
    w = np.linspace(0, 2 * np.pi, sides, endpoint=False)
    v = (path[:, None] + r * (np.cos(w)[None, :, None] * a[:, None] * 1.5 + np.sin(w)[None, :, None] * b[:, None])).reshape(-1, 3)
    i, j = np.meshgrid(np.arange(len(path) - 1), np.arange(sides), indexing="ij")
    p, q = (i * sides + j).ravel(), (i * sides + (j + 1) % sides).ravel()
    t = np.r_[np.c_[p, q, q + sides], np.c_[p, q + sides, p + sides]]
    return v, outward(v - v.mean(0), t)


def shoe(who, body, sign, h=.24):
    bv, bt, _ = body
    c = bv[bt].mean(1)
    foot = bt[(c[:, 2] < 32) & (np.sign(c[:, 0]) == sign)]
    p = bv[foot].reshape(-1, 3)
    low = p[p[:, 2] < 7]
    heel = low[low[:, 1] < low[:, 1].min() + 5].mean(0)
    toe = low[low[:, 1] > low[:, 1].max() - 5].mean(0)
    ax = np.array([*(toe - heel)[:2], 0])
    ax /= np.linalg.norm(ax)
    lat = np.array([ax[1], -ax[0], 0])
    org = np.array([heel[0], heel[1], 0])
    R = np.stack([lat, ax, [0, 0, 1.]])             # into shoe space: x across, y heel to toe, z up
    fv = (bv - org) @ R.T
    fp = (low - org) @ R.T
    y0, y1 = fp[:, 1].min(), fp[:, 1].max()
    L = y1 - y0
    g = Grid([fp[:, 0].min() - 4, y0 - 4, -4], [fp[:, 0].max() + 4, y1 + 5, 27], h)
    x, y, z = g.axes()
    Z, Y, X = np.meshgrid(z, y, x, indexing="ij", sparse=True)
    flesh = g.solid(fv, foot)
    d = g.dist(flesh)
    parts = []
    # Upper: toes closed into one toe box, a rounded front with room in it, a padded collar.
    r = 2.6
    closed = -g.dist(d > r) - r if False else (nd.distance_transform_edt(d <= r) * -g.h + r)
    closed = np.where(d <= r, closed, d)
    up = nd.gaussian_filter(closed, 3.) - .55
    f = (y - y0) / L
    box = np.interp(f, [0, .55, .8, .97, 1.1], [0, 0, .25, .55, .3])[None, :, None]
    up = up - box * smooth(5.5, 1.5, Z)
    lip = np.interp(f, [-.1, .05, .2, .36, .5, .62], [9.2, 9.0, 7.2, 7.6, 10.2, 11.5])[None, :, None]   # the line of the collar
    pad = .35 * np.exp(-((Z - lip + .7) / .8) ** 2) * (f < .5)[None, :, None]
    shell = np.maximum(up - pad, Z - lip)
    shell = np.maximum(nd.gaussian_filter(shell, .8), -.3 - Z)
    v, t = g.skin(shell)
    t = outward(v, t)
    v = relax(v, t, 3)
    fr = (v[:, 1] - y0) / L
    mid = np.interp(v[:, 1], y, nd.gaussian_filter1d(np.array([np.average(x, weights=(up[:, j, :] < 0).any(0) + 1e-6) for j in range(len(y))]), 4))
    a = v[:, 0] - mid
    half = np.interp(fr, [.34, .48, .72], [2.6, 2.1, 1.5])
    n = normals(v, t)
    tongue = smooth(half + .1, half - .1, np.abs(a)) * smooth(.36, .38, fr) * smooth(.75, .73, fr) * smooth(.2, .45, n[:, 2])
    stitch = np.exp(-((np.abs(a) - half - .55) / .09) ** 2) * smooth(.36, .38, fr) * smooth(.77, .75, fr) * smooth(.1, .3, n[:, 2])
    seam = np.exp(-((fr - .28 - .012 * v[:, 2]) / .004) ** 2) + np.exp(-((fr - .77 - .06 * np.abs(a / 4) ** 2) / .004) ** 2)
    v = v - n * (.16 * tongue + .05 * np.clip(stitch + seam, 0, 1))[:, None]
    dark = 1 - .45 * tongue - .3 * np.clip(stitch + seam, 0, 1)
    parts.append((v, t, np.full(len(t), CANVAS), np.c_[dark, 0 * dark]))
    # Sole: the outline of the upper just above the floor, wrapped in a band of rubber with a toe bumper.
    plan = np.min(up[(z > .2) & (z < 2.2)], 0)
    plan = nd.gaussian_filter(np.where(plan < 0, -nd.distance_transform_edt(plan < 0), nd.distance_transform_edt(plan >= 0)) * g.h, 4)
    rise = np.interp(f, [0, .3, .7, .88, 1.08], [1.0, .75, .6, 1.1, 1.7])
    under = np.interp(f, [-.1, .02, .1, .7, 1.1], [-1.4, -1.75, -1.8, -1.75, -.7])
    wall = plan[None] - .42 + .1 * smooth(.6, -2.2, Z)
    sole = np.maximum(np.maximum(wall, Z - rise[None, :, None]), under[None, :, None] - Z)
    groove = .09 * np.exp(-((Z + .5) / .13) ** 2) + .07 * (np.sin(Y * 9) > .2) * (Z < -1.05) * (wall > -.5)
    v, t = g.skin(nd.gaussian_filter(sole, .9) + groove)
    t = outward(v, t)
    v = relax(v, t, 2)
    scuff = noise(v * .9, 21) * .5 + .5
    dark = np.clip(1 - .35 * smooth(-.6, -1.7, v[:, 2]) - .18 * scuff - .3 * np.exp(-((v[:, 2] + .5) / .12) ** 2), .2, 1)
    parts.append((v, t, np.full(len(t), RUBBER), np.c_[dark, smooth(.6, .85, -normals(v, t)[:, 2])]))
    # Laces: crossed over the tongue, resting on the leather, tied in a bow.
    def on(px, py, lift=.12):
        j, i = np.clip(((np.array([py, px]) - [y[0], x[0]]) / g.h).astype(int), 0, [len(y) - 1, len(x) - 1])
        col = np.where(shell[:, j, i] < 0)[0]
        return np.array([px, py, (z[col[-1]] if len(col) else 5) + lift])
    centre = lambda fy: np.interp(y0 + fy * L, y, nd.gaussian_filter1d(np.array([np.average(x, weights=(up[:, j, :] < 0).any(0) + 1e-6) for j in range(len(y))]), 4))
    rows = np.linspace(.70, .43, 6)
    runs = []
    for a_, b_ in zip(rows[:-1], rows[1:]):
        for s_ in (-1, 1):
            w = np.linspace(0, 1, 14)
            fy = a_ + (b_ - a_) * w
            across = s_ * np.interp(fy, [.34, .48, .72], [2.7, 2.2, 1.6]) * (1 - 2 * w)
            runs.append([on(centre(e) + c_, y0 + e * L, .14 + .16 * np.exp(-((u - .5) / .1) ** 2) * (s_ > 0)) for e, c_, u in zip(fy, across, w)])
    knot = on(centre(.42), y0 + .42 * L, .3)
    for s_ in (-1, 1):
        w = np.linspace(0, 1, 20)
        loop = np.c_[s_ * (2.9 * np.sin(np.pi * w)), -.4 + 1.5 * np.sin(2 * np.pi * w) * .6 + 1.1 * w * (1 - w) * 4, 0 * w] + knot[:3] * [1, 1, 0]
        runs.append([on(q[0], q[1], .22 + .25 * np.sin(np.pi * u)) for q, u in zip(loop, w)])
        tail = np.c_[s_ * 2.3 * w, 2.6 * w ** 1.2, 0 * w] + knot * [1, 1, 0]
        runs.append([on(q[0], q[1], .2) for q in tail])
    for run in runs:
        q = nd.gaussian_filter1d(np.array(run), 1.1, axis=0, mode="nearest")
        lv, lt = tube(q, .13)
        parts.append((lv, lt, np.full(len(lt), LACE), np.c_[np.ones(len(lv)), np.zeros(len(lv))]))
    # Sock: the ankle, up under the trouser leg.
    sock = np.maximum(np.maximum(nd.gaussian_filter(d, 1.2) - .32, Z - 24), 5 - Z)
    v, t = g.skin(sock)
    t = outward(v, t)
    v = relax(v, t, 2)
    parts.append((v, t, np.full(len(t), SOCK), np.c_[np.ones(len(v)), np.zeros(len(v))]))
    return [(v @ R + org, t, m, c) for v, t, m, c in parts]


def join(parts):
    V, T, M, C, n = [], [], [], [], 0
    for v, t, m, c in parts:
        if c.shape[1] < 6:
            c = np.c_[c, np.full((len(c), 6 - c.shape[1]), 99.)]
        V.append(v); T.append(t + n); M.append(m); C.append(c); n += len(v)
    return np.concatenate(V), np.concatenate(T), np.concatenate(M), np.concatenate(C)


def make(who, wear, cut="", legs="", second=""):
    body, outfit = load(who, "body"), load(who, "outfit")
    lite = cut == "lite"
    parts = [trousers(who, body, outfit, .7 if lite else .5, legs or "jeans")]
    for sign in 1, -1:
        parts += shoe(who, body, sign, .36 if lite else .24)
    parts.append(top(who, body, outfit, wear, .75 if lite else .62))
    v, t, m, c = join(parts)
    N = np.concatenate([normals(p[0], p[1]) for p in parts])
    for tag, a, ty in ("v", v, "f8"), ("n", N, "f8"), ("c", c, "f8"), ("t", t, "i4"), ("m", m, "i4"):
        a.astype(ty).tofile(OUT / f"{who}_wear{second}_{tag}.bin")
    print(who, wear, len(v), "vertices", len(t), "triangles")
    return v, t, m


def picture(made):
    """A quick look before the slow part: every triangle splatted as points into a depth buffer."""
    tone = np.array([[70, 90, 140], [200, 160, 60], [60, 90, 70], [230, 228, 220], [250, 250, 250], [180, 180, 185], [210, 210, 200], [120, 60, 60], [70, 70, 90], [150, 60, 50], [60, 80, 60], [170, 140, 90], [90, 95, 70]])
    sheets = []
    W, H = 620, 760
    bary = np.array([[a, b, 1 - a - b] for a in np.linspace(.05, .9, 5) for b in np.linspace(.05, .9, 5) if a + b < 1])
    for v, t, m in made:
        n = normals(v, t)
        for az, foot in ((25, 0), (115, 0), (205, 0), (-60, 1)):
            a, e = np.radians(az), np.radians(28 * foot)
            R = np.array([[1, 0, 0], [0, np.cos(e), np.sin(e)], [0, -np.sin(e), np.cos(e)]]) @ np.array(
                [[np.cos(a), np.sin(a), 0], [-np.sin(a), np.cos(a), 0], [0, 0, 1]])
            c = v[t].mean(1)
            keep = (c[:, 2] < 24) & (c[:, 0] > 0) if foot else np.ones(len(t), bool)
            q = np.einsum("kb,nbj->nkj", bary, v[t[keep]]).reshape(-1, 3) @ R.T
            w = np.einsum("kb,nbj->nkj", bary, n[t[keep]]).reshape(-1, 3) @ R.T
            col = np.repeat(tone[m[keep]], len(bary), 0) * (np.clip(w @ [-.5, .6, .62], 0, 1) * .85 + .2)[:, None]
            lo, hi = q.min(0), q.max(0)
            k = min((W - 20) / (hi[0] - lo[0]), (H - 20) / (hi[2] - lo[2]))
            x, y = ((q[:, 0] - lo[0]) * k + 10).astype(int), (H - 10 - (q[:, 2] - lo[2]) * k).astype(int)
            o = np.argsort(q[:, 1], kind="stable")
            img = np.full((H, W, 3), 60, np.uint8)
            img[y[o], x[o]] = np.clip(col[o], 0, 255)[:, ::-1]
            sheets.append(img)
    cv2.imwrite(str(OUT / "wear.png"), np.vstack([np.hstack(sheets[i:i + 4]) for i in range(0, len(sheets), 4)]))


if __name__ == "__main__":
    from concurrent.futures import ProcessPoolExecutor
    jobs = [a.split(":") for a in sys.argv[1:]] or [["Celeste", "sweater"], ["Mateo", "tee"]]
    with ProcessPoolExecutor(8) as pool:
        made = list(pool.map(make, *zip(*[(j + [""] * 4)[:5] for j in jobs])))
    picture(made)
