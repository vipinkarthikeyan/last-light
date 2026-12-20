"""Converts Cambridge GIS building models around MIT into game-space meshes.

Transform (solved against the existing CampusSurvey.inl slice, 176/176 Building 10 vertices exact):
  mirror northing, rotate 114.8352 deg, US survey feet -> cm, anchor
  OBJ (35440.264093, 53426.598431, 88.663995) -> game (3317.34, 2566.14, 2458.64).

Output: SourceAssets/CampusWorld/<style>_<tile>.obj (merged per 300 m tile and facade style) plus
manifest.json. Models already present in CampusSurvey.inl are skipped.
Run outside Unreal: python -I Tools/build_campus_world.py
"""
import json
import struct
import zlib
import math
import re
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GIS = ROOT / "SourceAssets" / "CambridgeGIS"
OUT = ROOT / "SourceAssets" / "CampusWorld"
F = 30.48006096
THETA = math.radians(114.8352)
ANCHOR_OBJ = (35440.264093, 53426.598431, 88.663995)
ANCHOR_UE = (3317.34, 2566.14, 2458.64)
RADIUS = 125000.0          # cm around the Dome
TILE = 30000.0             # cm
DOME = (6500.0, 0.0)


def to_game(v):
    x = (v[0] - ANCHOR_OBJ[0]) * F
    y = -(v[1] - ANCHOR_OBJ[1]) * F
    c, s = math.cos(THETA), math.sin(THETA)
    return (ANCHOR_UE[0] + x * c - y * s, ANCHOR_UE[1] + x * s + y * c, ANCHOR_UE[2] + (v[2] - ANCHOR_OBJ[2]) * F)


def style(name, centre):
    n = name.lower()
    d = math.hypot(centre[0] - DOME[0], centre[1] - DOME[1])
    if any(k in n for k in ("house", "hall", "apartments", "residence")) or re.match(r"^\d", n):
        return "brick"
    if d < 45000 and (n.startswith("building") or "maclaurin" in n or "building " in n):
        return "limestone"
    if any(k in n for k in ("lab", "nano", "stata", "media", "center", "centre", "garage", "plant", "generator")):
        return "modern"
    if d < 45000:
        return "limestone"
    h = zlib.crc32(f"{name}{round(centre[0])}{round(centre[1])}".encode())
    return "brick" if h % 100 < 58 else "modern"


def load_obj(text):
    verts, faces = [], []
    for line in text.splitlines():
        if line.startswith("v "):
            verts.append(tuple(map(float, line.split()[1:4])))
        elif line.startswith("f "):
            idx = [int(tok.split("/")[0]) for tok in line.split()[1:]]
            for k in range(1, len(idx) - 1):
                faces.append((idx[0], idx[k], idx[k + 1]))
    return verts, faces


def main():
    inv = json.loads((GIS / "campus_inventory.json").read_text(encoding="utf-8"))
    survey = (ROOT / "Source/LastLight/CampusSurvey.inl").read_text().split("Triangles")[0]
    existing = {tuple(round(float(c)) for c in m) for m in re.findall(r"\{(-?[\d.]+),\s*(-?[\d.]+),\s*(-?[\d.]+)\}", survey)}
    archives = {}
    chunks = {}
    manifest = {"transform": {"theta_deg": 114.8352, "anchor_obj": ANCHOR_OBJ, "anchor_game": ANCHOR_UE, "feet_to_cm": F},
                "buildings": [], "chunks": []}
    skipped = 0
    for m in inv["models"]:
        z = archives.setdefault(m["archive"], zipfile.ZipFile(GIS / m["archive"]))
        verts, faces = load_obj(z.read(m["obj_member"]).decode("utf-8", "ignore"))
        if not verts or not faces:
            continue
        game = [to_game(v) for v in verts]
        floor = min(g[2] for g in game)
        game = [(g[0], g[1], g[2] - floor - 20.0) for g in game]
        raw = [to_game(v) for v in verts[:12]]
        if sum(1 for g in raw if (round(g[0]), round(g[1]), round(g[2])) in existing) >= 3:
            skipped += 1
            continue
        cx = sum(g[0] for g in game) / len(game)
        cy = sum(g[1] for g in game) / len(game)
        if math.hypot(cx - DOME[0], cy - DOME[1]) > RADIUS:
            continue
        height = (max(g[2] for g in game) - min(g[2] for g in game)) / 100.0
        kind = style(m["name"], (cx, cy))
        tile = (math.floor(cx / TILE), math.floor(cy / TILE))
        key = f"{kind}_{tile[0]}_{tile[1]}".replace("-", "m")
        chunk = chunks.setdefault(key, {"v": [], "f": []})
        base = len(chunk["v"])
        chunk["v"].extend(game)
        chunk["f"].extend((a + base, b + base, c + base) for a, b, c in faces)
        manifest["buildings"].append({"id": m["model_id"], "name": m["name"], "style": kind, "chunk": key,
                                      "centre_game_cm": [round(cx), round(cy)], "height_m": round(height, 1),
                                      "credit": m.get("credit"), "model_date": m.get("model_date")})
    OUT.mkdir(parents=True, exist_ok=True)
    for old in list(OUT.glob("*.obj")) + list(OUT.glob("*.bin")):
        old.unlink()
    # world.bin: uint32 chunk count; per chunk: uint8 style (0 limestone, 1 brick, 2 modern),
    # uint32 verts, float32 xyz * verts, uint32 tris, uint32 abc * tris. Winding is kept from the
    # source: the mirror in the transform makes it match Unreal's visible side (as CampusSurvey.inl).
    codes = {"limestone": 0, "brick": 1, "modern": 2}
    blob = bytearray(struct.pack("<I", len(chunks)))
    for key, c in chunks.items():
        blob += struct.pack("<BI", codes[key.split("_")[0]], len(c["v"]))
        for x, y, zz in c["v"]:
            blob += struct.pack("<fff", x, y, zz)
        blob += struct.pack("<I", len(c["f"]))
        for a, b, cc in c["f"]:
            blob += struct.pack("<III", a - 1, b - 1, cc - 1)
        manifest["chunks"].append({"name": key, "verts": len(c["v"]), "tris": len(c["f"])})
    (OUT / "world.bin").write_bytes(bytes(blob))
    (OUT / "manifest.json").write_text(json.dumps(manifest, indent=1), encoding="utf-8")
    styles = {}
    for b in manifest["buildings"]:
        styles[b["style"]] = styles.get(b["style"], 0) + 1
    print(f"buildings {len(manifest['buildings'])}, skipped (already in game) {skipped}, chunks {len(chunks)}, styles {styles}")
    print("tris", sum(c['tris'] for c in manifest['chunks']))


if __name__ == "__main__":
    main()
