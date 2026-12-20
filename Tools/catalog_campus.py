"""Index campus-area geometry without altering or extracting source archives."""
import csv
import io
import json
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "SourceAssets" / "CambridgeGIS"
BOUNDS = (-71.113, 42.352, -71.087, 42.362)

def main():
    entries = []
    archives = []
    for path in sorted(SOURCE.glob("*Bulding_Models_OBJ.zip")):
        with zipfile.ZipFile(path) as archive:
            bad = archive.testzip()
            if bad:
                raise ValueError(f"Corrupt ZIP member: {path.name}: {bad}")
            members = set(archive.namelist())
            archives.append({"file": path.name, "bytes": path.stat().st_size})
            rows = csv.DictReader(io.StringIO(archive.read("catalog/catalog.csv").decode("utf-8-sig")))
            for row in rows:
                try:
                    lat, lon = float(row["Center_Lat"]), float(row["Center_Long"])
                except (KeyError, ValueError, TypeError):
                    continue
                if not (BOUNDS[0] <= lon <= BOUNDS[2] and BOUNDS[1] <= lat <= BOUNDS[3]):
                    continue
                model_id = row["Model_ID"]
                member = f"models/{model_id}_OBJ/{model_id}_OBJ.obj"
                if member not in members:
                    raise ValueError(f"Catalog references missing mesh: {member}")
                entries.append({
                    "model_id": model_id, "name": row.get("Name", "").strip(),
                    "archive": path.name, "obj_member": member,
                    "latitude": lat, "longitude": lon,
                    "model_date": row.get("Model_Date"),
                    "model_source": row.get("Model_Source"),
                    "credit": row.get("Model_Credit"),
                    "edit_date": row.get("Edit_Date"),
                    "status": "source_geometry_not_imported"
                })
    if not archives:
        raise FileNotFoundError("No Cambridge building archives found")
    data = {
        "description": "Centroid-filtered discovery inventory; not an exact campus footprint.",
        "bounds_wgs84": BOUNDS,
        "source_map": "https://www.cambridgema.gov/gis/3d/3ddata/3ddatadownloadmap",
        "archives": archives,
        "models": sorted(entries, key=lambda item: (item["name"], item["model_id"]))
    }
    destination = SOURCE / "campus_inventory.json"
    destination.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    print(f"Indexed {len(entries)} models from {len(archives)} archives: {destination}")

if __name__ == "__main__":
    main()
