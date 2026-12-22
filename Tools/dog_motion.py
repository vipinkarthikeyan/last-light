"""Recorded dog -> Content/Data/DogStrides.bin, the strides the game blends by speed (DogModel.cpp).

Every stride is resampled to N phases, starts with the left hind paw at its furthest forward, closes on itself, and
is stored relative to one standing pose, in lengths of the hind leg, so it can be put on a dog of any size:
  turns  how far each part has rotated from the standing pose, in the frame of the dog's heading
  hips   where the hips are, less the steady travel
  paws   where each paw is, less the same travel, and which way each knee points
The recording is by Lei Han et al., CC BY 4.0, doi 10.6084/m9.figshare.24968946.
"""
import struct
import sys
import numpy as np
from scipy.spatial.transform import Rotation as R, Slerp
from dog_mocap import CACHE, load
from dog_strides import strides, smooth

OUT = CACHE.parents[2] / "Content" / "Data"
N = 48
PARTS = ["b_Hips", "b_Spine", "b_Spine1", "b_Spine2", "b_Spine3", "b__Neck", "b__Neck2", "b_Head", "b_LeftClav", "b_RightClav",
         "b_Tail001", "b_Tail003", "b_Tail005", "b_Tail007",
         "b_LeftHand", "b_RightHand", "b_LeftLeg1", "b_RightLeg1",        # forepaw and hind cannon, in leg order
         "b__LeftFinger", "b_RightFinger", "b_LeftToe", "b_RightToe"]
# hip, knee, hock, paw of each leg: fore left, fore right, hind left, hind right (the game's order)
LEGS = [("b_LeftArm", "b_LeftForeArm", "b_LeftHand", "b__LeftFinger"), ("b_RightArm", "b_RightForeArm", "b_RightHand", "b_RightFinger"),
        ("b_LeftLegUpper", "b_LeftLeg", "b_LeftLeg1", "b_LeftToe"), ("b_RightLegUpper", "b_RightLeg", "b_RightLeg1", "b_RightToe")]
M = np.array([[1, 0, 0], [0, 0, 1], [0, 1, 0.]])          # the recording has Y up; the game X ahead, Y right, Z up


def body(stem, a, b, still=False):
    """The clip from a to b in the game's axes, heading and steady travel removed."""
    ix, p, r, dt = load(stem)
    p, r = p[a:b + 1].astype(float), r[a:b + 1].astype(float)
    f = p[:, ix["b_Spine3"]] - p[:, ix["b_Hips"]]
    face = np.unwrap(np.arctan2(f[:, 2], f[:, 0]))
    t = np.linspace(0, 1, len(p))
    if not still:                                          # heading from the travel, so the body may swing about it
        go = p[-1, ix["b_Hips"]] - p[0, ix["b_Hips"]]
        lean = np.angle(np.exp(1j * (np.arctan2(go[2], go[0]) - face.mean())))
        face = face.mean() + lean + (face[-1] - face[0]) * (t - .5)
    else:
        face = np.full(len(p), face.mean())
    hips = p[:, ix["b_Hips"]] * [1, 0, 1]
    base = hips.mean(0) + np.outer(0 * t if still else t - .5, hips[-1] - hips[0])
    c, s, o, i = np.cos(face), np.sin(face), np.zeros(len(p)), np.ones(len(p))
    Y = np.stack([c, o, s, o, i, o, -s, o, c], -1).reshape(-1, 3, 3)      # world to heading
    P = np.einsum("tij,tbj->tbi", M @ Y, p - base[:, None])
    Q = np.einsum("tij,tbjk->tbik", M @ Y, r) @ M.T
    return ix, P, Q, dt


def stand():
    """The squarest, stillest moment in the recording: the pose every turn is measured from."""
    best = None
    for f in sorted(CACHE.glob("*.npz")):
        ix, p, _, dt = load(f.stem)
        v = np.linalg.norm(np.gradient(smooth(p[:, ix["b_Hips"]], 15), dt, axis=0), axis=1)
        for a in np.flatnonzero(v < 7)[::6]:
            if a + 20 >= len(p):
                continue
            _, P, Q, _ = body(f.stem, a, a + 20, True)
            k = 10
            fore, hind = P[k, [ix["b_LeftHand"], ix["b_RightHand"]]], P[k, [ix["b_LeftToe"], ix["b_RightToe"]]]
            arm = P[k, [ix["b_LeftArm"], ix["b_RightArm"]]]
            head = P[k, ix["b_Head"]]
            bad = abs(fore[0, 0] - fore[1, 0]) + abs(hind[0, 0] - hind[1, 0]) + abs((fore - arm)[:, 0]).sum() * .7 \
                + abs(fore[:, 2] - fore[:, 2].min()).sum() * 3 + abs(hind[:, 2]).sum() + abs(head[1]) * .6 + abs(P[k, ix["b_Spine3"], 1]) * .6
            if best is None or bad < best[0]:
                best = (bad, f.stem, a, P[k], Q[k], ix)
    print("standing pose:", best[1], best[2], f"score {best[0]:.1f}")
    return best


def idle():
    """The longest stretch where all four paws stay put."""
    best = (0,)
    for f in sorted(CACHE.glob("*.npz")):
        ix, p, _, dt = load(f.stem)
        feet = p[:, [ix[l[3]] for l in LEGS]]
        v = np.linalg.norm(np.gradient(feet, dt, axis=0), axis=2).max(1)
        ok = smooth(v[:, None], 9)[:, 0] < 9
        edge = np.flatnonzero(np.diff(np.r_[0, ok, 0]))
        for a, b in zip(edge[::2], edge[1::2]):
            if b - a > best[0]:
                best = (b - a, f.stem, a, b - 1)
    print("standing still:", best[1:], f"{best[0] / 60:.1f} s")
    return best[1:]


def pack(clip, rest, still=False, n=N):
    stem, a, b = clip
    ix, P, Q, dt = body(stem, a, b, still)
    P0, Q0 = rest
    leg = P0[ix["b_LeftLegUpper"], 2]                      # hind leg length, standing
    u = np.linspace(0, 1, len(P))
    to = np.arange(n) / n

    def loop(x):                                           # spread the small gap between the ends over the stride
        x = x - (x[-1] - x[0]) * (u - .5).reshape(-1, *[1] * (x.ndim - 1))
        x = x.reshape(len(x), -1)
        return np.stack([np.interp(to, u, c) for c in x.T], 1)
    turns = []
    for name in PARTS:
        q = R.from_matrix(Q[:, ix[name]] @ Q0[ix[name]].T)
        gap = (q[0].inv() * q[-1]).as_rotvec()
        q = q * R.from_rotvec(-np.outer(u - .5, gap))
        turns.append(Slerp(u, q)(to).as_quat())
    hips = loop(P[:, ix["b_Hips"]] - P0[ix["b_Hips"]]) / leg
    paws, poles = [], []
    for h, k, c, w in LEGS:
        paws.append(loop(P[:, ix[w]] - P0[ix[w]] - (P0[ix["b_Hips"]] * [1, 1, 0] * 0)) / leg)
        d = P[:, ix[c]] - P[:, ix[h]]
        d /= np.linalg.norm(d, axis=1, keepdims=True)
        e = P[:, ix[k]] - P[:, ix[h]]
        e -= (e * d).sum(1, keepdims=True) * d
        poles.append(loop(e / np.linalg.norm(e, axis=1, keepdims=True)))
    for w in paws:                                         # each paw's lowest point is the ground
        w[:, 2] -= np.percentile(w[:, 2], 8)
    length = (b - a) * dt
    go = 0 if still else np.linalg.norm((lambda q: q[b] - q[a])(load(stem)[1][:, ix["b_Hips"]])[[0, 2]]) / leg
    return dict(name=stem, stride=go, time=length, turns=np.array(turns).transpose(1, 0, 2), hips=hips,
                paws=np.array(paws).transpose(1, 0, 2), poles=np.array(poles).transpose(1, 0, 2), leg=leg)


def choose():
    every = [s for f in sorted(CACHE.glob("*.npz")) if "jump" not in f.stem for s in strides(f.stem)]
    out = []
    for lo, hi in ((50, 80), (85, 105), (110, 128), (145, 165), (188, 206), (210, 232), (240, 262), (300, 330), (335, 350), (405, 450), (480, 500), (530, 610)):
        s = min(s for s in every if lo <= s[1] < hi and s[2] > .3 and abs(s[3]) < 30)
        out.append((s[6], s[7], s[8]))
        print(f"  {s[1]:4.0f} cm/s {s[2]:.2f} s gap {s[4]:.1f} cm turn {s[3]:+.0f}/s {s[6]}")
    return out


if __name__ == "__main__":
    _, _, _, P0, Q0, ix = stand()
    rest = (P0, Q0)
    clips = [pack(idle(), rest, True, N)] + [pack(c, rest) for c in choose()]
    OUT.mkdir(exist_ok=True)
    with open(OUT / "DogStrides.bin", "wb") as f:
        f.write(struct.pack("<4i", 0x474F4431, len(clips), N, len(PARTS)))
        for c in clips:
            f.write(struct.pack("<2f", c["stride"], c["time"]))
            for k in range(N):
                f.write(np.concatenate([c["turns"][k].ravel(), c["hips"][k], c["paws"][k].ravel(), c["poles"][k].ravel()]).astype("<f4").tobytes())
    print(len(clips), "clips,", (OUT / "DogStrides.bin").stat().st_size // 1024, "KB; hind leg", round(clips[0]["leg"], 1), "cm")
    for c in clips:
        z = c["paws"][..., 2] * c["leg"]
        down = z < 1.5
        print(f"{c['name']:22s} stride {c['stride']*c['leg']:4.0f} cm {c['time']:.2f} s  paw lift {z.max(0).round(1)}  on the ground {down.mean(0).round(2)}"
              f"  hips up-down {np.ptp(c['hips'][:,2])*c['leg']:.1f} cm  spine bend {np.rad2deg(np.ptp(R.from_quat(c['turns'][:,4]).as_euler('yxz')[:,0])):.0f} deg")
