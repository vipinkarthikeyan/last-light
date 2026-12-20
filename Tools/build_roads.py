"""Builds the street network around MIT from OpenStreetMap (ODbL, (c) OpenStreetMap contributors).

1. Fetches highways in the campus bounding box from the public Overpass API (cached in
   SourceAssets/OSM/roads.json; delete it to refresh).
2. Fits lat/lon -> Cambridge GIS offset frame (feet) by least squares over the GIS catalog, whose
   models carry both a lat/lon centre and OBJ geometry, then applies the same game transform as
   build_campus_world.py.
3. Writes SourceAssets/CampusWorld/roads.bin: road and sidewalk ribbons in game space.
Run outside Unreal: python -I Tools/build_roads.py
"""
import json
import math
import struct
import urllib.parse
import urllib.request
import zipfile
from pathlib import Path

import build_campus_world as world

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / "SourceAssets" / "OSM" / "roads.json"
OUT = ROOT / "SourceAssets" / "CampusWorld" / "roads.bin"
BBOX = (42.3490, -71.1130, 42.3650, -71.0830)   # south, west, north, east
WIDTH = {"motorway": 1600, "trunk": 1500, "primary": 1400, "secondary": 1200, "tertiary": 1000,
         "unclassified": 800, "residential": 800, "service": 500, "living_street": 600}
SIDEWALK = 260.0


def fetch():
    if CACHE.exists():
        return json.loads(CACHE.read_text(encoding="utf-8"))
    q = (f'[out:json][timeout:60];way["highway"~"^({"|".join(WIDTH)})$"]'
         f'({BBOX[0]},{BBOX[1]},{BBOX[2]},{BBOX[3]});out geom;')
    req = urllib.request.Request("https://overpass-api.de/api/interpreter",
                                 data=urllib.parse.urlencode({"data": q}).encode(),
                                 headers={"User-Agent": "LastLight-campus-builder/1.0"})
    with urllib.request.urlopen(req, timeout=90) as r:
        data = json.loads(r.read().decode("utf-8"))
    CACHE.parent.mkdir(parents=True, exist_ok=True)
    CACHE.write_text(json.dumps(data), encoding="utf-8")
    return data


def fit_latlon():
    """Affine fit (lat, lon) -> (easting, northing) in the GIS offset frame from catalog centres."""
    inv = json.loads((world.GIS / "campus_inventory.json").read_text(encoding="utf-8"))
    rows, archives = [], {}
    for m in inv["models"][::3]:
        z = archives.setdefault(m["archive"], zipfile.ZipFile(world.GIS / m["archive"]))
        verts, _ = world.load_obj(z.read(m["obj_member"]).decode("utf-8", "ignore"))
        if not verts:
            continue
        e = sum(v[0] for v in verts) / len(verts)
        n = sum(v[1] for v in verts) / len(verts)
        rows.append((m["latitude"], m["longitude"], e, n))
    lat0 = sum(r[0] for r in rows) / len(rows)
    lon0 = sum(r[1] for r in rows) / len(rows)

    def solve(col):
        # least squares for target = a + b*dlat + c*dlon
        S = [[0.0] * 3 for _ in range(3)]
        t = [0.0] * 3
        for r in rows:
            x = (1.0, r[0] - lat0, r[1] - lon0)
            for i in range(3):
                t[i] += x[i] * r[col]
                for j in range(3):
                    S[i][j] += x[i] * x[j]
        # 3x3 solve (Cramer)
        def det(M):
            return (M[0][0] * (M[1][1] * M[2][2] - M[1][2] * M[2][1]) - M[0][1] * (M[1][0] * M[2][2] - M[1][2] * M[2][0])
                    + M[0][2] * (M[1][0] * M[2][1] - M[1][1] * M[2][0]))
        D = det(S)
        out = []
        for k in range(3):
            M = [row[:] for row in S]
            for i in range(3):
                M[i][k] = t[i]
            out.append(det(M) / D)
        return out

    ce, cn = solve(2), solve(3)
    err = sum(math.hypot(ce[0] + ce[1] * (r[0] - lat0) + ce[2] * (r[1] - lon0) - r[2],
                         cn[0] + cn[1] * (r[0] - lat0) + cn[2] * (r[1] - lon0) - r[3]) for r in rows) / len(rows)
    print(f"lat/lon fit over {len(rows)} buildings: mean centre error {err * 0.3048:.1f} m")
    return lambda lat, lon: (ce[0] + ce[1] * (lat - lat0) + ce[2] * (lon - lon0), cn[0] + cn[1] * (lat - lat0) + cn[2] * (lon - lon0))


def ribbon(points, half, z, out_v, out_f):
    """Strip of quads along a polyline (game XY), mitred at joints."""
    if len(points) < 2:
        return
    base = len(out_v)
    for i, p in enumerate(points):
        a = points[max(i - 1, 0)]
        b = points[min(i + 1, len(points) - 1)]
        dx, dy = b[0] - a[0], b[1] - a[1]
        L = math.hypot(dx, dy) or 1.0
        nx, ny = -dy / L, dx / L
        out_v.append((p[0] + nx * half, p[1] + ny * half, z))
        out_v.append((p[0] - nx * half, p[1] - ny * half, z))
    for i in range(len(points) - 1):
        a, b = base + 2 * i, base + 2 * i + 1
        c, d = base + 2 * i + 2, base + 2 * i + 3
        out_f.append((a, c, b))
        out_f.append((b, c, d))


def in_court(p):
    # Killian Court, Building 10 and our own Memorial Drive/esplanade strip are modelled by hand.
    return (-15600 < p[0] < 3200 and abs(p[1]) < 2300) or (-15600 < p[0] < -13200)


def main():
    data = fetch()
    to_offset = fit_latlon()
    roads_v, roads_f, walks_v, walks_f = [], [], [], []
    count = 0
    for el in data.get("elements", []):
        tags = el.get("tags", {})
        kind = tags.get("highway")
        if kind not in WIDTH or "geometry" not in el:
            continue
        if "Memorial Drive" in tags.get("name", ""):
            continue
        pts = []
        for g in el["geometry"]:
            e, n = to_offset(g["lat"], g["lon"])
            x, y, _ = world.to_game((e, n, world.ANCHOR_OBJ[2]))
            pts.append((x, y))
        # split around the hand-modelled court
        runs, cur = [], []
        for p in pts:
            if in_court(p):
                if len(cur) > 1:
                    runs.append(cur)
                cur = []
            else:
                cur.append(p)
        if len(cur) > 1:
            runs.append(cur)
        width = WIDTH[kind]
        for run in runs:
            ribbon(run, width / 2, -14.0, roads_v, roads_f)
            if kind not in ("service",):
                for side in (-1, 1):
                    off = side * (width / 2 + SIDEWALK / 2)
                    shifted = []
                    for i, p in enumerate(run):
                        a = run[max(i - 1, 0)]
                        b = run[min(i + 1, len(run) - 1)]
                        dx, dy = b[0] - a[0], b[1] - a[1]
                        L = math.hypot(dx, dy) or 1.0
                        shifted.append((p[0] - dy / L * off, p[1] + dx / L * off))
                    ribbon(shifted, SIDEWALK / 2, -4.0, walks_v, walks_f)
            count += 1
    blob = bytearray()
    for verts, faces in ((roads_v, roads_f), (walks_v, walks_f)):
        blob += struct.pack("<I", len(verts))
        for v in verts:
            blob += struct.pack("<fff", *v)
        blob += struct.pack("<I", len(faces))
        for f in faces:
            blob += struct.pack("<III", *f)
    OUT.write_bytes(bytes(blob))
    print(f"road runs {count}: road tris {len(roads_f)}, sidewalk tris {len(walks_f)} -> {OUT}")


if __name__ == "__main__":
    main()
