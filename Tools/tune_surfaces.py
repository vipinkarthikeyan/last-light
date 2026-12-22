"""One Indiana limestone for every Bosworth wall and trim, and concrete that reads as concrete.
Tints are solved from each scan's mean colour. Run inside Unreal (pythonscript commandlet, -AllowCommandletRendering)."""
import unreal as u
lib = u.MaterialEditingLibrary
HERO = "/Game/Environment/Hero/"
# linear mean colours of the scans (Tools are run outside Unreal to measure them)
MEAN = {"MI_Ashlar": (0.3772, 0.289, 0.1764), "MI_DressedStone": (.227, .158, .092), "MI_Ground": (0.1413, 0.1176, 0.0987)}
WANT = {"MI_Ashlar": (.415, .372, .30), "MI_DressedStone": (.43, .385, .31), "MI_Ground": (.225, .222, .213)}
for name, want in WANT.items():
    mi = u.load_asset(HERO + name)
    t = [w / m for w, m in zip(want, MEAN[name])]
    lib.set_material_instance_vector_parameter_value(mi, "Tint", u.LinearColor(t[0], t[1], t[2], 1))
    lib.set_material_instance_scalar_parameter_value(mi, "MacroStrength", .6 if name == "MI_Ground" else .5)
    lib.update_material_instance(mi)
    u.EditorAssetLibrary.save_loaded_asset(mi)
    u.log(f"TUNED {name} {t}")
# Late-autumn turf: the scan is darker than the ground it grows from. Grass and weeds move in the wind.
for a in u.EditorAssetLibrary.list_assets("/Game/Megascans", True, False):
    n = a.split("/")[-1].split(".")[0]
    if not n.startswith("MI_") or not any(k in n for k in ("grass_clumps", "curbside_weeds", "english_ivy")):
        continue
    mi = u.load_asset(a.split(".")[0])
    grass = "grass_clumps" in n
    lib.set_material_instance_scalar_parameter_value(mi, "Wind", 1.0 if grass else .7 if "weeds" in n else 0.0)
    lib.set_material_instance_scalar_parameter_value(mi, "Up", .75 if grass else .4 if "weeds" in n else 0.0)
    if grass:
        lib.set_material_instance_vector_parameter_value(mi, "Tint", u.LinearColor(1.9, 1.7, 1.5, 1))
        lib.set_material_instance_vector_parameter_value(mi, "Dry", u.LinearColor(.115, .1, .045, 1))
    lib.update_material_instance(mi)
    u.EditorAssetLibrary.save_loaded_asset(mi)
    u.log(f"TUNED {n}")
