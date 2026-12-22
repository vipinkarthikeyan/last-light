"""The two dog scans -> Saved/DogRig/v2/<Name>.glb, a smooth skinned body for real fur (Tools/import_dog_rig.py brings it in).

Differences from rig_dogs.py, which made the first pair: four spine bones, shoulder blades, two neck bones and toes, so
recorded motion fits (Tools/dog_motion.py); and the sculpted locks are ironed out, because strands replace them.
Written in the game's axes: X ahead, Y right, Z up, centimetres.
"""
import json
import struct
import sys
from pathlib import Path
import cv2
import numpy as np
from scipy import sparse
from scipy.sparse.linalg import cg

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "Saved" / "DogRig" / "v2"
SCALE = {"Shepherd": .935, "Husky": 1.045}


def ramp(v, lo, hi):
    t = np.clip((v - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def source(name):
    data = (ROOT / "Saved" / {"Shepherd": "german-shepherd.glb", "Husky": "husky-dog.glb"}[name]).read_bytes()
    n = struct.unpack_from("<I", data, 12)[0]
    g = json.loads(data[20:20 + n])

    def block(i):
        v = g["bufferViews"][i]
        o = 28 + n + v.get("byteOffset", 0)
        return data[o:o + v["byteLength"]]
    raw = np.frombuffer(block(3), "<f4").reshape(-1, 8)
    tri = np.frombuffer(block(4), "<u4").reshape(-1, 3).astype(np.int64)
    pts, weld = np.unique(raw[:, [2, 0, 1]] * 100, axis=0, return_inverse=True)
    return pts.astype(float), weld.reshape(-1), tri, raw[:, 6:8].astype(float), cv2.imread(str(ROOT / f"Saved/DogRig/T_{name}_Color.jpg"))[..., ::-1]


def build(name):
    shep = name == "Shepherd"
    p, weld, tri, uv, tex = source(name)
    a = np.deg2rad(-49 if shep else 30)
    p[:, :2] = (p[:, :2] - ([-12, -7] if shep else [-9, 0])) @ [[np.cos(a), -np.sin(a)], [np.sin(a), np.cos(a)]]
    x, y, z = p.copy().T
    face_tri = weld[tri]
    # ---- the same landmarks as the first rig; legs in the game's order: fore left, fore right, hind left, hind right
    if shep:
        neck, skull, mouth, turn = (29, 1, 56), (48, 13, 75), (61, 28, 70), -44
        throat, face = ramp(z + .65 * (x - 38), 48, 77), ramp(z + .45 * (x - 42), 61, 78)
        tail = [(-39, 3, 56), (-49, 4, 39), (-57, 4, 23)]
        brush = ramp(-x - .21 * np.maximum(0, 48 - z), 38, 45) * ramp(z, 65, 51)
        legs = [[(29, 9, 49), (26, 9, 31), (28, 8, 10), (30, 9, 4)], [(32, -7, 49), (30, -7, 31), (33, -6, 10), (35, -6, 4)],
                [(-32, 10, 53), (-28, 11, 32), (-40, 12, 16), (-38, 15, 4)], [(-30, -11, 53), (-26, -13, 32), (-39, -13, 16), (-36, -16, 4)]]
        ear_base, ears = 88, 50
        spine = [(-31, 0, 57), (-17, 0, 60), (-2, 0, 60), (13, 0, 59), (26, 0, 58)]
        blade = (21, 6, 62)
    else:
        neck, skull, mouth, turn = (25, -1, 48), (39, -7, 61), (52, -14, 56), 29
        throat, face = ramp(z + .65 * (x - 30), 41, 62), ramp(z + .45 * (x - 34), 48, 65)
        tail = [(-26, 0, 49), (-34, 1, 60), (-25, 4, 68)]
        brush = ramp(np.maximum(-x, z - 26), 27, 34) * ramp(z, 38, 47) * ramp(x, -8, -16)
        legs = [[(27, 7, 42), (24, 6, 29), (25, 7, 9), (27, 7, 4)], [(26, -9, 42), (23, -10, 29), (23, -10, 9), (25, -11, 4)],
                [(-23, 8, 44), (-20, 10, 29), (-28, 9, 14), (-27, 11, 4)], [(-21, -9, 44), (-18, -11, 29), (-26, -11, 14), (-25, -13, 4)]]
        ear_base, ears = 69, 42
        spine = [(-23, 0, 48), (-11, 0, 50), (0, 0, 50), (11, 0, 49), (21, 0, 48)]
        blade = (17, 6, 52)
    # ---- take the sideways glance out of the scan
    c0 = np.array(skull[:2], float)

    def straighten(q, amount):
        t = np.deg2rad(turn * amount)
        u, v = (q - c0).T
        return np.column_stack((u * np.cos(t) - v * np.sin(t) + c0[0], u * np.sin(t) + v * np.cos(t) + c0[1] * (1 - amount)))
    p[:, :2] = straighten(p[:, :2], throat)
    mouth = (*straighten(np.array([mouth[:2]], float), np.ones(1))[0], mouth[2])
    skull = (skull[0], 0, skull[2])
    x1, y1 = p[:, 0].copy(), p[:, 1].copy()
    # ---- iron out the locks: everywhere that will carry fur, but not muzzle, eyes, ears, paws or harness
    px = np.zeros((len(p), 3))
    h, w = tex.shape[:2]
    px[weld] = tex[np.clip((uv[:, 1] * h).astype(int), 0, h - 1), np.clip((uv[:, 0] * w).astype(int), 0, w - 1)] / 255.
    head = throat * face
    strap = np.zeros(len(p))
    if not shep:
        red = (px[:, 0] > .22) & (px[:, 0] > 1.9 * px[:, 1]) & (px[:, 0] > 1.7 * px[:, 2])
        strap = (red & (z < 58) & (x > -14) & (z > 14)).astype(float)
    paw = ramp(z, 9, 5)
    e = np.vstack((face_tri[:, :2], face_tri[:, 1:], face_tri[:, [2, 0]]))
    A = sparse.coo_matrix((np.ones(2 * len(e)), (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), (len(p), len(p))).tocsr()
    A.data[:] = 1
    A = sparse.diags(1 / np.maximum(1, np.asarray(A.sum(1)).ravel())) @ A
    for _ in range(12):
        strap = np.maximum(strap, .97 * (A @ strap)) if strap.any() else strap
    muzzle = head * ramp(x1, *((52, 57) if shep else (43, 48)))
    ear = head * ramp(z, ear_base - 4, ear_base + 2)
    free = (1 - np.maximum.reduce([muzzle, ear, paw, np.clip(strap * 1.6, 0, 1)])) * (1 - .8 * head * ramp(x1, skull[0] - 3, skull[0] + 5))
    for _ in range(6):
        free = np.minimum(free, A @ free)
    # Every point settles toward its neighbours, held to where it was by a spring: slack on the coat, rigid on the face.
    reach = free * (2.4 + 4.5 * brush * (1 - throat) + 2.2 * throat)      # centimetres of detail to lose
    edge = np.linalg.norm(p[e[:, 0]] - p[e[:, 1]], axis=1).mean()
    G = sparse.coo_matrix((np.ones(2 * len(e)), (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), (len(p), len(p))).tocsr()
    G.data[:] = 1
    L = sparse.diags(np.asarray(G.sum(1)).ravel()) - G
    go, stay = np.flatnonzero(free > .02), np.flatnonzero(free <= .02)       # solve only for what may move
    hold = 6 / (reach[go] / edge) ** 2
    K = (L[go][:, go] + sparse.diags(hold)).tocsr()
    pre, pull = sparse.diags(1 / K.diagonal()), L[go][:, stay]
    p[go] = np.column_stack([cg(K, hold * p[go, k] - pull @ p[stay, k], x0=p[go, k], M=pre, rtol=1e-7, maxiter=1500)[0] for k in range(3)])
    # ---- weights
    bones, W = [], []

    def joint(label, parent, at, influence):
        bones.append((label, parent, np.array(at, float)))
        W.append(np.clip(influence, 0, 1))
    trunk = (1 - throat) * (1 - brush)
    legw = []
    for i, (hip, knee, hock, foot) in enumerate(legs):
        side = -1 if i % 2 else 1                          # still the scan's own handedness here
        extent = ramp(x * (1 if i < 2 else -1), 8, 20)
        weight = trunk * extent * ramp(z, hip[2] + 4, knee[2] - 5) * ramp(y * side, -1, 5)
        legw.append(weight)
    body = trunk - np.minimum(trunk, sum(legw))
    xs = [s[0] for s in spine]
    chain = [np.ones(len(x))] + [ramp(x, (xs[k - 1] + xs[k]) / 2 - 5, (xs[k - 1] + xs[k]) / 2 + 5) for k in range(1, 5)] + [np.zeros(len(x))]
    part = [np.clip(chain[k] - chain[k + 1], 0, 1) for k in range(5)]
    slab = [body * ramp(np.abs(x - blade[0] - .25 * (blade[2] - z)), 13, 4) * ramp(z, blade[2] - 26, blade[2] - 10) * ramp(y * s, 2, 7) * .75 for s in (1, -1)]
    rest = body - slab[0] - slab[1]
    for k, n in enumerate(("Hips", "Spine0", "Spine1", "Spine2", "Chest")):
        joint(n, bones[-1][0] if k else None, spine[k], rest * part[k])
    mid = tuple((np.array(neck) * .5 + np.array(skull) * .5))
    gone = throat * (1 - face)
    up = ramp((x1 - neck[0]) * (skull[0] - neck[0]) + (z - neck[2]) * (skull[2] - neck[2]), .25 * ((skull[0] - neck[0]) ** 2 + (skull[2] - neck[2]) ** 2),
              .75 * ((skull[0] - neck[0]) ** 2 + (skull[2] - neck[2]) ** 2))
    joint("Neck", "Chest", (neck[0], 0, neck[2]), gone * (1 - up))
    joint("Neck1", "Neck", (mid[0], 0, mid[2]), gone * up)
    earw = head * ramp(z, ear_base, ear_base + 6)
    jaw = head * ramp(x1, 54, 61) * ramp(z, 71, 66) if shep else np.zeros(len(x))
    joint("Skull", "Neck1", skull, head - earw - np.minimum(jaw, head - earw))
    for i, s in enumerate((1, -1)):
        joint(f"Ear{i}", "Skull", (ears, s * (8 if shep else 6), ear_base), earw * (s * y1 >= 0))
    if shep:
        joint("Jaw", "Skull", (54, 1, 70), np.minimum(jaw, head - earw))
    joint("Mouth", "Skull", mouth, np.zeros(len(x)))
    d = (56 - z) if shep else (z - 49) + .6 * np.maximum(0, x + 33)
    m, t = (ramp(d, 9, 24), ramp(d, 26, 40)) if shep else (ramp(d, 6, 15), ramp(d, 18, 26))
    back = brush * (1 - throat)
    joint("Tail0", "Hips", tail[0], back * (1 - m))
    joint("Tail1", "Tail0", tail[1], back * (m - t))
    joint("Tail2", "Tail1", tail[2], back * t)
    for i, s in enumerate((1, -1)):
        joint(f"Blade{i}", "Chest", (blade[0], s * blade[1], blade[2]), slab[i])
    for i, (hip, knee, hock, foot) in enumerate(legs):
        lower, ankle = ramp(z, knee[2] + 6, knee[2] - 6), ramp(z, hock[2] + 4, hock[2] - 4)
        sole = ramp(z, foot[2] + 2, foot[2] - 2)
        toe = sole * ramp(x, foot[0] + 1, foot[0] + 5)
        joint(f"Upper{i}", f"Blade{i}" if i < 2 else "Hips", hip, legw[i] * (1 - lower))
        joint(f"Knee{i}", f"Upper{i}", knee, legw[i] * (lower - ankle))
        joint(f"Hock{i}", f"Knee{i}", hock, legw[i] * ankle * (1 - sole))
        joint(f"Paw{i}", f"Hock{i}", foot, legw[i] * ankle * (sole - toe))
        joint(f"Toe{i}", f"Paw{i}", (foot[0] + 3, foot[1], foot[2] - 2), legw[i] * ankle * toe)
    W = np.array(W).T
    keep = (1 - free)[:, None]
    for _ in range(14):                                    # soft joints
        W = A @ W * .5 + W * .5
    W /= W.sum(1, keepdims=True)
    # ---- into the game's axes: mirror Y, which also turns the triangles over
    s = SCALE[name]
    p = p * [s, -s, s]
    at = {n: b * [s, -s, s] for n, _, b in bones}
    P, F = p[weld], tri[:, ::-1]
    N = np.cross(p[face_tri[:, 1]] - p[face_tri[:, 0]], p[face_tri[:, 2]] - p[face_tri[:, 0]]) * -1
    vn = np.zeros_like(p)
    for k in range(3):
        np.add.at(vn, face_tri[:, k], N)
    vn /= np.linalg.norm(vn, axis=1, keepdims=True) + 1e-12
    np.savez(OUT / f"{name}.npz", p=p, n=vn, weld=weld, tri=tri, uv=uv, free=free, head=head, muzzle=muzzle, ear=ear, paw=paw, brush=back, throat=throat,
             strap=strap, color=px, names=[b[0] for b in bones], at=np.array([at[b[0]] for b in bones]), W=W.astype("f4"), rest_x=x, rest_z=z)
    write(OUT / f"{name}.glb", name, P, vn[weld], uv, F, W[weld], bones, at)
    print(name, len(P), "vertices", len(F), "triangles", len(bones), "bones; smoothed by up to",
          round(float(np.linalg.norm(p / [s, -s, s] - np.column_stack((x1, y1, z)), axis=1).max()), 1), "cm")
    return p, face_tri, px


def write(path, name, P, N, uv, F, W, bones, at):
    """A plain skinned glTF. Unreal reads glTF (x, y, z) in metres as (x, z, y) in centimetres."""
    g3 = lambda v: (np.asarray(v)[:, [0, 2, 1]]).astype("<f4")
    top = np.argsort(-W, axis=1)[:, :4]
    wt = np.take_along_axis(W, top, 1)
    wt = (wt / wt.sum(1, keepdims=True)).astype("<f4")
    index = {b[0]: i for i, b in enumerate(bones)}
    inv = np.tile(np.eye(4, dtype="<f4"), (len(bones), 1, 1))
    inv[:, 3, :3] = -g3([at[b[0]] for b in bones]) / 100
    arrays = [(g3(P) / 100, 5126, "VEC3", 34962), (g3(N), 5126, "VEC3", 34962), (uv.astype("<f4"), 5126, "VEC2", 34962),
              (top.astype("<u2"), 5123, "VEC4", 34962), (wt, 5126, "VEC4", 34962), (F.astype("<u4").reshape(-1, 1), 5125, "SCALAR", 34963), (inv.reshape(-1, 16), 5126, "MAT4", None)]
    blob, views, acc = b"", [], []
    for a, ty, kind, target in arrays:
        raw = a.tobytes()
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(raw), **({"target": target} if target else {})})
        acc.append({"bufferView": len(views) - 1, "componentType": ty, "count": len(a), "type": kind})
        if len(acc) == 1:
            acc[0].update(min=a.min(0).tolist(), max=a.max(0).tolist())
        blob += raw + b"\0" * (-len(raw) % 4)
    nodes = []
    for n, par, _ in bones:
        q = at[n] - (at[par] if par else 0)
        kids = [index[b[0]] for b in bones if b[1] == n]
        nodes.append({"name": n, "translation": (q[[0, 2, 1]] / 100).tolist(), **({"children": kids} if kids else {})})
    nodes.append({"name": f"SK_{name}Dog", "mesh": 0, "skin": 0})
    doc = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0, len(bones)]}], "nodes": nodes,
           "meshes": [{"name": f"SK_{name}Dog", "primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2, "JOINTS_0": 3, "WEIGHTS_0": 4}, "indices": 5, "material": 0}]}],
           "materials": [{"name": "Coat"}], "skins": [{"inverseBindMatrices": 6, "skeleton": 0, "joints": list(range(len(bones)))}],
           "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": acc}
    j = json.dumps(doc).encode()
    j += b" " * (-len(j) % 4)
    path.write_bytes(struct.pack("<3I", 0x46546C67, 2, 28 + len(j) + len(blob)) + struct.pack("<2I", len(j), 0x4E4F534A) + j + struct.pack("<2I", len(blob), 0x004E4942) + blob)


def picture(name, p, f, col):
    d = np.load(OUT / f"{name}.npz")
    P = p[f]
    n = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]) * -1
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-9
    C = P.mean(1)
    c = col[f].mean(1)
    pal = np.random.default_rng(4).uniform(.2, 1, (len(d["names"]), 3))
    wc = (d["W"] @ pal)[f].mean(1)
    out = []
    for tint in (np.full_like(c, .62), wc):
        S, W_, H = 8, 1100, 900
        im = np.full((H, W_, 3), .25)
        o = np.argsort(C[:, 1])
        o = o[n[o, 1] > 0]
        X, Y = (W_ / 2 + 0 + C[o, 0] * S).astype(int), (H - 30 - C[o, 2] * S).astype(int)
        L = np.clip(n[o] @ (np.array([.4, .75, .55]) / 1.01), .06, 1)[:, None]
        ok = (X > 0) & (X < W_ - 1) & (Y > 0) & (Y < H - 1)
        for dx in (0, 1):
            for dy in (0, 1):
                im[Y[ok] + dy, X[ok] + dx] = (tint[o] * L)[ok]
        out.append((im * 255).astype(np.uint8)[..., ::-1])
    cv2.imwrite(str(OUT / f"rig_{name}.png"), np.hstack(out))


if __name__ == "__main__":
    for who in sys.argv[1:] or ("Shepherd", "Husky"):
        picture(who, *build(who))
