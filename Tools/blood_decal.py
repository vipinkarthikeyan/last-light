"""Blood on the ground: dark, soaking into turf and stone instead of mirroring the sky. Rebuilds M_BloodDecal (the splat
shape lives in add_gore_assets.py) and grades the scanned stains to match. Pythonscript commandlet, -AllowCommandletRendering."""
import re
from pathlib import Path
import unreal as u
source = Path(__file__).with_name("add_gore_assets.py").read_text(encoding="utf-8")
exec(source[:source.index('hero.simple_material("M_Light"')] + source[source.index("SPLAT ="):source.index("def blood(g, m)")])  # shared definitions only
hero.simple_material("M_BloodDecal", blood_decal)
for a in u.EditorAssetLibrary.list_assets("/Game/Megascans/Decals", True, False):
    n = a.split("/")[-1].split(".")[0]
    if re.match(r"MI_blood_stain", n):
        mi = u.load_asset(a.split(".")[0])
        lib.set_material_instance_vector_parameter_value(mi, "Tint", u.LinearColor(.42, .3, .3, 1))
        lib.set_material_instance_scalar_parameter_value(mi, "RoughnessScale", 1.7)
        lib.update_material_instance(mi)
        u.EditorAssetLibrary.save_loaded_asset(mi)
        u.log(f"BLOOD {n}")
