"""OpenStreetMap detail (ODbL) around the Great Dome, Memorial Drive and the sailing pavilion: buildings with
their materials, paths, lawns, trees, walls, furniture. Cached in SourceAssets/OSM/near.json."""
import json, urllib.parse, urllib.request
from pathlib import Path
OUT = Path(__file__).resolve().parents[1] / "SourceAssets/OSM/near.json"
BOX = "42.3535,-71.0990,42.3632,-71.0835"
KEYS = ["building", "building:part", "highway", "landuse", "natural", "leisure", "barrier", "amenity", "man_made", "surface", "tourism", "historic"]
q = "[out:json][timeout:90];(" + "".join(f'nwr["{k}"]({BOX});' for k in KEYS) + ");out geom tags;"
if __name__ == "__main__":
    r = urllib.request.Request("https://overpass.kumi.systems/api/interpreter", urllib.parse.urlencode({"data": q}).encode(), {"User-Agent": "LastLight-campus-builder/1.0"})
    data = json.loads(urllib.request.urlopen(r, timeout=120).read())
    OUT.write_text(json.dumps(data, separators=(",", ":")), encoding="utf-8")
    print(len(data["elements"]), "elements")
