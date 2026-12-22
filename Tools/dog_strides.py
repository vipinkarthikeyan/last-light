"""Pick clean, straight, steady strides out of the recorded dog, one candidate list per speed.

A stride runs from one landing of the left hind paw to the next. It is good when the dog holds its speed
and heading and ends in the pose it began in, so it can be looped.
"""
import sys
import numpy as np
from dog_mocap import CACHE, load

FEET = ("b_LeftHand", "b_RightHand", "b_LeftToe", "b_RightToe")
BODY = ("b_Spine", "b_Spine2", "b_Spine3", "b__Neck2", "b_Head", "b_LeftArm", "b_RightArm", "b_LeftForeArm", "b_RightForeArm",
        "b_LeftHand", "b_RightHand", "b_LeftLeg", "b_RightLeg", "b_LeftLeg1", "b_RightLeg1", "b_LeftToe", "b_RightToe", "b_Tail004")


def smooth(x, n):
    k = np.hanning(n + 2)[1:-1]
    pad = np.pad(x, ((n // 2, n // 2),) + ((0, 0),) * (x.ndim - 1), mode="edge")
    return np.apply_along_axis(lambda c: np.convolve(c, k / k.sum(), "valid"), 0, pad)


def strides(stem):
    ix, p, _, dt = load(stem)
    ground = [0, 2]
    mid = (p[:, ix["b_Hips"]] + p[:, ix["b_Spine3"]]) / 2
    vel = np.gradient(smooth(mid[:, ground], 31), dt, axis=0)
    speed = np.linalg.norm(vel, axis=1)
    f = p[:, ix["b_Spine3"]] - p[:, ix["b_Hips"]]
    face = np.unwrap(np.arctan2(f[:, 2], f[:, 0]))
    # Each frame seen from the body: along, up, across.
    c, s = np.cos(face), np.sin(face)
    local = p[:, [ix[b] for b in BODY]] - mid[:, None] * [1, 0, 1]
    local = np.stack((local[..., 0] * c[:, None] + local[..., 2] * s[:, None], local[..., 1],
                      -local[..., 0] * s[:, None] + local[..., 2] * c[:, None]), -1)
    # The paw is furthest forward of the hips just before it lands: a clean once-a-stride mark at any gait.
    reach = smooth(local[:, BODY.index("b_LeftToe"), 0:1], 7)[:, 0]
    marks = [i for i in range(8, len(reach) - 8) if reach[i] == reach[i - 8:i + 9].max() and reach[i] > np.percentile(reach, 60)]
    out = []
    for a, b in zip(marks, marks[1:]):
        T = (b - a) * dt
        if not .25 < T < 1.6:
            continue
        v = speed[a:b].mean()
        turn = np.rad2deg(face[b] - face[a]) / T
        close = np.linalg.norm(local[b] - local[a], axis=1).mean()
        drift = abs(speed[b] - speed[a]) / max(v, 1)
        out.append((close + 12 * drift + abs(turn) * .06, v, T, turn, close, drift, stem, a, b))
    return out


if __name__ == "__main__":
    every = [s for f in sorted(CACHE.glob("*.npz")) if "jump" not in f.stem for s in strides(f.stem)]
    print(len(every), "strides")
    for lo, hi in ((40, 70), (70, 100), (100, 130), (130, 165), (165, 210), (210, 260), (260, 320), (320, 390), (390, 460), (460, 540), (540, 660)):
        pick = sorted(s for s in every if lo <= s[1] < hi)
        print(f"--- {lo}-{hi} cm/s: {len(pick)}")
        for q, v, T, turn, close, drift, stem, a, b in pick[:4]:
            print(f"  score {q:5.1f}  {v:4.0f} cm/s  {T:.2f} s  stride {v*T:4.0f} cm  turn {turn:5.0f}/s  gap {close:4.1f} cm  {stem} {a}-{b}")
    for side in (-1, 1):
        pick = sorted((s[4] + 12 * s[5], *s) for s in every if 50 < side * s[3] < 160 and 90 < s[1] < 330)[:4]
        print("turning", side, [(round(s[2]), round(s[4]), round(s[5], 1), s[7], s[8]) for s in pick])
