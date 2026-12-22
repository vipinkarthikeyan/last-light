"""Buildings the player can see up close, as flat wall rectangles the game turns into real facades
(Source/LastLight/Facades.cpp). Reads the City of Cambridge survey models; the rest of the city is dropped.
near.bin: uint32 count; each: uint8 style, uint32 rects, rects*(ox oy oz ax ay width height f32, uint8 detail),
uint32 tris, tris*9 f32 (roofs and odd wall pieces; visible side = cross(C-A, B-A)).
Run outside Unreal: python Tools/build_near.py"""
import json, math, re, struct, zipfile
from collections import defaultdict
import numpy as np
import build_campus_world as w

OUT = w.OUT / "near.bin"
DOME = (6500, 0)
STYLES = {"bosworth": 0, "brick": 1, "concrete": 2, "stone": 3, "glass": 4}
# What each one is really made of (MIT's Bosworth group and its neighbours).
KNOWN = {"Building 1": "bosworth", "Building 2": "bosworth", "Building 3": "bosworth", "Building 4": "bosworth", "Building 5": "bosworth",
         "Building 6": "bosworth", "Building 7": "bosworth", "Building 8": "bosworth", "Building 11": "bosworth", "Building 13": "bosworth",
         "Building 14": "stone", "Building 50": "stone", "Building W1": "brick", "Building W4": "concrete", "Building W11": "brick",
         "Building W15": "brick", "Building W16": "glass", "Building 12": "glass", "Building 18": "concrete", "Building 54": "concrete",
         "Building 56": "concrete", "Building 16": "concrete", "Building 66": "concrete", "Building 62": "brick", "Building 64": "brick",
         "Building E1": "brick", "Building E14": "glass", "Building E15": "glass", "Building 9": "glass", "Building 31": "brick",
         "Building 33": "brick", "Building 35": "brick", "Building 26": "concrete", "Building 24": "concrete", "Building 37": "concrete"}


def style(name):
    for k in sorted(KNOWN, key=len, reverse=True):
        if re.search(re.escape(k) + r"(?!\d)", name) or f"({k[9:]})" in name:
            return KNOWN[k]
    return "concrete"


def path_distance(x, y):
    """To the ground the player walks: Memorial Drive and the promenade, or the court."""
    drive = math.hypot(max(0, x + 15000), max(0, -20500 - y, y - 29000))
    court = math.hypot(max(0, -13000 - x, x - 2600), max(0, abs(y) - 2300))
    return drive, court


def walls(tris):
    """Coplanar wall triangles -> rectangles and leftovers."""
    planes = defaultdict(list)
    rest = []
    for t in tris:
        n = np.cross(t[2] - t[0], t[1] - t[0])
        area = np.linalg.norm(n) / 2
        if area < 50:
            continue
        n /= area * 2
        if abs(n[2]) > .12:
            rest.append(t)
            continue
        out = np.array([n[0], n[1], 0]) / math.hypot(n[0], n[1])
        planes[(round(out[0], 2), round(out[1], 2), round(float(t[0] @ out) / 8))].append((t, out))
    rects = []
    for items in planes.values():
        out = items[0][1]
        along = np.array([-out[1], out[0], 0])
        T = [np.array([[p @ along, p[2]] for p in t]) for t, _ in items]
        d = float(np.mean([p @ out for t, _ in items for p in t]))
        cuts = np.unique(np.round(np.concatenate([t[:, 0] for t in T]), 0))
        cuts = [c for i, c in enumerate(cuts) if i == 0 or c - cuts[i - 1] > 2]
        cols = []
        for a, b in zip(cuts, cuts[1:]):
            def cover(u):
                iv = []
                for t in T:
                    zs = []
                    for i in range(3):
                        p, q = t[i], t[(i + 1) % 3]
                        if (p[0] - u) * (q[0] - u) < 0:
                            zs.append(p[1] + (q[1] - p[1]) * (u - p[0]) / (q[0] - p[0]))
                    if len(zs) == 2:
                        iv.append(sorted(zs))
                iv.sort()
                m = []
                for z0, z1 in iv:
                    if m and z0 <= m[-1][1] + 3:
                        m[-1][1] = max(m[-1][1], z1)
                    else:
                        m.append([z0, z1])
                return m
            L, R = cover(a + .5), cover(b - .5)
            if len(L) != len(R):
                L = R = cover((a + b) / 2)
            for (l0, l1), (r0, r1) in zip(L, R):
                z0, z1 = max(l0, r0), min(l1, r1)
                if z1 - z0 > 5:
                    cols.append([a, b, z0, z1])
                P = lambda u, z: out * d + along * u + np.array([0, 0, z])
                for lo, hi, zl, zh in ((z1, None, l1, r1), (None, z0, l0, r0)):      # slanted top or bottom
                    if abs(zl - zh) > 5:
                        z = lo if lo is not None else hi
                        q = P(a, zl) if abs(zl - z) > abs(zh - z) else P(b, zh)
                        A, B = P(a, z), P(b, z)
                        t = [A, B, q]
                        if np.cross(t[2] - t[0], t[1] - t[0]) @ out < 0:
                            t = [B, A, q]
                        rest.append(np.array(t))
        cols.sort(key=lambda c: (round(c[2]), round(c[3]), c[0]))
        merged = []
        for c in cols:
            m = merged[-1] if merged else None
            if m and abs(m[2] - c[2]) < 6 and abs(m[3] - c[3]) < 6 and abs(m[1] - c[0]) < 3:
                m[1] = c[1]
            else:
                merged.append(list(c))
        for a, b, z0, z1 in merged:
            if b - a > 8:
                rects.append((out * d + along * a, along, out, b - a, z0, z1))
    return rects, rest


def main():
    inv = json.loads((w.GIS / "campus_inventory.json").read_text(encoding="utf-8"))
    archives, blobs, report = {}, [], []
    for m in inv["models"]:
        z = archives.setdefault(m["archive"], zipfile.ZipFile(w.GIS / m["archive"]))
        v, f = w.load_obj(z.read(m["obj_member"]).decode("utf-8", "ignore"))
        if not v or not f:
            continue
        g = np.array([w.to_game(p) for p in v])
        lo, hi = g.min(0), g.max(0)
        c = (lo + hi) / 2
        name = m["name"]
        if "Building 10" in name or "Sailing" in name or "Harvard Bridge" in name or "Memorial Driv" in name:
            continue                                          # modelled by hand
        near = math.hypot(c[0] - DOME[0], c[1]) < 21000 or (lo[0] < -4500 and -31000 < c[1] < 40000 and c[0] < 1500)
        if not near or lo[0] < -13700 or (not name and hi[2] - lo[2] < 1000):
            continue                                          # sheds, kiosks and canopies: not surveyed well enough to keep
        if abs(lo[2]) > 260:
            g[:, 2] -= lo[2] + 20
        s = style(name)
        rects, rest = walls([g[[a - 1, b - 1, cc - 1]] for a, b, cc in f])
        blob, detailed = bytearray(), 0
        out = []
        for o, along, n, width, z0, z1 in rects:
            if z0 < 260:
                z0 = -70.                                      # walls go into the ground, never float over it
            mid = o + along * width / 2
            dr, ct = path_distance(mid[0], mid[1])
            facing = (dr < 15500 and n[0] < .3) or (ct < 9000 and (n @ np.array([-5000 - mid[0], -mid[1], 0])) > 0)
            detail = facing and width > 250 and z1 - z0 > 330
            detailed += detail
            out.append(struct.pack("<7fB", o[0], o[1], z0, along[0], along[1], width, z1 - z0, int(detail)))
        blob += struct.pack("<BI", STYLES[s], len(out)) + b"".join(out) + struct.pack("<I", len(rest))
        for t in rest:
            blob += np.asarray(t, "<f4").tobytes()
        blobs.append(bytes(blob))
        report.append((name[:38], s, len(out), detailed, len(rest)))
    OUT.write_bytes(struct.pack("<I", len(blobs)) + b"".join(blobs))
    for r in report:
        print(*r)
    print(len(blobs), "buildings,", sum(r[3] for r in report), "detailed walls,", OUT.stat().st_size // 1024, "KB")


if __name__ == "__main__":
    main()
