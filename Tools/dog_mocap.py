"""Read the recorded dog (Lei Han et al., CC BY 4.0, doi 10.6084/m9.figshare.24968946).

  python Tools/dog_mocap.py cache    every .bvh in Saved/DogMocap/raw -> joint tracks at 60 Hz (.npz)
  python Tools/dog_mocap.py report   length, speed and height of each clip
Tracks are world positions and rotations in Unreal's frame: centimetres, Z up.
"""
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import numpy as np

ROOT = Path(__file__).resolve().parents[1] / "Saved" / "DogMocap"
RAW, CACHE = ROOT / "raw" / "raw_bvh_data", ROOT / "cache"
# The dressing on the recorded dog (armour, second tail) and the exporter's own nodes.
SKIP = ("Armor", "LeftTail0", "Footsteps")


def axis(a, t):
    c, s, o, i = np.cos(t), np.sin(t), np.zeros_like(t), np.ones_like(t)
    m = {"X": (i, o, o, o, c, -s, o, s, c), "Y": (c, o, s, o, i, o, -s, o, c), "Z": (c, -s, o, s, c, o, o, o, i)}[a]
    return np.stack(m, -1).reshape(-1, 3, 3)


def read(path, step=2):
    """Joint names, parents, world positions [frame, joint, 3] and rotations [frame, joint, 3, 3]."""
    names, parents, chans, stack = [], [], [], []
    with open(path) as f:
        for line in f:
            w = line.split()
            if not w:
                continue
            if w[0] in ("ROOT", "JOINT"):
                parents.append(stack[-1] if stack else -1)
                names.append(w[1])
                chans.append([])
                node = len(names) - 1
            elif w[0] == "End":
                node = stack[-1]
            elif w[0] == "{":
                stack.append(node)
            elif w[0] == "}":
                stack.pop()
            elif w[0] == "CHANNELS":
                chans[node] = w[2:]
            elif w[0] == "Frame":
                dt = float(w[-1])
                break
        data = np.array([np.fromstring(l, sep=" ") for k, l in enumerate(f) if k % step == 0 and l.strip()])
    pos = np.zeros((len(data), len(names), 3))
    rot = np.zeros((len(data), len(names), 3, 3))
    c = 0
    for j, (p, ch) in enumerate(zip(parents, chans)):
        local, r = np.zeros((len(data), 3)), np.broadcast_to(np.eye(3), (len(data), 3, 3))
        for name in ch:
            v = data[:, c]
            c += 1
            if name.endswith("position"):
                local[:, "XYZ".index(name[0])] = v
            else:
                r = r @ axis(name[0], np.deg2rad(v))
        if p < 0:
            pos[:, j], rot[:, j] = local, r
        else:
            pos[:, j] = pos[:, p] + (rot[:, p] @ local[..., None])[..., 0]
            rot[:, j] = rot[:, p] @ r
    return names, parents, pos, rot, dt * step


def cache(path):
    names, parents, pos, rot, dt = read(path)
    keep = [j for j, n in enumerate(names) if not any(s in n for s in SKIP)]
    np.savez(CACHE / (path.stem + ".npz"), names=np.array(names)[keep], pos=pos[:, keep].astype("f4"),
             rot=rot[:, keep].astype("f4"), dt=dt)
    return path.stem


def load(stem):
    d = np.load(CACHE / f"{stem}.npz")
    return {n: k for k, n in enumerate(d["names"])}, d["pos"], d["rot"], float(d["dt"])


if __name__ == "__main__":
    if sys.argv[1] == "cache":
        CACHE.mkdir(exist_ok=True)
        with ProcessPoolExecutor(6) as pool:
            print(len(list(pool.map(cache, sorted(RAW.glob("*.bvh"))))), "clips")
    else:
        for f in sorted(CACHE.glob("*.npz")):
            ix, p, _, dt = load(f.stem)
            hips = p[:, ix["b_Hips"]]
            v = np.linalg.norm(np.diff(hips[::6], axis=0), axis=1) / (6 * dt)
            print(f"{f.stem:22s} {len(p)*dt:6.1f}s  speed p10/50/90/max {np.percentile(v,10):4.0f} {np.median(v):4.0f} "
                  f"{np.percentile(v,90):4.0f} {v.max():4.0f}  extent {np.ptp(hips,0).round()}  hips {hips.mean(0).round()} "
                  f"toe min {p[:, ix['b_LeftToe']].min(0).round(1)}")
